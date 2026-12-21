#pragma once

#include "models/airport.h"
#include "algorithms/runway_conflict_guard.h"
#include <string>
#include <vector>

namespace atc {

struct RunwaySlotRequest {
    std::string aircraftId;
    std::string callsign;
    bool isArrival = true;
    bool isEmergency = false;
    int priorityScore = 10; // Higher = higher priority
    double requestedTimeSec = 0.0;
    double occupancyDurationSec = 75.0;
    int requiredRunwayLengthM = 2400;
};

struct ScheduledRunwaySlot {
    bool assigned = false;
    std::string aircraftId;
    std::string callsign;
    std::string airportCode;
    std::string runwayId;
    double requestedTimeSec = 0.0;
    double assignedStartSec = 0.0;
    double assignedEndSec = 0.0;
    double delaySec = 0.0;
    bool isEmergency = false;
    std::string note;
};

struct ScheduleComparison {
    double fifoTotalDelaySec = 0.0;
    double optimizedTotalDelaySec = 0.0;
    int emergencyWaitReducedSec = 0;
    std::vector<ScheduledRunwaySlot> assignedSlots;
};

class RunwayScheduler {
public:
    static constexpr double MIN_SEPARATION_SEC = 90.0;

    static ScheduledRunwaySlot assignRunway(
        Airport& airport,
        const RunwaySlotRequest& request
    );

    // Schedules a batch of requests using a priority queue (emergencies first)
    static ScheduleComparison scheduleBatch(
        Airport& airport,
        const std::vector<RunwaySlotRequest>& requests
    );
};

} // namespace atc
