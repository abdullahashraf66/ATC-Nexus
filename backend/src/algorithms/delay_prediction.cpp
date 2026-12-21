#include "algorithms/delay_prediction.h"
#include <algorithm>
#include <queue>
#include <sstream>
#include <unordered_map>

using namespace std;

namespace atc {

vector<FlightLeg> DelayPredictor::buildDefaultFlightNetwork() {
    return {
        {"FL-1", "PK301", "AP-BGL", "KHI", "ISB",  60.0, 180.0, 30.0, 0.0, 0.0, 0.0, 0.0, 0.0, "None", {"FL-2", "FL-3"}},
        {"FL-2", "PK302", "AP-BGL", "ISB", "LHE", 220.0, 275.0, 25.0, 0.0, 0.0, 0.0, 0.0, 0.0, "None", {"FL-4"}},
        {"FL-3", "PK305", "AP-BMV", "ISB", "PEW", 225.0, 265.0, 25.0, 0.0, 0.0, 0.0, 0.0, 0.0, "None", {"FL-5"}},
        {"FL-4", "PK308", "AP-BGL", "LHE", "MUX", 310.0, 365.0, 25.0, 0.0, 0.0, 0.0, 0.0, 0.0, "None", {"FL-6"}},
        {"FL-5", "PK310", "AP-BMV", "PEW", "KHI", 300.0, 420.0, 30.0, 0.0, 0.0, 0.0, 0.0, 0.0, "None", {"FL-6"}},
        {"FL-6", "PK315", "AP-BGL", "MUX", "DXB", 460.0, 610.0, 40.0, 0.0, 0.0, 0.0, 0.0, 0.0, "None", {}}
    };
}

// Kahn's Topological Sort to propagate delays across dependent flight legs, then compute recovery
DelayAnalysisReport DelayPredictor::propagateAndRecover(
    vector<FlightLeg> legs,
    const string& disruptedFlightId,
    double injectedDelayMin
) {
    DelayAnalysisReport report;
    report.disruptedFlightId = disruptedFlightId;
    report.injectedDelayMin = injectedDelayMin;

    unordered_map<string, size_t> indexById;
    unordered_map<string, int> inDegree;

    for (size_t i = 0; i < legs.size(); ++i) {
        indexById[legs[i].flightId] = i;
        inDegree[legs[i].flightId] = 0;
        legs[i].initialDelayMin = 0.0;
        legs[i].predictedDepartureDelayMin = 0.0;
        legs[i].predictedArrivalDelayMin = 0.0;
        legs[i].recoveredDepartureDelayMin = 0.0;
        legs[i].recoveredArrivalDelayMin = 0.0;
        legs[i].recoveryAction = "On Schedule";
    }

    // Count in-degrees for topological sorting
    for (const auto& leg : legs) {
        for (const auto& depId : leg.dependentFlightIds) {
            if (inDegree.count(depId)) {
                inDegree[depId]++;
            }
        }
    }

    // Inject disruption delay on the target flight
    if (indexById.count(disruptedFlightId)) {
        auto& target = legs[indexById[disruptedFlightId]];
        target.initialDelayMin = injectedDelayMin;
        target.predictedDepartureDelayMin = injectedDelayMin;
        target.predictedArrivalDelayMin = injectedDelayMin;
        target.recoveredDepartureDelayMin = injectedDelayMin;
        target.recoveredArrivalDelayMin = max(0.0, injectedDelayMin - 5.0);
        target.recoveryAction = "Cruise Speed Recovery (-5m)";
    }

    // Kahn's Algorithm (BFS over zero in-degree vertices)
    queue<string> q;
    for (const auto& kv : inDegree) {
        if (kv.second == 0) {
            q.push(kv.first);
        }
    }

    while (!q.empty()) {
        string currId = q.front();
        q.pop();
        report.topologicalOrder.push_back(currId);

        const FlightLeg& u = legs[indexById[currId]];

        for (const auto& nextId : u.dependentFlightIds) {
            if (!indexById.count(nextId)) continue;
            FlightLeg& v = legs[indexById[nextId]];

            // Available slack between u's scheduled arrival + turnaround and v's scheduled departure
            double slackMin = max(0.0, v.scheduledDepartureMin - (u.scheduledArrivalMin + u.turnaroundMinutes));

            // Unrecovered cascading delay
            double propagated = max(0.0, u.predictedArrivalDelayMin - slackMin);
            if (propagated > v.predictedDepartureDelayMin) {
                v.predictedDepartureDelayMin = propagated;
                v.predictedArrivalDelayMin = propagated;
            }

            // Recovery model: express turnaround (-10m) + speed recovery (-5m) or standby aircraft swap
            double expressTurnaroundSlack = slackMin + 10.0;
            double recoveredDep = max(0.0, u.recoveredArrivalDelayMin - expressTurnaroundSlack);
            if (u.aircraftTail != v.aircraftTail && recoveredDep > 15.0) {
                // Connecting crew/passenger hold capped via standby reassignment
                recoveredDep = max(0.0, recoveredDep - 15.0);
                v.recoveryAction = "Standby Crew/Tail Swap (-15m) + Express Turnaround";
            } else if (propagated > 0.0) {
                v.recoveryAction = "Express Turnaround (-10m) + Cruise Recovery (-5m)";
            }

            double recoveredArr = max(0.0, recoveredDep - (propagated > 0.0 ? 5.0 : 0.0));
            if (recoveredDep > v.recoveredDepartureDelayMin) {
                v.recoveredDepartureDelayMin = recoveredDep;
                v.recoveredArrivalDelayMin = recoveredArr;
            }

            inDegree[nextId]--;
            if (inDegree[nextId] == 0) {
                q.push(nextId);
            }
        }
    }

    for (const auto& leg : legs) {
        report.totalDelayBeforeRecoveryMin += leg.predictedArrivalDelayMin;
        report.totalDelayAfterRecoveryMin += leg.recoveredArrivalDelayMin;
        if (leg.predictedArrivalDelayMin > 0.0) {
            report.affectedFlightCount++;
        }
    }

    report.flights = legs;
    ostringstream oss;
    oss << "Delay of " << static_cast<int>(injectedDelayMin) << " min on " << disruptedFlightId
        << " affected " << report.affectedFlightCount << " flight(s). "
        << "Total network delay reduced from " << static_cast<int>(report.totalDelayBeforeRecoveryMin)
        << " min to " << static_cast<int>(report.totalDelayAfterRecoveryMin) << " min.";
    report.summary = oss.str();
    return report;
}

} // namespace atc
