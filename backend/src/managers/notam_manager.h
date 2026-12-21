#pragma once

#include "models/aircraft.h"
#include "models/airport.h"
#include "algorithms/graph.h"
#include "models/notam.h"
#include "models/sector.h"
#include <string>
#include <vector>

namespace atc {

struct NotamLifecycleChanges {
    std::vector<std::string> activatedIds;
    std::vector<std::string> expiredOrDeactivatedIds;
};

struct NotamImpactReport {
    int activeNotamCount = 0;
    std::vector<std::string> affectedAircraftIds;
    std::vector<std::string> affectedCallsigns;
    std::vector<std::string> restrictedRunwayIds;
    std::vector<std::string> restrictedWaypoints;
    std::vector<std::string> actionsTaken;
};

class NotamManager {
public:
    // Updates DRAFT/PUBLISHED/SCHEDULED/ACTIVE/EXPIRED/CANCELLED/REPLACED states from simTimeSec
    static NotamLifecycleChanges updateNotamLifecycles(
        std::vector<Notam>& notams,
        double currentSimTimeSec
    );

    static NotamImpactReport checkRestrictions(
        const std::vector<Notam>& notams,
        double currentSimTimeSec,
        AirspaceGraph& graph,
        std::vector<Airport>& airports,
        std::vector<Sector>& sectors,
        std::vector<Aircraft>& fleet
    );
};

} // namespace atc
