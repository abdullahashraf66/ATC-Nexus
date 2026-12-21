#include "managers/ground_movement.h"
#include "algorithms/route_planner.h"

using namespace std;

namespace atc {

// Builds a clear educational airport taxiway graph with stands, taxiways, fire station, and runway crossing
void GroundMovementManager::initializeDefaultTaxiwayNetwork() {
    taxiwayGraph_.clear();

    taxiwayGraph_.addNode({"STAND-A1",    "Gate Stand A1",       {33.5620, 72.8510}, "GND"});
    taxiwayGraph_.addNode({"STAND-A2",    "Gate Stand A2",       {33.5625, 72.8530}, "GND"});
    taxiwayGraph_.addNode({"FIRE-STN",    "ARFF Fire Station",   {33.5590, 72.8490}, "GND"});
    taxiwayGraph_.addNode({"TWY-ALPHA",   "Taxiway Alpha",       {33.5610, 72.8520}, "GND"});
    taxiwayGraph_.addNode({"TWY-BRAVO",   "Taxiway Bravo",       {33.5605, 72.8560}, "GND"});
    taxiwayGraph_.addNode({"HOLD-28L",    "Hold Short RWY 28L",  {33.5600, 72.8540}, "GND"});
    taxiwayGraph_.addNode({"RWY-XING-28L","Runway 28L Crossing", {33.5595, 72.8545}, "GND"});
    taxiwayGraph_.addNode({"SOUTH-APRON", "South Rescue Apron",  {33.5580, 72.8555}, "GND"});
    taxiwayGraph_.addNode({"FUEL-DEPOT",  "Fuel Farm",           {33.5615, 72.8485}, "GND"});

    taxiwayGraph_.addUndirectedEdge("STAND-A1", "TWY-ALPHA");
    taxiwayGraph_.addUndirectedEdge("STAND-A2", "TWY-ALPHA");
    taxiwayGraph_.addUndirectedEdge("FUEL-DEPOT", "TWY-ALPHA");
    taxiwayGraph_.addUndirectedEdge("FIRE-STN", "HOLD-28L");
    taxiwayGraph_.addUndirectedEdge("TWY-ALPHA", "TWY-BRAVO");
    taxiwayGraph_.addUndirectedEdge("TWY-ALPHA", "HOLD-28L");
    taxiwayGraph_.addUndirectedEdge("TWY-BRAVO", "HOLD-28L");
    taxiwayGraph_.addUndirectedEdge("HOLD-28L", "RWY-XING-28L");
    taxiwayGraph_.addUndirectedEdge("RWY-XING-28L", "SOUTH-APRON");
}

// Plans a taxiway route via Dijkstra and enforces RunwayConflictGuard if the route crosses a runway
GroundRoutePlan GroundMovementManager::planGroundRoute(
    GroundVehicle& vehicle,
    const string& targetNode,
    Airport& airport,
    double currentSimTimeSec
) {
    GroundRoutePlan plan;
    plan.vehicleId = vehicle.id;

    RouteResult route = RoutePlanner::findShortestPathDijkstra(
        taxiwayGraph_, vehicle.currentNode, targetNode, 25.0
    );
    plan.found = route.found;
    plan.taxiwayNodes = route.waypoints;
    vehicle.targetNode = targetNode;
    vehicle.assignedTaxiRoute = route.waypoints;

    if (!route.found) {
        vehicle.status = "BLOCKED";
        vehicle.lastClearanceMessage = "No valid taxiway path found.";
        return plan;
    }

    // Check whether the ground path crosses runway 28L
    for (const auto& nodeId : route.waypoints) {
        if (nodeId == "RWY-XING-28L") {
            plan.requiresRunwayCrossing = true;
            if (!airport.runways.empty()) {
                Runway& rwy = airport.runways[0];
                plan.crossingRunwayId = rwy.id;
                vehicle.crossingRunwayId = rwy.id;

                ClearanceRequest req;
                req.actorId = vehicle.id;
                req.actorLabel = vehicle.callsign;
                req.activity = (vehicle.type == VehicleType::FIRE_BRIGADE)
                    ? RunwayActivityType::FIRE_BRIGADE
                    : RunwayActivityType::GROUND_VEHICLE;
                req.requestedStartSec = currentSimTimeSec;
                req.durationSec = 45.0;

                plan.crossingDecision = RunwayConflictGuard::requestRunwayClearance(rwy, req);
                vehicle.lastClearanceMessage = plan.crossingDecision.reason;
                vehicle.status = plan.crossingDecision.granted ? "CROSSING" : "HOLDING_SHORT";
            }
            return plan;
        }
    }

    vehicle.status = "MOVING";
    vehicle.lastClearanceMessage = "Taxiway route cleared (no runway crossing required).";
    return plan;
}

} // namespace atc
