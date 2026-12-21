#include "algorithms/load_balancer.h"
#include "algorithms/route_planner.h"
#include <sstream>
#include <unordered_set>

using namespace std;

namespace atc {

// Identifies overloaded sectors, applies congestion penalties to edges passing through them,
// and reroutes eligible en-route aircraft using A* to produce a before/after load comparison.
LoadBalanceReport AirspaceLoadBalancer::balanceAirspaceLoad(
    AirspaceGraph& graph,
    vector<Sector>& sectors,
    vector<Aircraft>& fleet
) {
    LoadBalanceReport report;
    unordered_set<string> overloadedSectors;

    for (const auto& sec : sectors) {
        report.loadBefore[sec.id] = sec.currentAircraftCount;
        report.loadAfter[sec.id] = sec.currentAircraftCount;
        if (sec.currentAircraftCount > sec.capacity) {
            overloadedSectors.insert(sec.id);
        }
    }

    if (overloadedSectors.empty()) {
        report.summary = "All airspace sectors are operating within capacity.";
        return report;
    }

    // Apply congestion penalty to graph edges entering overloaded sectors
    auto& adj = graph.getMutableAdjacencyList();
    for (auto& kv : adj) {
        for (auto& edge : kv.second) {
            if (!graph.hasNode(edge.toId)) continue;
            const string& targetSec = graph.getNode(edge.toId).sectorId;
            if (overloadedSectors.count(targetSec) > 0) {
                edge.congestionPenalty += 2.5;
            }
        }
    }

    // Reroute eligible en-route aircraft currently assigned to overloaded sectors
    for (auto& ac : fleet) {
        if (ac.status != AircraftStatus::EN_ROUTE) continue;
        if (overloadedSectors.count(ac.currentSectorId) == 0) continue;
        if (ac.routeWaypoints.size() < 2) continue;

        // Recompute route from origin/next waypoint to destination avoiding congested sector
        string startNode = ac.routeWaypoints[0];
        string endNode = ac.routeWaypoints.back();
        if (!graph.hasNode(startNode) || !graph.hasNode(endNode)) continue;

        RouteResult alt = RoutePlanner::findShortestPathAStar(graph, startNode, endNode, ac.speedKts);
        if (alt.found && alt.waypoints != ac.routeWaypoints) {
            string oldSec = ac.currentSectorId;
            ac.routeWaypoints = alt.waypoints;
            ac.routePoints = alt.points;
            ac.currentWaypointIndex = min<size_t>(1, alt.points.size() - 1);

            // Identify new target sector along the alternative route
            string newSec = oldSec;
            for (const auto& wpId : alt.waypoints) {
                const string& secId = graph.getNode(wpId).sectorId;
                if (overloadedSectors.count(secId) == 0 && !secId.empty()) {
                    newSec = secId;
                    break;
                }
            }

            if (newSec != oldSec && report.loadAfter[oldSec] > 0) {
                report.loadAfter[oldSec]--;
                report.loadAfter[newSec]++;
            }
            report.reroutedAircraftCount++;
            report.reroutedCallsigns.push_back(ac.callsign);
        }
    }

    ostringstream oss;
    oss << "Load balancer rerouted " << report.reroutedAircraftCount
        << " aircraft out of " << overloadedSectors.size() << " overloaded sector(s).";
    report.summary = oss.str();
    return report;
}

} // namespace atc
