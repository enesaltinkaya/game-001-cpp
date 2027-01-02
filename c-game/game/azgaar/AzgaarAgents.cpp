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
    AzgaarJourneyTransportDomain domain = AZGAAR_JOURNEY_TRANSPORT_UNKNOWN;
    AzgaarJourneyTransportDomain forcedDomain = AZGAAR_JOURNEY_TRANSPORT_UNKNOWN;
    double position[3] = {};
    u32 sourceId = 0;
    u32 priority = 0;
    char label[256] = {};
    bool terrainRejected = false;
    bool stationary = false;
};

const AzgaarWorld* g_world = nullptr;
AzgaarHeightmapSource* g_heightSource = nullptr;
std::vector<Agent> g_agents;
std::vector<AzgaarAgentLabel> g_labels;
bool g_enabled = false;
bool g_debugPlaceholders = false;
float g_timeScale = 1.0f;
bool g_uploadActive = false;

constexpr float AZGAAR_AGENT_AIR_CLEARANCE_M = 80.0f;

u32 agentResidentCap() {
    return g_debugPlaceholders ? AZGAAR_AGENT_MAX_RESIDENT_DEBUG
                               : AZGAAR_AGENT_MAX_RESIDENT;
}

const AzgaarJourney* agentJourney(const Agent& agent) {
    return agent.ownsJourney ? &agent.ownedJourney : agent.sourceJourney;
}

bool sampleTerrain(double x, double z, float* outY) {
    if (!g_world || !g_heightSource || !g_heightSource->vtable.heightAt) return false;
    const float y = g_heightSource->vtable.heightAt(g_heightSource,
                                                    static_cast<float>(x),
                                                    static_cast<float>(z));
    if (!std::isfinite(y)) return false;
    if (outY) *outY = y;
    return true;
}

AzgaarJourneyTransportDomain placeholderDomainAt(double x, double z) {
    float ground = 0.0f;
    if (!sampleTerrain(x, z, &ground)) return AZGAAR_JOURNEY_TRANSPORT_UNKNOWN;
    return ground < azgaarSeaLevelMeters(g_world)
        ? AZGAAR_JOURNEY_TRANSPORT_WATER
        : AZGAAR_JOURNEY_TRANSPORT_LAND;
}

AzgaarJourneyTransportDomain firstJourneyDomain(const AzgaarJourney* journey) {
    if (journey) {
        for (const AzgaarJourneySegment& segment : journey->segments) {
            const AzgaarJourneyTransportDomain domain =
                azgaarJourneyTransportDomain(segment.transport);
            if (domain != AZGAAR_JOURNEY_TRANSPORT_STAY &&
                domain != AZGAAR_JOURNEY_TRANSPORT_UNKNOWN) {
                return domain;
            }
        }
    }
    return AZGAAR_JOURNEY_TRANSPORT_LAND;
}

AzgaarJourneyTransportDomain agentDomain(const Agent& agent) {
    const AzgaarJourney* journey = agentJourney(agent);
    if (!journey || journey->segments.empty()) return AZGAAR_JOURNEY_TRANSPORT_UNKNOWN;
    if (agent.forcedDomain != AZGAAR_JOURNEY_TRANSPORT_UNKNOWN) return agent.forcedDomain;

    AzgaarJourneyTransportDomain domain = firstJourneyDomain(journey);
    const size_t last = std::min<size_t>(agent.state.segmentIndex, journey->segments.size() - 1u);
    for (size_t i = 0u; i <= last; ++i) {
        const AzgaarJourneyTransportDomain segmentDomain =
            azgaarJourneyTransportDomain(journey->segments[i].transport);
        if (segmentDomain != AZGAAR_JOURNEY_TRANSPORT_STAY &&
            segmentDomain != AZGAAR_JOURNEY_TRANSPORT_UNKNOWN) {
            domain = segmentDomain;
        }
    }
    return domain;
}

bool sampleDomain(AzgaarJourneyTransportDomain domain, double x, double z, float* outY) {
    float ground = 0.0f;
    if (!sampleTerrain(x, z, &ground)) return false;
    const float seaLevel = azgaarSeaLevelMeters(g_world);
    switch (domain) {
        case AZGAAR_JOURNEY_TRANSPORT_LAND:
            if (ground < seaLevel) return false;
            if (outY) *outY = ground;
            return true;
        case AZGAAR_JOURNEY_TRANSPORT_WATER:
            if (ground >= seaLevel) return false;
            if (outY) *outY = seaLevel;
            return true;
        case AZGAAR_JOURNEY_TRANSPORT_AIR:
            if (outY) *outY = std::max(ground, seaLevel) + AZGAAR_AGENT_AIR_CLEARANCE_M;
            return true;
        default:
            return false;
    }
}

bool pathIsValid(const AzgaarJourney* journey,
                 AzgaarJourneyTransportDomain forcedDomain) {
    if (!journey || journey->segments.empty()) return false;
    AzgaarJourneyTransportDomain domain = forcedDomain != AZGAAR_JOURNEY_TRANSPORT_UNKNOWN
                                              ? forcedDomain
                                              : firstJourneyDomain(journey);
    for (const AzgaarJourneySegment& segment : journey->segments) {
        const AzgaarJourneyTransportDomain authoredDomain =
            azgaarJourneyTransportDomain(segment.transport);
        if (authoredDomain == AZGAAR_JOURNEY_TRANSPORT_UNKNOWN) return false;
        if (forcedDomain != AZGAAR_JOURNEY_TRANSPORT_UNKNOWN) {
            domain = forcedDomain;
        } else if (authoredDomain != AZGAAR_JOURNEY_TRANSPORT_STAY) {
            domain = authoredDomain;
        }

        AzgaarJourneyPath path = {};
        if (!azgaarJourneyBuildPath(g_world, segment, &path)) return false;
        for (size_t i = 0; i + 1u < path.points.size(); ++i) {
            const auto& a = path.points[i];
            const auto& b = path.points[i + 1u];
            const double length = std::hypot(b.x - a.x, b.z - a.z);
            const u32 steps = std::max(1u, static_cast<u32>(std::ceil(length / 16.0)));
            // Bound load-time work. A route leg that needs more samples is
            // rejected rather than validated with a coarse, potentially unsafe
            // stride.
            if (steps > 1024u) return false;
            if (domain == AZGAAR_JOURNEY_TRANSPORT_AIR) continue;
            for (u32 s = 0; s <= steps; ++s) {
                const double t = static_cast<double>(s) / static_cast<double>(steps);
                float y = 0.0f;
                if (!sampleDomain(domain,
                                  a.x + (b.x - a.x) * t,
                                  a.z + (b.z - a.z) * t,
                                  &y)) {
                    return false;
                }
            }
        }
        if (path.points.size() == 1u && domain != AZGAAR_JOURNEY_TRANSPORT_AIR) {
            float y = 0.0f;
            if (!sampleDomain(domain, path.points[0].x, path.points[0].z, &y)) return false;
        }
    }
    return true;
}

bool addAgent(const AzgaarJourney* journey,
              bool copyJourney,
              u32 sourceId,
              u32 priority,
              const char* label,
              bool validatePath,
              AzgaarJourneyTransportDomain forcedDomain = AZGAAR_JOURNEY_TRANSPORT_UNKNOWN,
              bool stationary = false) {
    if (!g_world || !journey) return false;
    const u32 residentCap = agentResidentCap();
    if (g_agents.size() >= residentCap) {
        utils::warn("Azgaar agents: deferring source %u (resident cap %u)",
                    sourceId,
                    residentCap);
        return false;
    }
    if (!azgaarJourneyCanUseAgents(journey)) {
        utils::warn("Azgaar agents: source %u deferred (unsupported transport domain)", sourceId);
        return false;
    }

    Agent agent = {};
    agent.sourceId = sourceId;
    agent.priority = priority;
    agent.forcedDomain = forcedDomain;
    agent.stationary = stationary;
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
        return false;
    }
    if (validatePath && !pathIsValid(activeJourney, forcedDomain)) {
        utils::warn("Azgaar agents: source %u deferred (route crosses invalid terrain)", sourceId);
        return false;
    }
    agent.domain = agentDomain(agent);
    float y = 0.0f;
    if (!sampleDomain(agent.domain, agent.state.x, agent.state.z, &y)) {
        utils::warn("Azgaar agents: source %u deferred (spawn is outside its transport domain)",
                    sourceId);
        return false;
    }
    agent.position[0] = agent.state.x;
    agent.position[1] = y;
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
        utils::info("Azgaar agents: source=%u domain=%d world=(%.1f, %.1f) gridCell=%u",
                    sourceId,
                    static_cast<int>(agent.domain),
                    agent.position[0],
                    agent.position[2],
                    gridCell);
    }
    g_agents.push_back(std::move(agent));
    return true;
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

void addSeaRoutes() {
    constexpr u32 candidateCap = 64u;
    constexpr u32 agentCap = 8u;
    constexpr float fallbackSpeedKmh = 8.0f;
    const u32 routeCount = static_cast<u32>(g_world->routes.size());
    u32 authored = 0u;
    u32 candidates = 0u;
    u32 accepted = 0u;
    u32 rejected = 0u;
    u32 shortRoutes = 0u;
    u32 invalidCells = 0u;
    u32 landCells = 0u;

    for (u32 routeIndex = 0u; routeIndex < routeCount; ++routeIndex) {
        const AzgaarRoute& route = g_world->routes[routeIndex];
        if (route.group != AZGAAR_ROUTE_SEAROUTE) continue;
        authored++;
        if (route.points.size() < 2u) {
            shortRoutes++;
            continue;
        }
        if (!g_world->packDataValid) continue;
        if (accepted >= agentCap || candidates >= candidateCap) continue;

        bool waterCells = true;
        for (const AzgaarRoutePoint& point : route.points) {
            if (point.cell >= g_world->packCellCount) {
                invalidCells++;
                waterCells = false;
                break;
            }
            if (g_world->packCells[point.cell].height >= AZGAAR_SEA_LEVEL_HEIGHT) {
                landCells++;
                waterCells = false;
                break;
            }
        }
        if (!waterCells) continue;
        candidates++;

        char routeName[64];
        if (route.name[0]) {
            std::snprintf(routeName, sizeof(routeName), "%s", route.name);
        } else {
            std::snprintf(routeName, sizeof(routeName), "Sea route %u", routeIndex);
        }
        AzgaarJourney voyage = {};
        voyage.id = routeIndex;
        std::snprintf(voyage.name, sizeof(voyage.name), "%s", routeName);
        std::snprintf(voyage.type, sizeof(voyage.type), "Sea route");
        voyage.segments.resize(1u);
        AzgaarJourneySegment& segment = voyage.segments[0];
        segment.id = routeIndex;
        std::snprintf(segment.name, sizeof(segment.name), "%s", routeName);
        std::snprintf(segment.transport, sizeof(segment.transport), "Sailing boat");
        segment.speed = fallbackSpeedKmh;
        segment.points = route.points;
        segment.from = segment.points.front().cell;
        segment.to = segment.points.back().cell;

        char label[256];
        std::snprintf(label, sizeof(label), "%s — Sea route (placeholder)", routeName);
        if (addAgent(&voyage, true, routeIndex, 1u, label, true)) accepted++;
        else rejected++;
    }
    utils::info("Azgaar agents: sea routes authored=%u candidates=%u implemented=%u rejected=%u deferred=%u candidate-cap=%u agent-cap=%u short=%u invalid-cells=%u land-cells=%u pack-valid=%s",
                authored,
                candidates,
                accepted,
                rejected,
                authored - accepted,
                candidateCap,
                agentCap,
                shortRoutes,
                invalidCells,
                landCells,
                g_world->packDataValid ? "true" : "false");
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

const char* markerRole(const AzgaarMarker& marker) {
    switch (marker.kind) {
        case AZGAAR_MARKER_PIRATE: return "Pirate";
        case AZGAAR_MARKER_BRIGAND: return "Brigand";
        case AZGAAR_MARKER_HILL_MONSTER: return "Hill monster";
        case AZGAAR_MARKER_LAKE_MONSTER: return "Lake monster";
        case AZGAAR_MARKER_SEA_MONSTER: return "Sea monster";
        case AZGAAR_MARKER_DUNGEON: return "Dungeon";
        case AZGAAR_MARKER_ENCOUNTER: return "Random encounter";
        case AZGAAR_MARKER_PORTAL: return "Portal";
        default: break;
    }
    return marker.type.empty() ? "Marker" : marker.type.c_str();
}

bool addStationaryPlaceholder(float mapX,
                              float mapY,
                              u32 cell,
                              u32 sourceId,
                              u32 priority,
                              const char* label) {
    if (!g_world) return false;
    float wx = 0.0f;
    float wz = 0.0f;
    azgaarMapToWorld(g_world, mapX, mapY, &wx, &wz);
    const AzgaarJourneyTransportDomain domain = placeholderDomainAt(wx, wz);
    if (domain == AZGAAR_JOURNEY_TRANSPORT_UNKNOWN) {
        utils::warn("Azgaar agents: placeholder source %u deferred (invalid terrain)", sourceId);
        return false;
    }

    AzgaarJourney stationary = {};
    stationary.id = sourceId;
    stationary.segments.resize(1u);
    AzgaarJourneySegment& segment = stationary.segments[0];
    segment.id = sourceId;
    std::snprintf(segment.transport, sizeof(segment.transport), "Stay");
    segment.duration = 1.0f;
    segment.points.push_back({mapX, mapY, cell});
    return addAgent(&stationary, true, sourceId, priority, label, false, domain, true);
}

void addMarkerPlaceholders() {
    if (!g_debugPlaceholders) return;
    u32 accepted = 0u;
    u32 rejected = 0u;
    for (const AzgaarMarker& marker : g_world->markers) {
        if (marker.disposition != AZGAAR_MARKER_DISPOSITION_PLACEHOLDER) continue;
        const char* role = markerRole(marker);
        char label[256];
        if (!marker.name.empty()) {
            std::snprintf(label, sizeof(label), "%s — %s (placeholder)", marker.name.c_str(), role);
        } else {
            std::snprintf(label, sizeof(label), "%s (placeholder)", role);
        }
        if (addStationaryPlaceholder(marker.x, marker.y, marker.cell, marker.id, 3u, label)) {
            accepted++;
        } else {
            rejected++;
        }
    }
    utils::info("Azgaar agents: deferred marker placeholders accepted=%u rejected=%u",
                accepted,
                rejected);
}

bool goodMarketFallback(const AzgaarGood& good, float* mapX, float* mapY, u32* cell) {
    if (!g_world || g_world->markets.empty() || g_world->metersPerPixel <= 0.0) return false;
    const size_t marketIndex = good.id > 0u
        ? (good.id - 1u) % g_world->markets.size()
        : 0u;
    const AzgaarMarket& market = g_world->markets[marketIndex];
    for (const AzgaarSettlement& settlement : g_world->settlements) {
        if (settlement.sourceId != market.centerBurgId) continue;
        if (placeholderDomainAt(settlement.wx, settlement.wz) == AZGAAR_JOURNEY_TRANSPORT_UNKNOWN)
            return false;
        *mapX = static_cast<float>(static_cast<double>(g_world->widthPx) * 0.5 -
                                   static_cast<double>(settlement.wx) / g_world->metersPerPixel);
        *mapY = static_cast<float>(static_cast<double>(g_world->heightPx) * 0.5 -
                                   static_cast<double>(settlement.wz) / g_world->metersPerPixel);
        *cell = 0xFFFFFFFFu;
        return true;
    }
    return false;
}

void addGoodPlaceholders() {
    if (!g_debugPlaceholders) return;
    const u32 invalid = 0xFFFFFFFFu;
    std::vector<u32> representative(g_world->goods.size(), invalid);
    for (size_t i = 0u; i < g_world->packCells.size(); ++i) {
        const AzgaarPackCell& cell = g_world->packCells[i];
        if (cell.good == 0u) continue;
        const AzgaarGood* good = azgaarWorldGoodById(g_world, cell.good);
        if (!good || good->disposition != AZGAAR_GOOD_DISPOSITION_PLACEHOLDER) continue;
        const size_t goodIndex = static_cast<size_t>(good - g_world->goods.data());
        if (representative[goodIndex] != invalid) continue;
        float wx = 0.0f;
        float wz = 0.0f;
        azgaarMapToWorld(g_world, cell.x, cell.y, &wx, &wz);
        if (placeholderDomainAt(wx, wz) == AZGAAR_JOURNEY_TRANSPORT_UNKNOWN) continue;
        representative[goodIndex] = static_cast<u32>(i);
    }

    u32 accepted = 0u;
    u32 rejected = 0u;
    u32 noLocation = 0u;
    u32 fallback = 0u;
    for (size_t i = 0u; i < g_world->goods.size(); ++i) {
        const AzgaarGood& good = g_world->goods[i];
        if (good.disposition != AZGAAR_GOOD_DISPOSITION_PLACEHOLDER) continue;
        float mapX = 0.0f;
        float mapY = 0.0f;
        u32 cellId = invalid;
        bool marketFallback = false;
        if (representative[i] == invalid) {
            if (!goodMarketFallback(good, &mapX, &mapY, &cellId)) {
                noLocation++;
                utils::warn("Azgaar agents: good %u placeholder deferred (no authored location)",
                            good.id);
                continue;
            }
            marketFallback = true;
            fallback++;
        } else {
            const AzgaarPackCell& cell = g_world->packCells[representative[i]];
            mapX = cell.x;
            mapY = cell.y;
            cellId = cell.id;
        }
        const char* name = good.name[0] ? good.name : "Good";
        char label[256];
        if (marketFallback) {
            std::snprintf(label, sizeof(label), "%s — resource (placeholder; market fallback)", name);
        } else {
            std::snprintf(label, sizeof(label), "%s — resource (placeholder)", name);
        }
        if (addStationaryPlaceholder(mapX, mapY, cellId, good.id, 4u, label)) {
            accepted++;
        } else {
            rejected++;
        }
    }
    utils::info("Azgaar agents: deferred good placeholders accepted=%u rejected=%u no-location=%u fallback=%u",
                accepted,
                rejected,
                noLocation,
                fallback);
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
    addSeaRoutes();
    // Debug marker/good placeholders take precedence over event markers so the
    // explicit debug mode cannot be starved by the resident cap.
    addMarkerPlaceholders();
    addGoodPlaceholders();
    addEventMarkers();
    utils::info("Azgaar agents: resident=%u max=%u rendered-cap=%u stream=%.0fm placeholders=%s",
                static_cast<u32>(g_agents.size()),
                agentResidentCap(),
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
        if (!agent.stationary) {
            const AzgaarJourney* journey = agentJourney(agent);
            if (agent.state.valid && !agent.state.finished) {
                azgaarJourneyAgentAdvance(g_world, journey, deltaSeconds, &agent.state);
            }

            const AzgaarJourneyTransportDomain domain = agentDomain(agent);
            float y = 0.0f;
            if (!sampleDomain(domain, agent.state.x, agent.state.z, &y)) {
                if (!agent.terrainRejected) {
                    utils::warn("Azgaar agents: source %u left valid terrain for its transport domain; hiding agent",
                                agent.sourceId);
                }
                agent.terrainRejected = true;
                continue;
            }
            agent.domain = domain;
            agent.terrainRejected = false;
            agent.position[0] = agent.state.x;
            agent.position[1] = y;
            agent.position[2] = agent.state.z;
        }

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
        if (agent.domain == AZGAAR_JOURNEY_TRANSPORT_WATER) {
            instance.color[0] = 0.25f;
            instance.color[1] = 0.55f;
            instance.color[2] = 0.95f;
        } else if (agent.domain == AZGAAR_JOURNEY_TRANSPORT_AIR) {
            instance.color[0] = 0.85f;
            instance.color[1] = 0.85f;
            instance.color[2] = 0.55f;
        } else {
            instance.color[0] = agent.priority == 0u ? 0.72f : agent.priority == 1u ? 0.82f : 0.92f;
            instance.color[1] = agent.priority == 0u ? 0.80f : agent.priority == 1u ? 0.30f : 0.36f;
            instance.color[2] = agent.priority == 0u ? 0.92f : agent.priority == 1u ? 0.24f : 0.28f;
        }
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
