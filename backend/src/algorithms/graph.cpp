#include "algorithms/graph.h"
#include <chrono>
#include <queue>
#include <stack>
#include <unordered_set>

using namespace std;

namespace atc {

void AirspaceGraph::clear() {
    nodes_.clear();
    adj_.clear();
}

void AirspaceGraph::addNode(const WaypointNode& node) {
    nodes_[node.id] = node;
    if (adj_.find(node.id) == adj_.end()) {
        adj_[node.id] = {};
    }
}

void AirspaceGraph::addUndirectedEdge(const string& a, const string& b) {
    if (!hasNode(a) || !hasNode(b)) return;
    double dist = distanceKm(nodes_[a].position, nodes_[b].position);
    addDirectedEdge(a, b, dist);
    addDirectedEdge(b, a, dist);
}

void AirspaceGraph::addDirectedEdge(const string& from, const string& to, double distKm) {
    GraphEdge edge;
    edge.fromId = from;
    edge.toId = to;
    edge.distanceKm = distKm;
    adj_[from].push_back(edge);
}

bool AirspaceGraph::hasNode(const string& id) const {
    return nodes_.find(id) != nodes_.end();
}

const WaypointNode& AirspaceGraph::getNode(const string& id) const {
    return nodes_.at(id);
}

WaypointNode* AirspaceGraph::getMutableNode(const string& id) {
    auto it = nodes_.find(id);
    if (it == nodes_.end()) return nullptr;
    return &it->second;
}

void AirspaceGraph::setNodeRestricted(const string& nodeId, bool restricted, const string& reason) {
    auto it = nodes_.find(nodeId);
    if (it != nodes_.end()) {
        it->second.restricted = restricted;
        it->second.restrictionReason = restricted ? reason : "";
    }
    // Also mark incident edges so route planners skip them cleanly
    for (auto& kv : adj_) {
        for (auto& edge : kv.second) {
            if (edge.fromId == nodeId || edge.toId == nodeId) {
                edge.restricted = restricted;
            }
        }
    }
}

void AirspaceGraph::resetDynamicPenalties() {
    for (auto& kv : adj_) {
        for (auto& edge : kv.second) {
            edge.weatherPenalty = 0.0;
            edge.congestionPenalty = 0.0;
            edge.restricted = false;
            auto itFrom = nodes_.find(edge.fromId);
            auto itTo = nodes_.find(edge.toId);
            if ((itFrom != nodes_.end() && itFrom->second.restricted) ||
                (itTo != nodes_.end() && itTo->second.restricted)) {
                edge.restricted = true;
            }
        }
    }
}

// Breadth-First Search (BFS) from startId over unrestricted nodes
TraversalResult AirspaceGraph::runBFS(const string& startId) const {
    auto startClock = std::chrono::steady_clock::now();
    TraversalResult result;

    if (!hasNode(startId)) return result;

    queue<string> q;
    unordered_set<string> visited;

    q.push(startId);
    visited.insert(startId);

    while (!q.empty()) {
        string current = q.front();
        q.pop();

        result.visitedOrder.push_back(current);
        result.nodesVisited++;

        auto it = adj_.find(current);
        if (it == adj_.end()) continue;

        for (const auto& edge : it->second) {
            result.edgesExplored++;
            if (edge.restricted) continue;
            if (visited.find(edge.toId) == visited.end()) {
                visited.insert(edge.toId);
                q.push(edge.toId);
            }
        }
    }

    auto endClock = std::chrono::steady_clock::now();
    result.executionTimeMs = std::chrono::duration<double, std::milli>(endClock - startClock).count();
    return result;
}

// Depth-First Search (DFS) from startId using an explicit stack
TraversalResult AirspaceGraph::runDFS(const string& startId) const {
    auto startClock = std::chrono::steady_clock::now();
    TraversalResult result;

    if (!hasNode(startId)) return result;

    std::stack<string> st;
    unordered_set<string> visited;

    st.push(startId);

    while (!st.empty()) {
        string current = st.top();
        st.pop();

        if (visited.find(current) != visited.end()) continue;
        visited.insert(current);
        result.visitedOrder.push_back(current);
        result.nodesVisited++;

        auto it = adj_.find(current);
        if (it == adj_.end()) continue;

        for (const auto& edge : it->second) {
            result.edgesExplored++;
            if (edge.restricted) continue;
            if (visited.find(edge.toId) == visited.end()) {
                st.push(edge.toId);
            }
        }
    }

    auto endClock = std::chrono::steady_clock::now();
    result.executionTimeMs = std::chrono::duration<double, std::milli>(endClock - startClock).count();
    return result;
}

} // namespace atc
