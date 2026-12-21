#pragma once

#include "models/types.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace atc {

struct WaypointNode {
    std::string id;
    std::string name;
    GeoPoint position;
    std::string sectorId;
    bool restricted = false;
    std::string restrictionReason;
};

struct GraphEdge {
    std::string fromId;
    std::string toId;
    double distanceKm = 0.0;
    double weatherPenalty = 0.0;    // 0.0 = clear, >0 = penalty, >= 100 = prohibited
    double congestionPenalty = 0.0; // 0.0 = normal, >0 = congested
    bool restricted = false;

    double effectiveCost() const {
        return distanceKm * (1.0 + weatherPenalty + congestionPenalty);
    }
};

struct TraversalResult {
    std::vector<std::string> visitedOrder;
    int nodesVisited = 0;
    int edgesExplored = 0;
    double executionTimeMs = 0.0;
};

class AirspaceGraph {
public:
    void clear();
    void addNode(const WaypointNode& node);
    void addUndirectedEdge(const std::string& a, const std::string& b);
    void addDirectedEdge(const std::string& from, const std::string& to, double distKm);

    bool hasNode(const std::string& id) const;
    const WaypointNode& getNode(const std::string& id) const;
    WaypointNode* getMutableNode(const std::string& id);

    const std::unordered_map<std::string, WaypointNode>& getNodes() const { return nodes_; }
    const std::unordered_map<std::string, std::vector<GraphEdge>>& getAdjacencyList() const { return adj_; }
    std::unordered_map<std::string, std::vector<GraphEdge>>& getMutableAdjacencyList() { return adj_; }

    void setNodeRestricted(const std::string& nodeId, bool restricted, const std::string& reason = "");
    void resetDynamicPenalties();

    // Standard graph traversals
    TraversalResult runBFS(const std::string& startId) const;
    TraversalResult runDFS(const std::string& startId) const;

private:
    std::unordered_map<std::string, WaypointNode> nodes_;
    std::unordered_map<std::string, std::vector<GraphEdge>> adj_;
};

} // namespace atc
