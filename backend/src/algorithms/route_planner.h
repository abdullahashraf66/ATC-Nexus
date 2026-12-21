#pragma once

#include "algorithms/graph.h"
#include <string>
#include <vector>

namespace atc {

struct RouteResult {
    bool found = false;
    std::string algorithm;
    std::vector<std::string> waypoints;
    std::vector<GeoPoint> points;
    double totalDistanceKm = 0.0;
    double totalCost = 0.0;
    double estimatedMinutes = 0.0;
    int nodesExpanded = 0;
    double executionTimeMs = 0.0;
    std::string note;
};

class RoutePlanner {
public:
    static RouteResult findShortestPathDijkstra(
        const AirspaceGraph& graph,
        const std::string& originId,
        const std::string& destinationId,
        double cruiseSpeedKts = 440.0
    );

    static RouteResult findShortestPathAStar(
        const AirspaceGraph& graph,
        const std::string& originId,
        const std::string& destinationId,
        double cruiseSpeedKts = 440.0
    );

    // Educational Alternative Route Strategy:
    // Reuses the unmodified Dijkstra or A* implementation on a graph copy where
    // edges of the current route are temporarily excluded/penalized to find a genuinely different feasible path.
    static RouteResult findAlternativePath(
        const AirspaceGraph& graph,
        const std::string& startId,
        const std::string& destinationId,
        const std::vector<std::string>& currentWaypoints,
        const std::string& algorithm = "A*",
        double cruiseSpeedKts = 440.0
    );
};

} // namespace atc
