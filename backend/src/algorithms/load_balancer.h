#pragma once

#include "models/aircraft.h"
#include "algorithms/graph.h"
#include "models/sector.h"
#include <unordered_map>
#include <vector>

namespace atc {

struct LoadBalanceReport {
    std::unordered_map<std::string, int> loadBefore;
    std::unordered_map<std::string, int> loadAfter;
    int reroutedAircraftCount = 0;
    std::vector<std::string> reroutedCallsigns;
    std::string summary;
};

class AirspaceLoadBalancer {
public:
    static LoadBalanceReport balanceAirspaceLoad(
        AirspaceGraph& graph,
        std::vector<Sector>& sectors,
        std::vector<Aircraft>& fleet
    );
};

} // namespace atc
