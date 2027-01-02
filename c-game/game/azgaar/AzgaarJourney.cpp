#include "azgaar/AzgaarJourney.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace game {
namespace {

std::string lowerTransport(const char* transport) {
    std::string result = transport ? transport : "";
    for (char& c : result) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return result;
}

bool startsWith(const std::string& value, const char* prefix) {
    const size_t length = std::strlen(prefix);
    return value.size() >= length && value.compare(0, length, prefix) == 0;
}

bool contains(const std::string& value, const char* part) {
    return value.find(part) != std::string::npos;
}

double distanceUnitMeters(const AzgaarWorld* world) {
    if (!world) return 1.0;
    if (std::strcmp(world->distanceUnit, "px") == 0) return world->metersPerPixel;
    if (std::strcmp(world->distanceUnit, "km") == 0) return 1000.0;
    if (std::strcmp(world->distanceUnit, "mi") == 0) return 1609.344;
    if (std::strcmp(world->distanceUnit, "m") == 0) return 1.0;
    if (std::strcmp(world->distanceUnit, "ft") == 0) return 0.3048;
    return 1.0;
}

void sampleCurrent(AzgaarJourneyAgentState* state) {
    if (!state || !state->valid || state->path.points.empty()) return;
    const auto& points = state->path.points;
    if (points.size() == 1u || state->path.lengthMeters <= 0.0) {
        state->x = points.front().x;
        state->z = points.front().z;
        return;
    }

    while (state->pointIndex + 1u < points.size() &&
           points[state->pointIndex + 1u].distance <= state->segmentDistance) {
        state->pointIndex++;
    }
    if (state->pointIndex + 1u >= points.size()) {
        state->x = points.back().x;
        state->z = points.back().z;
        return;
    }

    const AzgaarJourneyPathPoint& a = points[state->pointIndex];
    const AzgaarJourneyPathPoint& b = points[state->pointIndex + 1u];
    const double span = b.distance - a.distance;
    const double t = span > 0.0
                         ? std::clamp((state->segmentDistance - a.distance) / span, 0.0, 1.0)
                         : 0.0;
    state->x = a.x + (b.x - a.x) * t;
    state->z = a.z + (b.z - a.z) * t;
    const double dx = b.x - a.x;
    const double dz = b.z - a.z;
    if (dx * dx + dz * dz > 1.0e-12) state->yaw = std::atan2(dx, dz);
}

bool enterSegment(const AzgaarWorld* world,
                  const AzgaarJourney* journey,
                  AzgaarJourneyAgentState* state) {
    if (!state || !journey) return false;
    state->pointIndex = 0u;
    state->segmentDistance = 0.0;
    state->waitRemaining = 0.0;
    state->path = AzgaarJourneyPath{};
    if (state->segmentIndex >= journey->segments.size()) {
        state->finished = true;
        state->valid = false;
        return false;
    }

    const AzgaarJourneySegment& segment = journey->segments[state->segmentIndex];
    if (!azgaarJourneyBuildPath(world, segment, &state->path)) {
        state->valid = false;
        state->finished = true;
        return false;
    }
    state->valid = true;
    state->finished = false;
    if (azgaarJourneyTransportIsStay(segment.transport)) {
        state->waitRemaining = std::max(0.0, static_cast<double>(segment.duration) * 3600.0);
    }
    sampleCurrent(state);
    return true;
}

}  // namespace

AzgaarJourneyTransportDomain azgaarJourneyTransportDomain(const char* transport) {
    const std::string name = lowerTransport(transport);
    if (name == "stay") return AZGAAR_JOURNEY_TRANSPORT_STAY;
    if (startsWith(name, "on foot") || startsWith(name, "horseback") ||
        startsWith(name, "carriage") || startsWith(name, "stagecoach") ||
        startsWith(name, "train") || startsWith(name, "automobile") ||
        startsWith(name, "modern automobile")) {
        return AZGAAR_JOURNEY_TRANSPORT_LAND;
    }
    // Check air before water so names such as "airship" are not classified as
    // ships merely because they contain "ship".
    if (contains(name, "air") || startsWith(name, "fly") || contains(name, "flight") ||
        contains(name, "plane") || contains(name, "aircraft") || contains(name, "glider") ||
        contains(name, "dragon") || contains(name, "griffin")) {
        return AZGAAR_JOURNEY_TRANSPORT_AIR;
    }
    if (contains(name, "boat") || contains(name, "ship") || contains(name, "sail") ||
        contains(name, "ferry") || contains(name, "canoe") || contains(name, "raft") ||
        contains(name, "rowing") || contains(name, "paddle") || contains(name, "submarine")) {
        return AZGAAR_JOURNEY_TRANSPORT_WATER;
    }
    return AZGAAR_JOURNEY_TRANSPORT_UNKNOWN;
}

bool azgaarJourneyTransportIsStay(const char* transport) {
    return azgaarJourneyTransportDomain(transport) == AZGAAR_JOURNEY_TRANSPORT_STAY;
}

bool azgaarJourneyTransportIsLand(const char* transport) {
    const AzgaarJourneyTransportDomain domain = azgaarJourneyTransportDomain(transport);
    return domain == AZGAAR_JOURNEY_TRANSPORT_LAND || domain == AZGAAR_JOURNEY_TRANSPORT_STAY;
}

bool azgaarJourneyTransportIsWater(const char* transport) {
    return azgaarJourneyTransportDomain(transport) == AZGAAR_JOURNEY_TRANSPORT_WATER;
}

bool azgaarJourneyTransportIsAir(const char* transport) {
    return azgaarJourneyTransportDomain(transport) == AZGAAR_JOURNEY_TRANSPORT_AIR;
}

bool azgaarJourneyCanUseLandAgents(const AzgaarJourney* journey) {
    if (!journey || journey->segments.empty()) return false;
    for (const AzgaarJourneySegment& segment : journey->segments) {
        if (!azgaarJourneyTransportIsLand(segment.transport)) return false;
    }
    return true;
}

bool azgaarJourneyCanUseAgents(const AzgaarJourney* journey) {
    if (!journey || journey->segments.empty()) return false;
    for (const AzgaarJourneySegment& segment : journey->segments) {
        if (azgaarJourneyTransportDomain(segment.transport) == AZGAAR_JOURNEY_TRANSPORT_UNKNOWN) {
            return false;
        }
    }
    return true;
}

bool azgaarJourneyBuildPath(const AzgaarWorld* world,
                            const AzgaarJourneySegment& segment,
                            AzgaarJourneyPath* outPath) {
    if (!outPath) return false;
    *outPath = AzgaarJourneyPath{};
    if (!world || world->metersPerPixel <= 0.0 || segment.points.empty()) return false;
    const bool stay = azgaarJourneyTransportIsStay(segment.transport);
    if (!stay && segment.points.size() < 2u) return false;

    const size_t count = stay ? 1u : segment.points.size();
    outPath->points.reserve(count);
    double previousX = 0.0;
    double previousZ = 0.0;
    for (size_t i = 0; i < count; ++i) {
        const AzgaarRoutePoint& source = segment.points[i];
        if (!std::isfinite(source.x) || !std::isfinite(source.y)) {
            outPath->points.clear();
            outPath->lengthMeters = 0.0;
            return false;
        }
        const double x = -((static_cast<double>(source.x) - world->widthPx * 0.5) *
                           world->metersPerPixel);
        const double z = -((static_cast<double>(source.y) - world->heightPx * 0.5) *
                           world->metersPerPixel);
        if (!std::isfinite(x) || !std::isfinite(z)) {
            outPath->points.clear();
            outPath->lengthMeters = 0.0;
            return false;
        }
        double distance = 0.0;
        if (i > 0u) distance = outPath->lengthMeters + std::hypot(x - previousX, z - previousZ);
        outPath->points.push_back({x, z, distance});
        outPath->lengthMeters = distance;
        previousX = x;
        previousZ = z;
    }
    if (stay) outPath->lengthMeters = 0.0;
    return true;
}

double azgaarJourneySpeedMetersPerSecond(const AzgaarWorld* world,
                                         const AzgaarJourneySegment& segment) {
    if (!world || segment.speed <= 0.0f) return 0.0;
    return static_cast<double>(segment.speed) * distanceUnitMeters(world) / 3600.0;
}

void azgaarJourneyAgentInit(const AzgaarWorld* world,
                            const AzgaarJourney* journey,
                            AzgaarJourneyAgentState* outState) {
    if (!outState) return;
    *outState = AzgaarJourneyAgentState{};
    if (!world || !journey || journey->segments.empty()) return;
    enterSegment(world, journey, outState);
}

void azgaarJourneyAgentAdvance(const AzgaarWorld* world,
                               const AzgaarJourney* journey,
                               double deltaSeconds,
                               AzgaarJourneyAgentState* state) {
    if (!state || !state->valid || state->finished || !journey || deltaSeconds <= 0.0) return;
    double remaining = deltaSeconds;

    while (remaining > 0.0 && state->valid && !state->finished) {
        if (state->segmentIndex >= journey->segments.size()) {
            state->finished = true;
            state->valid = false;
            break;
        }
        const AzgaarJourneySegment& segment = journey->segments[state->segmentIndex];
        if (azgaarJourneyTransportIsStay(segment.transport)) {
            if (state->waitRemaining > remaining) {
                state->waitRemaining -= remaining;
                remaining = 0.0;
                break;
            }
            remaining -= state->waitRemaining;
            state->waitRemaining = 0.0;
            state->segmentIndex++;
            if (!enterSegment(world, journey, state)) break;
            continue;
        }

        if (state->path.lengthMeters <= 0.0) {
            state->segmentIndex++;
            if (!enterSegment(world, journey, state)) break;
            continue;
        }
        const double durationHours = static_cast<double>(segment.duration);
        const double speed = durationHours > 0.0
                                 ? state->path.lengthMeters / (durationHours * 3600.0)
                                 : azgaarJourneySpeedMetersPerSecond(world, segment);
        if (speed <= 0.0) {
            state->segmentIndex++;
            if (!enterSegment(world, journey, state)) break;
            continue;
        }

        const double remainingDistance = state->path.lengthMeters - state->segmentDistance;
        const double travelDistance = speed * remaining;
        const double epsilon = 1.0e-9 * std::max(1.0, remainingDistance);
        if (travelDistance + epsilon < remainingDistance) {
            state->segmentDistance += travelDistance;
            remaining = 0.0;
            break;
        }
        remaining -= remainingDistance / speed;
        state->segmentDistance = state->path.lengthMeters;
        sampleCurrent(state);
        state->segmentIndex++;
        if (!enterSegment(world, journey, state)) break;
    }

    sampleCurrent(state);
}

}  // namespace game
