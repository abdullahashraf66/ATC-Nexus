#pragma once

#include "models/flight.h"
#include <string>
#include <vector>

namespace atc {

struct DelayAnalysisReport {
    std::string disruptedFlightId;
    double injectedDelayMin = 0.0;
    std::vector<std::string> topologicalOrder;
    std::vector<FlightLeg> flights;

    double totalDelayBeforeRecoveryMin = 0.0;
    double totalDelayAfterRecoveryMin = 0.0;
    int affectedFlightCount = 0;
    std::string summary;
};

class DelayPredictor {
public:
    // Builds a sample interconnected multi-airport flight rotation DAG
    static std::vector<FlightLeg> buildDefaultFlightNetwork();

    // Propagates delays using Kahn's Topological Sort on the directed flight dependency graph
    static DelayAnalysisReport propagateAndRecover(
        std::vector<FlightLeg> legs,
        const std::string& disruptedFlightId,
        double injectedDelayMin
    );
};

} // namespace atc
