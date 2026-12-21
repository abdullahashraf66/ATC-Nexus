#include "algorithms/runway_conflict_guard.h"
#include <algorithm>
#include <sstream>
#include <vector>

using namespace std;

namespace atc {

bool RunwayConflictGuard::intervalsOverlap(
    double startA, double endA,
    double startB, double endB,
    double safetyBufferSec
) {
    return (startA - safetyBufferSec < endB) && (startB < endA + safetyBufferSec);
}

// Scans sorted runway occupancy intervals to find the earliest non-overlapping window
double RunwayConflictGuard::findEarliestSafeSlot(
    const Runway& runway,
    double desiredStartSec,
    double durationSec,
    double safetyBufferSec
) {
    vector<RunwayOccupancy> sorted;
    for (const auto& occ : runway.occupancies) {
        if (occ.active) {
            sorted.push_back(occ);
        }
    }

    sort(sorted.begin(), sorted.end(),
        [](const RunwayOccupancy& a, const RunwayOccupancy& b) {
            return a.startTimeSec < b.startTimeSec;
        });

    double candidateStart = desiredStartSec;
    for (const auto& occ : sorted) {
        double candidateEnd = candidateStart + durationSec;
        if (intervalsOverlap(candidateStart, candidateEnd, occ.startTimeSec, occ.endTimeSec, safetyBufferSec)) {
            candidateStart = max(candidateStart, occ.endTimeSec + safetyBufferSec);
        }
    }
    return candidateStart;
}

// Evaluates a runway clearance request against all active/planned runway movements
ClearanceDecision RunwayConflictGuard::requestRunwayClearance(
    Runway& runway,
    const ClearanceRequest& request,
    double safetyBufferSec
) {
    ClearanceDecision decision;
    decision.runwayId = runway.id;
    decision.actorId = request.actorId;
    decision.actorLabel = request.actorLabel;
    decision.activity = request.activity;

    if (!runway.isOperational()) {
        decision.granted = false;
        decision.reason = "Runway " + runway.id + " is closed or under maintenance.";
        decision.suggestedSafeStartSec = max(request.requestedStartSec, runway.maintenanceEndSec);
        decision.suggestedSafeEndSec = decision.suggestedSafeStartSec + request.durationSec;
        return decision;
    }

    double reqStart = request.requestedStartSec;
    double reqEnd = request.requestedStartSec + request.durationSec;

    for (const auto& occ : runway.occupancies) {
        if (!occ.active) continue;
        if (intervalsOverlap(reqStart, reqEnd, occ.startTimeSec, occ.endTimeSec, safetyBufferSec)) {
            decision.granted = false;
            decision.conflictingActorLabel = occ.actorLabel;

            double safeStart = findEarliestSafeSlot(runway, reqStart, request.durationSec, safetyBufferSec);
            decision.suggestedSafeStartSec = safeStart;
            decision.suggestedSafeEndSec = safeStart + request.durationSec;

            ostringstream oss;
            oss << "DENIED: " << request.actorLabel << " (" << runwayActivityToString(request.activity)
                << ") conflicts with " << occ.actorLabel << " (" << runwayActivityToString(occ.activity)
                << ") on runway " << runway.id << ". Hold short; next safe slot at T+"
                << static_cast<int>(safeStart) << "s.";
            decision.reason = oss.str();
            return decision;
        }
    }

    // No conflict: record occupancy and grant simulated clearance
    RunwayOccupancy newOcc;
    newOcc.occupancyId = "OCC-" + runway.id + "-" + request.actorId;
    newOcc.actorId = request.actorId;
    newOcc.actorLabel = request.actorLabel;
    newOcc.activity = request.activity;
    newOcc.startTimeSec = reqStart;
    newOcc.endTimeSec = reqEnd;
    newOcc.active = true;
    runway.occupancies.push_back(newOcc);

    decision.granted = true;
    decision.grantedStartSec = reqStart;
    decision.grantedEndSec = reqEnd;
    decision.suggestedSafeStartSec = reqStart;
    decision.suggestedSafeEndSec = reqEnd;
    decision.reason = "CLEARED: " + request.actorLabel + " approved for runway " + runway.id + ".";
    return decision;
}

} // namespace atc
