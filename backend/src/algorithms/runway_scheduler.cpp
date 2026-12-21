#include "algorithms/runway_scheduler.h"
#include <limits>
#include <queue>

using namespace std;

namespace atc {

namespace {

struct PrioritySlotComparator {
    bool operator()(const RunwaySlotRequest& a, const RunwaySlotRequest& b) const {
        if (a.isEmergency != b.isEmergency) return !a.isEmergency; // Emergencies always first
        if (a.priorityScore != b.priorityScore) return a.priorityScore < b.priorityScore;
        return a.requestedTimeSec > b.requestedTimeSec; // Earlier request first
    }
};

} // namespace

// Picks the operational compatible runway yielding the earliest non-overlapping slot
ScheduledRunwaySlot RunwayScheduler::assignRunway(
    Airport& airport,
    const RunwaySlotRequest& request
) {
    ScheduledRunwaySlot result;
    result.aircraftId = request.aircraftId;
    result.callsign = request.callsign;
    result.airportCode = airport.code;
    result.requestedTimeSec = request.requestedTimeSec;
    result.isEmergency = request.isEmergency;

    if (!airport.isOperational()) {
        result.assigned = false;
        result.note = "Airport " + airport.code + " is unavailable (" + airport.unavailabilityReason() + ").";
        return result;
    }

    int bestRunwayIdx = -1;
    double bestStart = numeric_limits<double>::max();

    for (size_t i = 0; i < airport.runways.size(); ++i) {
        const Runway& rwy = airport.runways[i];
        if (!rwy.isOperational()) continue;
        if (rwy.lengthMeters < request.requiredRunwayLengthM) continue;

        double earliest = RunwayConflictGuard::findEarliestSafeSlot(
            rwy, request.requestedTimeSec, request.occupancyDurationSec, MIN_SEPARATION_SEC
        );
        if (earliest < bestStart) {
            bestStart = earliest;
            bestRunwayIdx = static_cast<int>(i);
        }
    }

    if (bestRunwayIdx < 0) {
        result.assigned = false;
        result.note = "No operational compatible runway at " + airport.code + ".";
        return result;
    }

    Runway& chosen = airport.runways[bestRunwayIdx];
    ClearanceRequest clr;
    clr.actorId = request.aircraftId;
    clr.actorLabel = request.callsign;
    clr.activity = request.isArrival ? RunwayActivityType::AIRCRAFT_LANDING
                                     : RunwayActivityType::AIRCRAFT_TAKEOFF;
    clr.requestedStartSec = bestStart;
    clr.durationSec = request.occupancyDurationSec;

    ClearanceDecision dec = RunwayConflictGuard::requestRunwayClearance(chosen, clr, MIN_SEPARATION_SEC);
    result.assigned = dec.granted;
    result.runwayId = chosen.id;
    result.assignedStartSec = dec.grantedStartSec;
    result.assignedEndSec = dec.grantedEndSec;
    result.delaySec = max(0.0, result.assignedStartSec - request.requestedTimeSec);
    result.note = dec.reason;
    return result;
}

// Uses priority_queue to schedule arrivals/departures and compares against naive single-runway FIFO
ScheduleComparison RunwayScheduler::scheduleBatch(
    Airport& airport,
    const vector<RunwaySlotRequest>& requests
) {
    ScheduleComparison comp;

    // Baseline: naive single-runway FIFO delay estimate for before-and-after comparison
    double fifoClock = 0.0;
    double fifoEmergencyWait = 0.0;
    for (const auto& req : requests) {
        double start = max(req.requestedTimeSec, fifoClock);
        double wait = start - req.requestedTimeSec;
        comp.fifoTotalDelaySec += wait;
        if (req.isEmergency) fifoEmergencyWait += wait;
        fifoClock = start + req.occupancyDurationSec + MIN_SEPARATION_SEC;
    }

    // Priority queue scheduling across all operational runways
    priority_queue<RunwaySlotRequest, vector<RunwaySlotRequest>, PrioritySlotComparator> pq;
    for (const auto& req : requests) {
        pq.push(req);
    }

    double optEmergencyWait = 0.0;
    while (!pq.empty()) {
        RunwaySlotRequest next = pq.top();
        pq.pop();

        ScheduledRunwaySlot slot = assignRunway(airport, next);
        comp.assignedSlots.push_back(slot);
        if (slot.assigned) {
            comp.optimizedTotalDelaySec += slot.delaySec;
            if (next.isEmergency) optEmergencyWait += slot.delaySec;
        }
    }

    comp.emergencyWaitReducedSec = static_cast<int>(max(0.0, fifoEmergencyWait - optEmergencyWait));
    return comp;
}

} // namespace atc
