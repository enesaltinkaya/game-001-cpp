#include "azgaar/AzgaarAgents.h"

#include "azgaar/AzgaarProps.h"
#include "loadingAzgaar/LoadingAzgaar.h"
#include "ecs/Ecs.h"
#include "ecs/system/camera/CameraSystem.h"
#include "ecs/system/transform/TransformComponent.h"
#include "renderer/vulkan/pass/azgaar_props/VulkanAzgaarPropsPass.h"
#include "timer/Timer.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace game {

AzgaarAgentsSystem azgaarAgentsSystem;
AzgaarAgentGuiSystem azgaarAgentGui;

AzgaarAgentsSystem::AzgaarAgentsSystem() : engine::System("azgaarAgents") {}
AzgaarAgentGuiSystem::AzgaarAgentGuiSystem() : engine::System("azgaarAgentGui") {}

namespace {

struct Agent {
    const AzgaarJourney* sourceJourney = nullptr;
    AzgaarJourney ownedJourney = {};
    bool ownsJourney = false;
    AzgaarJourneyAgentState state = {};
    double position[3] = {};
    u32 sourceId = 0;
    u32 priority = 0;
    char label[256] = {};
    bool terrainRejected = false;
};

const AzgaarWorld* g_world = nullptr;
AzgaarHeightmapSource* g_heightSource = nullptr;
std::vector<Agent> g_agents;
std::vector<AzgaarAgentLabel> g_labels;
bool g_enabled = false;
bool g_debugPlaceholders = false;
float g_timeScale = 1.0f;
bool g_uploadActive = false;

const AzgaarJourney* agentJourney(const Agent& agent) {
    return agent.ownsJourney ? &agent.ownedJourney : agent.sourceJourney;
}

bool sampleGround(double x, double z, float* outY) {
    if (!g_world || !g_heightSource || !g_heightSource->vtable.heightAt) return false;
    const float y = g_heightSource->vtable.heightAt(g_heightSource,
                                                    static_cast<float>(x),
                                                    static_cast<float>(z));
    if (!std::isfinite(y) || y < azgaarSeaLevelMeters(g_world)) return false;
    if (outY) *outY = y;
    return true;
}

bool pathIsLand(const AzgaarJourney* journey) {
    if (!journey) return false;
    for (const AzgaarJourneySegment& segment : journey->segments) {
        AzgaarJourneyPath path = {};
        if (!azgaarJourneyBuildPath(g_world, segment, &path)) return false;
        for (size_t i = 0; i + 1u < path.points.size(); ++i) {
            const auto& a = path.points[i];
            const auto& b = path.points[i + 1u];
            const double length = std::hypot(b.x - a.x, b.z - a.z);
            const u32 steps = std::max(1u, static_cast<u32>(std::ceil(length / 16.0)));
            // Bound load-time work. A patrol leg that needs more samples is
            // rejected rather than validated with a coarse, potentially unsafe
            // stride.
            if (steps > 1024u) return false;
            for (u32 s = 0; s <= steps; ++s) {
                const double t = static_cast<double>(s) / static_cast<double>(steps);
                float y = 0.0f;
                if (!sampleGround(a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t, &y)) {
                    return false;
                }
            }
        }
        if (path.points.size() == 1u) {
            float y = 0.0f;
            if (!sampleGround(path.points[0].x, path.points[0].z, &y)) return false;
        }
    }
    return true;
}

void addAgent(const AzgaarJourney* journey,
              bool copyJourney,
              u32 sourceId,
              u32 priority,
              const char* label,
              bool validatePath) {
    if (!g_world || !journey) return;
    if (g_agents.size() >= AZGAAR_AGENT_MAX_RESIDENT) {
        utils::warn("Azgaar agents: deferring source %u (resident cap %u)",
                    sourceId,
                    AZGAAR_AGENT_MAX_RESIDENT);
        return;
    }
    if (!azgaarJourneyCanUseLandAgents(journey)) {
        utils::warn("Azgaar agents: source %u deferred (unsupported transport domain)", sourceId);
        return;
    }

    Agent agent = {};
    agent.sourceId = sourceId;
    agent.priority = priority;
    std::snprintf(agent.label, sizeof(agent.label), "%s", label);
    if (copyJourney) {
        agent.ownsJourney = true;
        agent.ownedJourney = *journey;
    } else {
        agent.sourceJourney = journey;
    }
    const AzgaarJourney* activeJourney = agentJourney(agent);
    azgaarJourneyAgentInit(g_world, activeJourney, &agent.state);
    if (!agent.state.valid) {
        utils::warn("Azgaar agents: source %u deferred (malformed journey polyline)", sourceId);
        return;
    }
    if (validatePath && !pathIsLand(activeJourney)) {
        utils::warn("Azgaar agents: source %u deferred (route crosses invalid terrain)", sourceId);
        return;
    }
    float ground = 0.0f;
    if (!sampleGround(agent.state.x, agent.state.z, &ground)) {
        utils::warn("Azgaar agents: source %u deferred (spawn is not on land)", sourceId);
        return;
    }
    agent.position[0] = agent.state.x;
    agent.position[1] = ground;
    agent.position[2] = agent.state.z;
    if (getenv("ENGINE_AZGAAR_AGENTS_DEBUG")) {
        u32 gridCell = 0xFFFFFFFFu;
        if (agent.state.segmentIndex < activeJourney->segments.size() &&
            agent.state.pointIndex < activeJourney->segments[agent.state.segmentIndex].points.size()) {
            const u32 packCell = activeJourney->segments[agent.state.segmentIndex]
                                     .points[agent.state.pointIndex]
                                     .cell;
            if (packCell < g_world->packCellCount) gridCell = g_world->packCells[packCell].gridCell;
        }
        utils::info("Azgaar agents: source=%u world=(%.1f, %.1f) gridCell=%u",
                    sourceId,
                    agent.position[0],
                    agent.position[2],
                    gridCell);
    }
    g_agents.push_back(std::move(agent));
}

void addAuthoredJourneys() {
    for (const AzgaarJourney& journey : g_world->journeys) {
        char label[256];
        const char* name = journey.name[0] ? journey.name : "Wandering NPC";
        std::snprintf(label, sizeof(label), "%s — Wandering NPC (placeholder)", name);
        addAgent(&journey, false, journey.id, 0u, label, false);
    }
}

void addZonePatrols() {
    if (!g_world->packDataValid) return;
    for (const AzgaarZone& zone : g_world->zones) {
        if (zone.cells.size() < 2u) {
            utils::warn("Azgaar agents: zone %u deferred (fewer than two cells)", zone.id);
            continue;
        }

        AzgaarJourney patrol = {};
        patrol.id = zone.id;
        std::snprintf(patrol.name, sizeof(patrol.name), "%s", zone.name);
        std::snprintf(patrol.type, sizeof(patrol.type), "Conflict patrol");
        patrol.segments.resize(1u);
        AzgaarJourneySegment& segment = patrol.segments[0];
        segment.id = zone.id;
        std::snprintf(segment.name, sizeof(segment.name), "%s", zone.name);
        std::snprintf(segment.transport, sizeof(segment.transport), "On foot (light)");
        segment.speed = 1.0f;

        const size_t wanted = std::min<size_t>(zone.cells.size(), 4u);
        u32 invalidCells = 0u;
        for (size_t k = 0; k < wanted; ++k) {
            const size_t cellIndex = wanted == 1u ? 0u : k * (zone.cells.size() - 1u) / (wanted - 1u);
            const u32 cell = zone.cells[cellIndex];
            if (cell >= g_world->packCellCount) {
                invalidCells++;
                continue;
            }
            const AzgaarPackCell& packCell = g_world->packCells[cell];
            if (packCell.height < AZGAAR_SEA_LEVEL_HEIGHT || packCell.biome == 0u) {
                invalidCells++;
                continue;
            }
            segment.points.push_back({packCell.x, packCell.y, cell});
        }
        if (invalidCells) {
            utils::warn("Azgaar agents: zone %u has %u invalid patrol cells", zone.id, invalidCells);
        }
        if (segment.points.size() < 2u) {
            utils::warn("Azgaar agents: zone %u deferred (no land patrol polyline)", zone.id);
            continue;
        }
        segment.from = segment.points.front().cell;
        segment.to = segment.points.back().cell;

        char label[256];
        const char* name = zone.name[0] ? zone.name : "Conflict zone";
        std::snprintf(label, sizeof(label), "%s — Conflict patrol (placeholder)", name);
        addAgent(&patrol, true, zone.id, 1u, label, true);
    }
}

void addEventMarkers() {
    const u32 invalid = 0xFFFFFFFFu;
    std::vector<u32> representatives;
    for (u32 i = 0; i < g_world->packCellCount; ++i) {
        const AzgaarPackCell& cell = g_world->packCells[i];
        if (cell.height < AZGAAR_SEA_LEVEL_HEIGHT || cell.biome == 0u) continue;
        if (cell.state >= representatives.size()) representatives.resize(cell.state + 1u, invalid);
        if (representatives[cell.state] == invalid) representatives[cell.state] = i;
    }

    for (const AzgaarEvent& event : g_world->events) {
        u32 stateId = 0u;
        if (std::strcmp(event.type, "vassalage") == 0) {
            stateId = event.vassal ? event.vassal : event.suzerain;
        } else if (!event.attackers.empty()) {
            stateId = event.attackers.front();
        } else if (!event.defenders.empty()) {
            stateId = event.defenders.front();
        }
        if (stateId == 0u || stateId >= representatives.size() || representatives[stateId] == invalid) {
            utils::warn("Azgaar agents: event %u deferred (no land state representative)", event.id);
            continue;
        }
        const u32 cellIndex = representatives[stateId];
        const AzgaarPackCell& cell = g_world->packCells[cellIndex];
        float cellWx = 0.0f;
        float cellWz = 0.0f;
        azgaarMapToWorld(g_world, cell.x, cell.y, &cellWx, &cellWz);
        bool overlaps = false;
        for (const Agent& agent : g_agents) {
            const double dx = agent.position[0] - cellWx;
            const double dz = agent.position[2] - cellWz;
            if (dx * dx + dz * dz < 16.0) {
                overlaps = true;
                break;
            }
        }
        if (overlaps) {
            utils::warn("Azgaar agents: event %u deferred (conflict marker overlaps an agent)", event.id);
            continue;
        }

        AzgaarJourney marker = {};
        marker.id = event.id;
        marker.segments.resize(1u);
        AzgaarJourneySegment& segment = marker.segments[0];
        segment.id = event.id;
        std::snprintf(segment.transport, sizeof(segment.transport), "Stay");
        segment.duration = 1.0f;
        segment.points.push_back({cell.x, cell.y, cellIndex});
        char label[256];
        const char* name = event.name[0] ? event.name : "Conflict";
        std::snprintf(label, sizeof(label), "%s — Conflict marker (placeholder)", name);
        addAgent(&marker, true, event.id, 2u, label, true);
    }
}

const char* markerRole(AzgaarMarkerKind kind) {
    switch (kind) {
        case AZGAAR_MARKER_PIRATE: return "Pirate";
        case AZGAAR_MARKER_BRIGAND: return "Brigand";
        case AZGAAR_MARKER_HILL_MONSTER: return "Hill monster";
        case AZGAAR_MARKER_LAKE_MONSTER: return "Lake monster";
        case AZGAAR_MARKER_SEA_MONSTER: return "Sea monster";
        default: return "Gameplay NPC";
    }
}

bool isGameplayMarker(AzgaarMarkerKind kind) {
    return kind == AZGAAR_MARKER_PIRATE || kind == AZGAAR_MARKER_BRIGAND ||
           kind == AZGAAR_MARKER_HILL_MONSTER || kind == AZGAAR_MARKER_LAKE_MONSTER ||
           kind == AZGAAR_MARKER_SEA_MONSTER;
}

void addMarkerPlaceholders() {
    if (!g_debugPlaceholders) return;
    for (const AzgaarMarker& marker : g_world->markers) {
        if (!isGameplayMarker(marker.kind)) continue;
        AzgaarJourney stationary = {};
        stationary.id = marker.id;
        stationary.segments.resize(1u);
        AzgaarJourneySegment& segment = stationary.segments[0];
        segment.id = marker.id;
        std::snprintf(segment.transport, sizeof(segment.transport), "Stay");
        segment.duration = 1.0f;
        segment.points.push_back({marker.x, marker.y, marker.cell});

        const char* role = markerRole(marker.kind);
        char label[256];
        if (!marker.name.empty()) {
            std::snprintf(label, sizeof(label), "%s — %s (placeholder)", marker.name.c_str(), role);
        } else {
            std::snprintf(label, sizeof(label), "%s (placeholder)", role);
        }
        addAgent(&stationary, true, marker.id, 3u, label, true);
    }
}

struct RenderCandidate {
    u32 index;
    double distance;
};

void debugFrame(double started, u32 rendered) {
    if (!getenv("ENGINE_AZGAAR_AGENTS_DEBUG")) return;
    static u32 frames = 0u;
    static double totalMs = 0.0;
    static double maxMs = 0.0;
    const double elapsedMs = static_cast<double>(utils::nanos() - started) / 1.0e6;
    if (elapsedMs > 1.0) {
        utils::info("Azgaar agents: slow frame=%u elapsed=%.3fms rendered=%u",
                    frames,
                    elapsedMs,
                    rendered);
    }
    totalMs += elapsedMs;
    maxMs = std::max(maxMs, elapsedMs);
    frames++;
    if (frames < 60u) return;
    utils::info("Azgaar agents: update frames=%u avg=%.3fms max=%.3fms resident=%u labels=%u rendered=%u",
                frames,
                totalMs / frames,
                maxMs,
                static_cast<u32>(g_agents.size()),
                static_cast<u32>(g_labels.size()),
                rendered);
    if (!g_labels.empty()) {
        const AzgaarAgentLabel& label = g_labels.front();
        utils::info("Azgaar agents: label0 source=%u position=(%.2f, %.2f)",
                    label.sourceId,
                    label.position[0],
                    label.position[2]);
    }
    frames = 0u;
    totalMs = 0.0;
    maxMs = 0.0;
}

}  // namespace

void AzgaarAgentsSystem::added() {
    g_world = loadingAzgaarGetWorld();
    g_heightSource = loadingAzgaarGetHeightmapSource();
    g_agents.clear();
    g_labels.clear();
    g_uploadActive = false;
    g_enabled = g_world && g_heightSource;
    if (const char* disabled = getenv("ENGINE_AZGAAR_AGENTS_DISABLED")) {
        if (disabled[0] && std::atoi(disabled) != 0) g_enabled = false;
    }
    const char* placeholders = getenv("ENGINE_AZGAAR_PLACEHOLDERS");
    g_debugPlaceholders = placeholders && std::atoi(placeholders) != 0;
    if (const char* scale = getenv("ENGINE_AZGAAR_AGENT_TIME_SCALE")) {
        g_timeScale = std::max(0.0f, static_cast<float>(std::atof(scale)));
    } else {
        g_timeScale = 1.0f;
    }
    if (!g_enabled) {
        utils::warn("Azgaar agents: world/height source unavailable or disabled");
        return;
    }

    addAuthoredJourneys();
    addZonePatrols();
    // Debug marker placeholders take precedence over event markers so the
    // explicit debug mode cannot be starved by the resident cap.
    addMarkerPlaceholders();
    addEventMarkers();
    utils::info("Azgaar agents: resident=%u max=%u rendered-cap=%u stream=%.0fm placeholders=%s",
                static_cast<u32>(g_agents.size()),
                AZGAAR_AGENT_MAX_RESIDENT,
                AZGAAR_AGENT_MAX_RENDERED,
                static_cast<double>(AZGAAR_AGENT_STREAM_RADIUS_M),
                g_debugPlaceholders ? "debug" : "selected");

    // Submit the initial dynamic instance buffer while the loading/gameplay
    // transition is still settling, rather than charging its first upload to
    // the first gameplay update.
    const float savedTimeScale = g_timeScale;
    g_timeScale = 0.0f;
    update();
    g_timeScale = savedTimeScale;
}

void AzgaarAgentsSystem::removed() {
    g_agents.clear();
    g_labels.clear();
    g_world = nullptr;
    g_heightSource = nullptr;
    g_enabled = false;
    if (g_uploadActive) engine::vulkanAzgaarPropsClearAgents();
    g_uploadActive = false;
}

void AzgaarAgentsSystem::update() {
    if (!g_enabled || !g_world || !g_heightSource) return;
    const double frameStarted = utils::nanos();

    engine::Entity* cameraEntity = engine::cameraGetEntity();
    engine::Transform* cameraTransform = cameraEntity
                                             ? getComponent(cameraEntity->scene,
                                                            engine::Transform,
                                                            cameraEntity->id)
                                             : nullptr;
    if (!cameraTransform) {
        g_labels.clear();
        if (g_uploadActive) engine::vulkanAzgaarPropsClearAgents();
        g_uploadActive = false;
        debugFrame(frameStarted, 0u);
        return;
    }
    const double cameraX = cameraTransform->pos[0];
    const double cameraZ = cameraTransform->pos[2];
    const double deltaSeconds = static_cast<double>(utils::timer.dt) * g_timeScale;

    g_labels.clear();
    std::vector<RenderCandidate> candidates;
    candidates.reserve(g_agents.size());
    for (u32 i = 0; i < g_agents.size(); ++i) {
        Agent& agent = g_agents[i];
        const AzgaarJourney* journey = agentJourney(agent);
        if (agent.state.valid && !agent.state.finished) {
            azgaarJourneyAgentAdvance(g_world, journey, deltaSeconds, &agent.state);
        }

        float ground = 0.0f;
        if (!sampleGround(agent.state.x, agent.state.z, &ground)) {
            if (!agent.terrainRejected) {
                utils::warn("Azgaar agents: source %u left valid terrain; hiding agent", agent.sourceId);
            }
            agent.terrainRejected = true;
            continue;
        }
        agent.terrainRejected = false;
        agent.position[0] = agent.state.x;
        agent.position[1] = ground;
        agent.position[2] = agent.state.z;

        const double dx = agent.position[0] - cameraX;
        const double dz = agent.position[2] - cameraZ;
        const double distance = std::sqrt(dx * dx + dz * dz);
        if (distance > AZGAAR_AGENT_STREAM_RADIUS_M) continue;
        candidates.push_back({i, distance});

        AzgaarAgentLabel label = {};
        label.position[0] = agent.position[0];
        label.position[1] = agent.position[1] + 2.2;
        label.position[2] = agent.position[2];
        label.distance = static_cast<float>(distance);
        label.sourceId = agent.sourceId;
        label.priority = agent.priority;
        std::snprintf(label.text, sizeof(label.text), "%s", agent.label);
        g_labels.push_back(label);
    }

    std::sort(candidates.begin(), candidates.end(), [](const RenderCandidate& a,
                                                        const RenderCandidate& b) {
        if (a.distance != b.distance) return a.distance < b.distance;
        return g_agents[a.index].sourceId < g_agents[b.index].sourceId;
    });
    const u32 renderCount = static_cast<u32>(std::min<size_t>(candidates.size(),
                                                               AZGAAR_AGENT_MAX_RENDERED));
    std::vector<engine::PropInstance> instances(renderCount);
    float aabbMin[3] = {FLT_MAX, FLT_MAX, FLT_MAX};
    float aabbMax[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
    for (u32 i = 0; i < renderCount; ++i) {
        const Agent& agent = g_agents[candidates[i].index];
        engine::PropInstance& instance = instances[i];
        instance = engine::PropInstance{};
        instance.pos[0] = static_cast<float>(agent.position[0]);
        instance.pos[1] = static_cast<float>(agent.position[1]);
        instance.pos[2] = static_cast<float>(agent.position[2]);
        instance.yaw = static_cast<float>(agent.state.yaw);
        instance.scale = 1.8f;
        instance.color[0] = agent.priority == 0u ? 0.72f : agent.priority == 1u ? 0.82f : 0.92f;
        instance.color[1] = agent.priority == 0u ? 0.80f : agent.priority == 1u ? 0.30f : 0.36f;
        instance.color[2] = agent.priority == 0u ? 0.92f : agent.priority == 1u ? 0.24f : 0.28f;
        instance.species = AZGAAR_PROP_NPC;
        instance.variant = 0u;
        instance.widthScale = 1.0f;
        for (u32 c = 0; c < 3u; ++c) {
            aabbMin[c] = std::min(aabbMin[c], instance.pos[c] - 2.0f);
            aabbMax[c] = std::max(aabbMax[c], instance.pos[c] + 2.0f);
        }
    }

    if (renderCount == 0u) {
        if (g_uploadActive) engine::vulkanAzgaarPropsClearAgents();
        g_uploadActive = false;
        debugFrame(frameStarted, 0u);
        return;
    }
    engine::PropTileRange range = {};
    range.species = AZGAAR_PROP_NPC;
    range.variant = 0u;
    range.start = 0u;
    range.count = renderCount;
    range.aabb[0] = aabbMin[0];
    range.aabb[1] = aabbMin[1];
    range.aabb[2] = aabbMin[2];
    range.aabb[3] = aabbMax[0];
    range.aabb[4] = aabbMax[1];
    range.aabb[5] = aabbMax[2];
    engine::vulkanAzgaarPropsSetAgents(instances.data(), renderCount, &range, 1u, aabbMin, aabbMax);
    g_uploadActive = true;
    debugFrame(frameStarted, renderCount);
}

u32 azgaarAgentsGetLabels(AzgaarAgentLabel* out, u32 cap) {
    if (!out || cap == 0u) return 0u;
    const u32 count = static_cast<u32>(std::min<size_t>(cap, g_labels.size()));
    if (count) std::memcpy(out, g_labels.data(), count * sizeof(AzgaarAgentLabel));
    return count;
}

}  // namespace game
