#include "managers/notam_manager.h"
#include "algorithms/route_planner.h"
#include <algorithm>
#include <unordered_set>

using namespace std;

namespace atc {

NotamLifecycleChanges NotamManager::updateNotamLifecycles(
    vector<Notam>& notams,
    double currentSimTimeSec
) {
    NotamLifecycleChanges changes;
    for (auto& n : notams) {
        bool wasActive = n.active;
        bool changed = n.updateLifecycle(currentSimTimeSec);
        if (changed) {
            if (!wasActive && n.active) {
                changes.activatedIds.push_back(n.id);
            } else if (wasActive && !n.active) {
                changes.expiredOrDeactivatedIds.push_back(n.id);
            }
        }
    }
    return changes;
}

// Applies all currently effective NOTAMs according to their enforcement category:
// - PROHIBITED: hard block on runways, sectors, waypoints, and route segments
// - AVOID: high avoidance penalty on corridors & triggers rerouting around the affected node/sector
// - CAUTION: configurable cost penalty (+0.60) and advisory notice without closing airspace
NotamImpactReport NotamManager::checkRestrictions(
    const vector<Notam>& notams,
    double currentSimTimeSec,
    AirspaceGraph& graph,
    vector<Airport>& airports,
    vector<Sector>& sectors,
    vector<Aircraft>& fleet
) {
    NotamImpactReport report;

    // 1. Clear previous NOTAM flags before re-evaluating active NOTAMs
    for (auto& ap : airports) {
        for (auto& rwy : ap.runways) {
            rwy.closedByNotam = false;
        }
    }
    for (auto& sec : sectors) {
        sec.restricted = false;
        sec.restrictionReason.clear();
    }
    for (const auto& kv : graph.getNodes()) {
        graph.setNodeRestricted(kv.first, false, "");
    }
    graph.resetDynamicPenalties();

    unordered_set<string> prohibitedOrAvoidNodes;
    unordered_set<string> cautionNodes;

    // 2. Enforce only NOTAMs that are effective at currentSimTimeSec
    for (const auto& n : notams) {
        if (!n.isEffectiveAt(currentSimTimeSec)) continue;

        report.activeNotamCount++;

        // Runway closure / maintenance NOTAMs (only close the targeted runway, NOT the whole airport unless 0 runways remain)
        if (n.category == NotamCategory::RUNWAY_CLOSURE ||
            n.category == NotamCategory::RUNWAY_MAINTENANCE) {
            for (auto& ap : airports) {
                for (auto& rwy : ap.runways) {
                    if (rwy.id == n.targetId && !rwy.isProtectedEmergencyRunway) {
                        rwy.closedByNotam = true;
                        report.restrictedRunwayIds.push_back(rwy.id);
                    }
                }
            }
            continue;
        }

        // Airport-level PROHIBITED NOTAM closes all runways at that airport
        if (n.enforcement == NotamEnforcement::PROHIBITED) {
            for (auto& ap : airports) {
                if (ap.code == n.targetId && !ap.isProtectedEmergencyHub) {
                    for (auto& rwy : ap.runways) {
                        if (!rwy.isProtectedEmergencyRunway) {
                            rwy.closedByNotam = true;
                            report.restrictedRunwayIds.push_back(rwy.id);
                        }
                    }
                }
            }
        }

        auto applyToWaypoint = [&](const string& wpId) {
            if (!graph.hasNode(wpId)) return;
            if (n.enforcement == NotamEnforcement::PROHIBITED) {
                graph.setNodeRestricted(wpId, true, "PROHIBITED: " + n.description);
                prohibitedOrAvoidNodes.insert(wpId);
                report.restrictedWaypoints.push_back(wpId);
            } else if (n.enforcement == NotamEnforcement::AVOID) {
                auto& adj = graph.getMutableAdjacencyList();
                for (auto& kv : adj) {
                    for (auto& edge : kv.second) {
                        if (edge.fromId == wpId || edge.toId == wpId) {
                            edge.weatherPenalty = max(edge.weatherPenalty, NOTAM_AVOID_COST_PENALTY);
                        }
                    }
                }
                prohibitedOrAvoidNodes.insert(wpId);
                report.restrictedWaypoints.push_back(wpId);
            } else {
                auto& adj = graph.getMutableAdjacencyList();
                for (auto& kv : adj) {
                    for (auto& edge : kv.second) {
                        if (edge.fromId == wpId || edge.toId == wpId) {
                            edge.weatherPenalty = max(edge.weatherPenalty, NOTAM_CAUTION_COST_PENALTY);
                        }
                    }
                }
                cautionNodes.insert(wpId);
            }
        };

        if (graph.hasNode(n.targetId)) {
            applyToWaypoint(n.targetId);
        }

        for (auto& sec : sectors) {
            if (sec.id == n.targetId) {
                if (n.enforcement == NotamEnforcement::PROHIBITED) {
                    sec.restricted = true;
                    sec.restrictionReason = n.description;
                }
                for (const auto& kv : graph.getNodes()) {
                    if (kv.second.sectorId == sec.id) {
                        applyToWaypoint(kv.first);
                    }
                }
            }
        }
    }

    // Recompute airport effective operational flags after runway NOTAM updates
    for (auto& ap : airports) {
        ap.open = ap.isOperational();
    }

    if (prohibitedOrAvoidNodes.empty() && cautionNodes.empty()) {
        return report;
    }

    // 3. Evaluate airborne flights whose remaining route intersects any PROHIBITED/AVOID/CAUTION waypoint
    for (auto& ac : fleet) {
        if (!ac.isAirborne() || ac.routeWaypoints.size() < 2) continue;

        bool hitsBlocked = false;
        bool hitsCaution = false;
        string hitWp;
        for (size_t i = ac.currentWaypointIndex; i < ac.routeWaypoints.size(); ++i) {
            if (prohibitedOrAvoidNodes.count(ac.routeWaypoints[i]) > 0) {
                hitsBlocked = true;
                hitWp = ac.routeWaypoints[i];
                break;
            }
            if (cautionNodes.count(ac.routeWaypoints[i]) > 0) {
                hitsCaution = true;
                hitWp = ac.routeWaypoints[i];
            }
        }

        if (hitsCaution && !hitsBlocked) {
            ac.activeHazardName = "CAUTION NOTAM at " + hitWp;
            ac.activeHazardType = "CAUTION";
            ac.hazardActionTaken = "Caution advisory noted; transit permitted with cost penalty.";
            continue;
        }

        if (hitsBlocked) {
            report.affectedAircraftIds.push_back(ac.id);
            report.affectedCallsigns.push_back(ac.callsign);

            vector<GeoPoint> prevRem;
            prevRem.push_back(ac.position);
            for (size_t k = ac.currentWaypointIndex; k < ac.routePoints.size(); ++k) {
                prevRem.push_back(ac.routePoints[k]);
            }
            ac.previousRoutePoints = prevRem;
            ac.previousRouteWaypoints.assign(
                ac.routeWaypoints.begin() + min(ac.currentWaypointIndex, ac.routeWaypoints.size() - 1),
                ac.routeWaypoints.end()
            );

            string startWp = ac.origin;
            double bestDist = 1e18;
            for (const auto& kv : graph.getNodes()) {
                if (kv.second.restricted || prohibitedOrAvoidNodes.count(kv.first) > 0) continue;
                double d = distanceKm(ac.position, kv.second.position);
                if (d < bestDist) {
                    bestDist = d;
                    startWp = kv.first;
                }
            }

            RouteResult newRoute = RoutePlanner::findShortestPathAStar(
                graph, startWp, ac.destination, ac.speedKts
            );
            if (newRoute.found) {
                ac.currentRoutingSource = startWp;
                ac.routeWaypoints = newRoute.waypoints;
                ac.routePoints = newRoute.points;
                ac.routePoints.insert(ac.routePoints.begin(), ac.position);
                ac.currentWaypointIndex = 1;
                ac.hazardState = "APPROACHING_HAZARD";
                ac.activeHazardName = "Restricted Zone " + hitWp;
                ac.activeHazardType = "PROHIBITED";
                ac.hazardActionTaken = "Rerouted around " + hitWp + " before entry via A*.";
                ac.operationalExplanation = "Aircraft " + ac.callsign + " (" + ac.origin + " -> " + ac.destination +
                    ") detected active NOTAM restriction at " + hitWp + ". Calculated unrestricted alternative route via A* from " + startWp + ".";
                ac.addTimelineEntry(currentSimTimeSec, "NOTAM restriction at " + hitWp + " — rerouted via A* from " + startWp);
                report.actionsTaken.push_back(
                    "Rerouted " + ac.callsign + " around NOTAM-restricted " + hitWp + "."
                );
            } else {
                // Guard: never overwrite active hazard evacuation or emergency diversion with HOLDING
                if (ac.hazardState != "EVACUATING_HAZARD" && ac.emergency == EmergencyType::NONE) {
                    string prevSt = statusToString(ac.status);
                    ac.transitionTo(AircraftStatus::HOLDING);
                    ac.hazardActionTaken = "Placed in HOLDING: no unrestricted route available.";
                    ac.addTimelineEntry(currentSimTimeSec,
                        "STATE: " + prevSt + " -> HOLDING | fn=NotamManager::checkRestrictions | reason=No unrestricted corridor around " +
                        hitWp + " | hazard=" + ac.hazardState + " | fuel=" + ac.fuelStatus);
                    report.actionsTaken.push_back(
                        "Placed " + ac.callsign + " in HOLDING: no unrestricted route available."
                    );
                }
            }
        }
    }

    return report;
}

} // namespace atc
