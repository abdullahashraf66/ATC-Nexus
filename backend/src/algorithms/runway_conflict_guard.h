#pragma once

#include "models/runway.h"
#include "models/types.h"
#include <string>

namespace atc {

struct ClearanceRequest {
    std::string actorId;
    std::string actorLabel;
    RunwayActivityType activity = RunwayActivityType::GROUND_VEHICLE;
    double requestedStartSec = 0.0;
    double durationSec = 45.0;
};

struct ClearanceDecision {
    bool granted = false;
    std::string runwayId;
    std::string actorId;
    std::string actorLabel;
    RunwayActivityType activity = RunwayActivityType::GROUND_VEHICLE;
    double grantedStartSec = 0.0;
    double grantedEndSec = 0.0;

    std::string conflictingActorLabel;
    std::string reason;
    double suggestedSafeStartSec = 0.0;
    double suggestedSafeEndSec = 0.0;
};

// Runway Surface Conflict Guard: prevents incompatible aircraft and ground vehicle movements
class RunwayConflictGuard {
public:
    // Minimum safety buffer (seconds) around every runway occupancy interval
    static constexpr double DEFAULT_SAFETY_BUFFER_SEC = 60.0;

    static bool intervalsOverlap(
        double startA, double endA,
        double startB, double endB,
        double safetyBufferSec = DEFAULT_SAFETY_BUFFER_SEC
    );

    static ClearanceDecision requestRunwayClearance(
        Runway& runway,
        const ClearanceRequest& request,
        double safetyBufferSec = DEFAULT_SAFETY_BUFFER_SEC
    );

    static double findEarliestSafeSlot(
        const Runway& runway,
        double desiredStartSec,
        double durationSec,
        double safetyBufferSec = DEFAULT_SAFETY_BUFFER_SEC
    );
};

} // namespace atc
