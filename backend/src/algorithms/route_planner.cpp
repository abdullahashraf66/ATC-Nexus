#include "algorithms/route_planner.h"
#include <algorithm>
#include <chrono>
#include <limits>
#include <queue>
#include <unordered_map>

using namespace std;

namespace atc {

namespace {

struct QueueItem {
    double priority;
    string nodeId;

    bool operator>(const QueueItem& other) const {
        return priority > other.priority;
    }
};

RouteResult reconstructRoute(
    const AirspaceGraph& graph,
    const string& originId,
    const string& destinationId,
    const unordered_map<string, string>& previous,
    const unordered_map<string, double>& distCost,
    const string& algorithmName,
    int nodesExpanded,
    double elapsedMs,
    double cruiseSpeedKts
) {
    RouteResult res;
    res.algorithm = algorithmName;
    res.nodesExpanded = nodesExpanded;
    res.executionTimeMs = elapsedMs;

    auto it = distCost.find(destinationId);
    if (it == distCost.end() || it->second >= 1e15) {
        res.found = false;
        res.note = "No feasible unrestricted route found.";
        return res;
    }

    vector<string> path;
    string curr = destinationId;
    while (true) {
        path.push_back(curr);
        if (curr == originId) break;
        auto prevIt = previous.find(curr);
        if (prevIt == previous.end()) {
            res.found = false;
            res.note = "Path reconstruction interrupted.";
            return res;
        }
        curr = prevIt->second;
    }
    reverse(path.begin(), path.end());

    res.found = true;
    res.waypoints = path;
    res.totalCost = it->second;

    double totalKm = 0.0;
    for (size_t i = 0; i < path.size(); ++i) {
        GeoPoint pt = graph.getNode(path[i]).position;
        res.points.push_back(pt);
        if (i > 0) {
            totalKm += distanceKm(res.points[i - 1], pt);
        }
    }
    res.totalDistanceKm = totalKm;
    double speedKmh = max(200.0, cruiseSpeedKts * 1.852);
    res.estimatedMinutes = (totalKm / speedKmh) * 60.0;
    res.note = "Optimal feasible route computed.";
    return res;
}

} // namespace

// Dijkstra's Shortest Path Algorithm using a min-heap priority queue
RouteResult RoutePlanner::findShortestPathDijkstra(
    const AirspaceGraph& graph,
    const string& originId,
    const string& destinationId,
    double cruiseSpeedKts
) {
    auto startClock = std::chrono::steady_clock::now();

    if (!graph.hasNode(originId) || !graph.hasNode(destinationId)) {
        RouteResult empty;
        empty.algorithm = "Dijkstra";
        empty.note = "Invalid origin or destination waypoint.";
        return empty;
    }

    const double INF = 1e18;
    unordered_map<string, double> bestCost;
    unordered_map<string, string> previous;
    for (const auto& kv : graph.getNodes()) {
        bestCost[kv.first] = INF;
    }

    priority_queue<QueueItem, vector<QueueItem>, greater<QueueItem>> minHeap;
    bestCost[originId] = 0.0;
    minHeap.push({0.0, originId});

    int nodesExpanded = 0;
    const auto& adj = graph.getAdjacencyList();

    while (!minHeap.empty()) {
        QueueItem top = minHeap.top();
        minHeap.pop();

        if (top.priority > bestCost[top.nodeId]) continue;
        nodesExpanded++;

        if (top.nodeId == destinationId) break;

        auto edgeIt = adj.find(top.nodeId);
        if (edgeIt == adj.end()) continue;

        for (const auto& edge : edgeIt->second) {
            // Never route through NOTAM-restricted or prohibited weather edges
            if (edge.restricted || edge.weatherPenalty >= 100.0) continue;

            double nextCost = top.priority + edge.effectiveCost();
            if (nextCost < bestCost[edge.toId]) {
                bestCost[edge.toId] = nextCost;
                previous[edge.toId] = top.nodeId;
                minHeap.push({nextCost, edge.toId});
            }
        }
    }

    auto endClock = std::chrono::steady_clock::now();
    double elapsedMs = std::chrono::duration<double, std::milli>(endClock - startClock).count();

    return reconstructRoute(
        graph, originId, destinationId, previous, bestCost,
        "Dijkstra", nodesExpanded, elapsedMs, cruiseSpeedKts
    );
}

// A* Search Algorithm using great-circle distance as an admissible heuristic
RouteResult RoutePlanner::findShortestPathAStar(
    const AirspaceGraph& graph,
    const string& originId,
    const string& destinationId,
    double cruiseSpeedKts
) {
    auto startClock = std::chrono::steady_clock::now();

    if (!graph.hasNode(originId) || !graph.hasNode(destinationId)) {
        RouteResult empty;
        empty.algorithm = "A*";
        empty.note = "Invalid origin or destination waypoint.";
        return empty;
    }

    const double INF = 1e18;
    const GeoPoint goalPos = graph.getNode(destinationId).position;

    unordered_map<string, double> gScore;
    unordered_map<string, string> previous;
    for (const auto& kv : graph.getNodes()) {
        gScore[kv.first] = INF;
    }

    priority_queue<QueueItem, vector<QueueItem>, greater<QueueItem>> openSet;
    gScore[originId] = 0.0;
    double hStart = distanceKm(graph.getNode(originId).position, goalPos);
    openSet.push({hStart, originId});

    int nodesExpanded = 0;
    const auto& adj = graph.getAdjacencyList();

    while (!openSet.empty()) {
        QueueItem current = openSet.top();
        openSet.pop();

        double expectedF = gScore[current.nodeId] + distanceKm(graph.getNode(current.nodeId).position, goalPos);
        if (current.priority > expectedF + 1e-6) continue;

        nodesExpanded++;
        if (current.nodeId == destinationId) break;

        auto edgeIt = adj.find(current.nodeId);
        if (edgeIt == adj.end()) continue;

        for (const auto& edge : edgeIt->second) {
            if (edge.restricted || edge.weatherPenalty >= 100.0) continue;

            double tentativeG = gScore[current.nodeId] + edge.effectiveCost();
            if (tentativeG < gScore[edge.toId]) {
                gScore[edge.toId] = tentativeG;
                previous[edge.toId] = current.nodeId;
                double h = distanceKm(graph.getNode(edge.toId).position, goalPos);
                openSet.push({tentativeG + h, edge.toId});
            }
        }
    }

    auto endClock = std::chrono::steady_clock::now();
    double elapsedMs = std::chrono::duration<double, std::milli>(endClock - startClock).count();

    return reconstructRoute(
        graph, originId, destinationId, previous, gScore,
        "A*", nodesExpanded, elapsedMs, cruiseSpeedKts
    );
}

// Finds a genuinely different feasible alternative route using the existing Dijkstra or A* algorithm.
// Evaluates excluding each edge along the current path (simple Yen-style single-edge deviation)
// and picks the lowest-cost feasible alternative that differs from currentWaypoints.
RouteResult RoutePlanner::findAlternativePath(
    const AirspaceGraph& graph,
    const string& startId,
    const string& destinationId,
    const vector<string>& currentWaypoints,
    const string& algorithm,
    double cruiseSpeedKts
) {
    bool useDijkstra = (algorithm == "Dijkstra");
    auto runAlgo = [&](const AirspaceGraph& g) {
        return useDijkstra
            ? findShortestPathDijkstra(g, startId, destinationId, cruiseSpeedKts)
            : findShortestPathAStar(g, startId, destinationId, cruiseSpeedKts);
    };

    // First compute baseline optimal route from startId -> destinationId
    RouteResult baseline = runAlgo(graph);
    if (!baseline.found) {
        return baseline;
    }

    // Build reference path to deviate from
    const vector<string>& refPath =
        (currentWaypoints.size() >= 2 && currentWaypoints.front() == startId && currentWaypoints.back() == destinationId)
        ? currentWaypoints
        : baseline.waypoints;

    RouteResult bestAlt;
    bestAlt.found = false;
    bestAlt.totalCost = 1e18;
    bestAlt.algorithm = useDijkstra ? "Dijkstra" : "A*";

    // Try removing each edge (refPath[i] -> refPath[i+1]) one at a time on a local graph copy
    for (size_t i = 0; i + 1 < refPath.size(); ++i) {
        AirspaceGraph modified = graph;
        auto& adj = modified.getMutableAdjacencyList();
        const string& u = refPath[i];
        const string& v = refPath[i + 1];

        for (auto& edge : adj[u]) {
            if (edge.toId == v) edge.restricted = true;
        }
        for (auto& edge : adj[v]) {
            if (edge.toId == u) edge.restricted = true;
        }

        RouteResult cand = runAlgo(modified);
        if (cand.found && cand.waypoints != refPath && cand.waypoints != currentWaypoints) {
            if (!bestAlt.found || cand.totalCost < bestAlt.totalCost) {
                bestAlt = cand;
            }
        }
    }

    if (bestAlt.found) {
        bestAlt.note = "Alternative feasible corridor computed via " + bestAlt.algorithm + ".";
        return bestAlt;
    }

    // No alternative path exists in the graph: return baseline with honest explanation
    baseline.note = "No alternative unrestricted corridor exists between " + startId + " and " + destinationId + ".";
    return baseline;
}

} // namespace atc
