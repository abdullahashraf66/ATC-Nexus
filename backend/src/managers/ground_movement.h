#pragma once

#include "models/airport.h"
#include "algorithms/graph.h"
#include "models/ground_vehicle.h"
#include "algorithms/runway_conflict_guard.h"
#include <string>
#include <vector>

namespace atc {

struct GroundRoutePlan {
    bool found = false;
    std::string vehicleId;
    std::vector<std::string> taxiwayNodes;
    bool requiresRunwayCrossing = false;
    std::string crossingRunwayId;
    ClearanceDecision crossingDecision;
};

class GroundMovementManager {
public:
    void initializeDefaultTaxiwayNetwork();
    const AirspaceGraph& getTaxiwayGraph() const { return taxiwayGraph_; }

    GroundRoutePlan planGroundRoute(
        GroundVehicle& vehicle,
        const std::string& targetNode,
        Airport& airport,
        double currentSimTimeSec
    );

private:
    AirspaceGraph taxiwayGraph_;
};

} // namespace atc
