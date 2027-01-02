#pragma once

#include "azgaar/AzgaarWorld.h"
#include <vector>

namespace game {

struct AzgaarJourneyPathPoint {
    double x;
    double z;
    double distance;  // metres from the start of this segment
};

struct AzgaarJourneyPath {
    std::vector<AzgaarJourneyPathPoint> points;
    double lengthMeters = 0.0;
};

// Transport names are FMG's authored names, not a second transport registry.
// Stay is domain-neutral; the other domains select the agent's height and
// terrain-validation rules. Unknown names remain explicit deferrals.
enum AzgaarJourneyTransportDomain {
    AZGAAR_JOURNEY_TRANSPORT_UNKNOWN = 0,
    AZGAAR_JOURNEY_TRANSPORT_STAY,
    AZGAAR_JOURNEY_TRANSPORT_LAND,
    AZGAAR_JOURNEY_TRANSPORT_WATER,
    AZGAAR_JOURNEY_TRANSPORT_AIR,
};

AzgaarJourneyTransportDomain azgaarJourneyTransportDomain(const char* transport);
bool azgaarJourneyTransportIsStay(const char* transport);
bool azgaarJourneyTransportIsLand(const char* transport);
bool azgaarJourneyTransportIsWater(const char* transport);
bool azgaarJourneyTransportIsAir(const char* transport);
bool azgaarJourneyCanUseLandAgents(const AzgaarJourney* journey);
bool azgaarJourneyCanUseAgents(const AzgaarJourney* journey);

// Build a world-space polyline and its cumulative metre distances. Stay paths
// contain one point and have zero length. Invalid or empty routes return false.
bool azgaarJourneyBuildPath(const AzgaarWorld* world,
                            const AzgaarJourneySegment& segment,
                            AzgaarJourneyPath* outPath);

// FMG speeds are distance-units per hour. The map's distance unit is converted
// independently of its pixel scale; px uses metersPerPixel directly.
double azgaarJourneySpeedMetersPerSecond(const AzgaarWorld* world,
                                         const AzgaarJourneySegment& segment);

struct AzgaarJourneyAgentState {
    u32 segmentIndex = 0;
    u32 pointIndex = 0;
    double segmentDistance = 0.0;
    double waitRemaining = 0.0;
    double x = 0.0;
    double z = 0.0;
    double yaw = 0.0;
    bool valid = false;
    bool finished = false;
    AzgaarJourneyPath path;
};

void azgaarJourneyAgentInit(const AzgaarWorld* world,
                            const AzgaarJourney* journey,
                            AzgaarJourneyAgentState* outState);

// Advance by seconds. Explicit segment.duration values are hours and take
// precedence over speed, matching FMG. Stay durations are hours as well.
void azgaarJourneyAgentAdvance(const AzgaarWorld* world,
                               const AzgaarJourney* journey,
                               double deltaSeconds,
                               AzgaarJourneyAgentState* state);

}  // namespace game
