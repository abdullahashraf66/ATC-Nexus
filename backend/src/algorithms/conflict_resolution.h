#pragma once

#include "models/aircraft.h"
#include "algorithms/collision_detection.h"
#include <string>
#include <vector>

namespace atc {

struct ResolutionPlan {
    bool resolved = false;
    std::string targetAircraftId;
    std::string targetCallsign;
    std::string maneuverType; // ALTITUDE_CLIMB, ALTITUDE_DESCENT, HEADING_RIGHT, HEADING_LEFT
    double newHeadingDeg = 0.0;
    double newTargetAltitudeFt = 0.0;
    bool secondaryConflictFree = false;
    std::string explanation;
    std::vector<GeoPoint> originalTrajectory;
    std::vector<GeoPoint> proposedTrajectory;
};

class ConflictResolver {
public:
    // Evaluates candidate maneuvers and checks EVERY other aircraft for secondary conflicts
    static ResolutionPlan resolveConflict(
        const ConflictInfo& conflict,
        std::vector<Aircraft>& fleet,
        const SeparationThresholds& thresholds = SeparationThresholds{}
    );
};

} // namespace atc
