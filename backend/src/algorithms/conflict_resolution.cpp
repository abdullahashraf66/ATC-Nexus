#include "algorithms/conflict_resolution.h"
#include <cmath>
#include <sstream>

using namespace std;

namespace atc {

namespace {

struct CandidateManeuver {
    string label;
    double deltaAltitudeFt;
    double deltaHeadingDeg;
};

bool hasAnyConflictWithFleet(
    const Aircraft& candidate,
    const vector<Aircraft>& fleet,
    const SeparationThresholds& thresholds
) {
    for (const auto& other : fleet) {
        if (other.id == candidate.id || !other.isAirborne()) continue;
        ConflictInfo check = CollisionDetector::checkPairConflict(candidate, other, thresholds);
        if (check.severity == ConflictSeverity::CRITICAL ||
            check.severity == ConflictSeverity::WARNING) {
            return true;
        }
    }
    return false;
}

} // namespace

ResolutionPlan ConflictResolver::resolveConflict(
    const ConflictInfo& conflict,
    vector<Aircraft>& fleet,
    const SeparationThresholds& thresholds
) {
    ResolutionPlan plan;

    // Locate the first aircraft involved in the conflict
    Aircraft* target = nullptr;
    for (auto& ac : fleet) {
        if (ac.id == conflict.aircraftAId) {
            target = &ac;
            break;
        }
    }
    if (!target) return plan;

    plan.targetAircraftId = target->id;
    plan.targetCallsign = target->callsign;
    plan.originalTrajectory = CollisionDetector::predictTrajectory(*target, 240.0, 4);

    // Ordered candidate maneuvers: vertical separation first, then heading vectors
    const vector<CandidateManeuver> candidates = {
        {"ALTITUDE_CLIMB_+2000FT",   +2000.0,   0.0},
        {"ALTITUDE_DESCENT_-2000FT", -2000.0,   0.0},
        {"HEADING_RIGHT_+20DEG",         0.0, +20.0},
        {"HEADING_LEFT_-20DEG",          0.0, -20.0},
        {"HEADING_RIGHT_+35DEG",         0.0, +35.0},
        {"ALTITUDE_CLIMB_+3000FT",   +3000.0,   0.0}
    };

    for (const auto& cand : candidates) {
        Aircraft simulated = *target;
        double newAlt = simulated.altitudeFt + cand.deltaAltitudeFt;
        if (newAlt < 6000.0 || newAlt > 41000.0) continue;

        simulated.altitudeFt = newAlt;
        simulated.targetAltitudeFt = newAlt;
        simulated.headingDeg = fmod(simulated.headingDeg + cand.deltaHeadingDeg + 360.0, 360.0);

        // Critical safety rule: verify zero primary AND zero secondary conflicts
        if (!hasAnyConflictWithFleet(simulated, fleet, thresholds)) {
            plan.resolved = true;
            plan.secondaryConflictFree = true;
            plan.maneuverType = cand.label;
            plan.newHeadingDeg = simulated.headingDeg;
            plan.newTargetAltitudeFt = simulated.targetAltitudeFt;
            plan.proposedTrajectory = CollisionDetector::predictTrajectory(simulated, 240.0, 4);

            ostringstream oss;
            oss << "Assigned " << target->callsign << " maneuver " << cand.label
                << " (HDG " << static_cast<int>(round(plan.newHeadingDeg))
                << ", FL" << static_cast<int>(round(plan.newTargetAltitudeFt / 100.0))
                << ") to resolve conflict with " << conflict.aircraftBCallsign
                << "; verified free of secondary conflicts.";
            plan.explanation = oss.str();

            // Apply resolution to the aircraft
            target->targetAltitudeFt = plan.newTargetAltitudeFt;
            target->altitudeFt = plan.newTargetAltitudeFt;
            target->headingDeg = plan.newHeadingDeg;
            target->updateFlightLevel();
            target->originalTrajectory = plan.originalTrajectory;
            target->proposedTrajectory = plan.proposedTrajectory;
            return plan;
        }
    }

    plan.explanation = "No conflict-free single maneuver found; aircraft placed in holding protocol.";
    return plan;
}

} // namespace atc
