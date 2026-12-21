#include "managers/operational_rule_engine.h"
#include "algorithms/route_planner.h"
#include "managers/weather_manager.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

using namespace std;

namespace atc {

DepartureValidationResult OperationalRuleEngine::validateDepartureFeasibility(
    const Aircraft& ac,
    const Airport& originAirport,
    const Airport& destinationAirport,
    const vector<Airport>& allAirports,
    const AirspaceGraph& graph,
    const vector<WeatherZone>& weatherZones,
    const vector<Notam>& notams,
    double currentSimTimeSec
) {
    DepartureValidationResult res;
    res.evaluated = true;
    res.validatedAtSimTimeSec = currentSimTimeSec;
    res.availableFuelPct = ac.fuelPercent;

    vector<string> reasons;

    // --- Helper: Check if an airport has active PROHIBITED NOTAM blocking airport or ALL its runways ---
    auto checkAirportNotam = [&](const Airport& ap, string& outReason) -> bool {
        int runwaysBlockedByNotam = 0;
        for (const auto& n : notams) {
            if (!n.isEffectiveAt(currentSimTimeSec)) continue;
            if (n.targetId == ap.code && n.enforcement == NotamEnforcement::PROHIBITED) {
                outReason = "Active PROHIBITED NOTAM " + n.id + " at " + ap.code + " (" + n.description + ")";
                return false;
            }
        }
        for (const auto& rwy : ap.runways) {
            bool rwyNotamClosed = rwy.closedByNotam;
            if (!rwyNotamClosed) {
                for (const auto& n : notams) {
                    if (!n.isEffectiveAt(currentSimTimeSec)) continue;
                    if ((n.category == NotamCategory::RUNWAY_CLOSURE ||
                         n.category == NotamCategory::RUNWAY_MAINTENANCE) &&
                        n.targetId == rwy.id && !rwy.isProtectedEmergencyRunway) {
                        rwyNotamClosed = true;
                        break;
                    }
                }
            }
            if (rwyNotamClosed) runwaysBlockedByNotam++;
        }
        if (!ap.runways.empty() && runwaysBlockedByNotam >= static_cast<int>(ap.runways.size())) {
            outReason = "All runways at " + ap.code + " are closed by active NOTAM";
            return false;
        }
        return true;
    };

    // --- Helper: Check weather at an airport at a given time (current or ETA) ---
    auto checkAirportWeather = [&](const Airport& ap, double evalTimeSec, string& outReason) -> bool {
        double worstWindKts = 8.0;
        double worstWindDir = 270.0;
        double worstVisKm = 10.0;

        for (const auto& z : weatherZones) {
            if (!z.isValidAt(evalTimeSec)) continue;
            if (distanceKm(ap.position, z.center) <= z.radiusKm) {
                if (z.severity >= 0.85) {
                    outReason = "PROHIBITED weather zone " + z.id + " (" + z.name + ") active at " + ap.code;
                    return false;
                }
                if (z.windSpeedKts > worstWindKts) {
                    worstWindKts = z.windSpeedKts;
                    worstWindDir = z.windDirectionDeg;
                }
                if (z.visibilityKm < worstVisKm) {
                    worstVisKm = z.visibilityKm;
                }
            }
        }

        // Check whether at least one non-closed runway meets crosswind & visibility limits
        int openRunways = 0;
        int weatherSuitRunways = 0;
        string lastWxReason;
        for (const auto& rwy : ap.runways) {
            if (!rwy.available || rwy.underMaintenance || rwy.closedByNotam) continue;
            openRunways++;
            double xwind = rwy.computeCrosswindKts(worstWindKts, worstWindDir);
            if (xwind > rwy.maxCrosswindKts) {
                ostringstream oss;
                oss << fixed << setprecision(1)
                    << "Crosswind " << xwind << " kts at " << ap.code << " exceeds limit (" << rwy.maxCrosswindKts << " kts)";
                lastWxReason = oss.str();
            } else if (worstVisKm < rwy.minVisibilityKm) {
                ostringstream oss;
                oss << fixed << setprecision(1)
                    << "Visibility " << worstVisKm << " km at " << ap.code << " below minimum (" << rwy.minVisibilityKm << " km)";
                lastWxReason = oss.str();
            } else {
                weatherSuitRunways++;
            }
        }
        if (openRunways > 0 && weatherSuitRunways == 0) {
            outReason = lastWxReason.empty() ? ("Weather exceeds runway operating limits at " + ap.code) : lastWxReason;
            return false;
        }
        return true;
    };

    // --- Build time-accurate route check (using graph + active weather/NOTAMs) ---
    AirspaceGraph evalGraph = graph;
    evalGraph.resetDynamicPenalties();
    for (const auto& kv : evalGraph.getNodes()) {
        evalGraph.setNodeRestricted(kv.first, false, "");
    }
    for (const auto& n : notams) {
        if (!n.isEffectiveAt(currentSimTimeSec)) continue;
        if (n.enforcement == NotamEnforcement::PROHIBITED && evalGraph.hasNode(n.targetId)) {
            evalGraph.setNodeRestricted(n.targetId, true, n.description);
        }
    }
    vector<WeatherZone> activeWxNow;
    for (auto z : weatherZones) {
        z.updateLifecycle(currentSimTimeSec);
        if (z.active) activeWxNow.push_back(z);
    }
    WeatherManager::applyWeatherToGraph(evalGraph, activeWxNow);

    double cruiseKts = max(420.0, ac.speedKts);
    RouteResult route = RoutePlanner::findShortestPathAStar(
        evalGraph, originAirport.code, destinationAirport.code, cruiseKts
    );

    bool routeHitsProhibitedWx = false;
    if (route.found && route.points.size() >= 2) {
        for (size_t i = 0; i + 1 < route.points.size(); ++i) {
            for (const auto& z : activeWxNow) {
                if (z.severity >= 0.85 && WeatherManager::segmentIntersectsZone(route.points[i], route.points[i + 1], z)) {
                    routeHitsProhibitedWx = true;
                    break;
                }
            }
            if (routeHitsProhibitedWx) break;
        }
    }

    if (!route.found || routeHitsProhibitedWx) {
        res.routePass = false;
        reasons.push_back(!route.found
            ? ("No feasible unrestricted route from " + originAirport.code + " to " + destinationAirport.code)
            : ("Planned route intersects active PROHIBITED weather zone"));
    }

    double routeDistKm = route.found ? route.totalDistanceKm : distanceKm(originAirport.position, destinationAirport.position);
    double etaSec = (routeDistKm / (cruiseKts * 1.852)) * 3600.0;

    // --- CHECK 6b (needed for CHECK 1 fuel math): Find feasible operational alternate airport ---
    const Airport* bestAlt = nullptr;
    double bestAltDistKm = 1e18;
    bool destIsOpen = (!destinationAirport.manuallyClosed && destinationAirport.isOperational() && destinationAirport.availableRunwayCount() > 0);
    for (const auto& cand : allAirports) {
        if (cand.code == destinationAirport.code) continue;
        // Do not count origin as a destination alternate when destination itself is closed (prevents KHI-only loop)
        if (!destIsOpen && cand.code == originAirport.code) continue;
        if (cand.manuallyClosed || !cand.isOperational() || cand.availableRunwayCount() <= 0) continue;
        string dummyReason;
        if (!checkAirportNotam(cand, dummyReason)) continue;
        if (!checkAirportWeather(cand, currentSimTimeSec + etaSec, dummyReason)) continue;
        double d = distanceKm(destinationAirport.position, cand.position);
        if (d < bestAltDistKm) {
            bestAltDistKm = d;
            bestAlt = &cand;
        }
    }

    if (bestAlt) {
        res.selectedAlternateCode = bestAlt->code;
        res.alternateFuelPct = (bestAltDistKm / 100.0) * ac.fuelBurnRatePer100Km;
        res.alternatePass = true;
    } else {
        res.alternatePass = false;
        res.alternateFuelPct = 0.0;
        reasons.push_back("No feasible operational alternate airport available for " + destinationAirport.code);
    }

    // --- CHECK 1: FUEL FEASIBILITY (Trip + Contingency/Approach + Reserve + Required Alternate) ---
    double tripFuelPct = (routeDistKm / 100.0) * ac.fuelBurnRatePer100Km;
    double contingencyPct = max(2.0, tripFuelPct * 0.05);
    double destOnlyRequiredPct = tripFuelPct + contingencyPct + ac.safetyReservePercent;
    res.requiredFuelPct = destOnlyRequiredPct;
    res.totalRequiredFuelPct = destOnlyRequiredPct + res.alternateFuelPct;

    if (ac.fuelPercent < res.totalRequiredFuelPct) {
        res.fuelPass = false;
        ostringstream oss;
        oss << fixed << setprecision(1);
        if (ac.fuelPercent >= destOnlyRequiredPct && res.alternateFuelPct > 0.0) {
            oss << "Fuel (" << ac.fuelPercent << "%) covers destination + reserve (" << destOnlyRequiredPct
                << "%), but is insufficient for required alternate " << res.selectedAlternateCode
                << " (total required " << res.totalRequiredFuelPct << "%)";
        } else {
            oss << "Insufficient fuel: " << ac.fuelPercent << "% available < "
                << res.totalRequiredFuelPct << "% required (trip " << tripFuelPct
                << "% + contingency " << contingencyPct << "% + reserve " << ac.safetyReservePercent
                << "% + alternate " << res.alternateFuelPct << "%)";
        }
        reasons.push_back(oss.str());
    }

    // --- CHECK 2: DEPARTURE AIRPORT (Origin Airport + Weather + NOTAM) ---
    string origNotamReason;
    if (!checkAirportNotam(originAirport, origNotamReason)) {
        res.originNotamPass = false;
        reasons.push_back(origNotamReason);
    }
    string origWxReason;
    if (!checkAirportWeather(originAirport, currentSimTimeSec, origWxReason)) {
        res.originWeatherPass = false;
        reasons.push_back(origWxReason);
    }
    if (originAirport.manuallyClosed || !originAirport.isOperational() || originAirport.availableRunwayCount() <= 0) {
        res.originAirportPass = false;
        reasons.push_back("Origin airport " + originAirport.code + " unavailable (" + originAirport.unavailabilityReason() + ")");
    }

    // --- CHECK 3, 4 & 5: DESTINATION AIRPORT (Destination Airport + Weather at ETA + NOTAM + Capacity) ---
    string destNotamReason;
    if (!checkAirportNotam(destinationAirport, destNotamReason)) {
        res.destinationNotamPass = false;
        reasons.push_back(destNotamReason);
    }
    string destWxReason;
    if (!checkAirportWeather(destinationAirport, currentSimTimeSec, destWxReason) ||
        !checkAirportWeather(destinationAirport, currentSimTimeSec + etaSec, destWxReason)) {
        res.destinationWeatherPass = false;
        reasons.push_back(destWxReason);
    }
    bool destCapacityBlocked = (destinationAirport.activeInboundCount >= destinationAirport.capacity * 2);
    if (destinationAirport.manuallyClosed || !destinationAirport.isOperational() || destinationAirport.availableRunwayCount() <= 0) {
        res.destinationAirportPass = false;
        reasons.push_back("Destination airport " + destinationAirport.code + " unavailable (" + destinationAirport.unavailabilityReason() + ")");
    } else if (destCapacityBlocked) {
        res.destinationAirportPass = false;
        reasons.push_back("Destination airport " + destinationAirport.code + " arrival capacity exceeded");
    }

    // --- FINAL AUTHORIZATION DECISION (strict priority order, NEVER approves if ANY check failed) ---
    if (!res.fuelPass) {
        res.approved = false;
        res.decision = "BLOCKED_FUEL";
        res.failedCheck = "CHECK 1 - FUEL FEASIBILITY";
    } else if (!res.originNotamPass) {
        res.approved = false;
        res.decision = "BLOCKED_ORIGIN_NOTAM";
        res.failedCheck = "CHECK 2/5 - ORIGIN NOTAM";
    } else if (!res.originWeatherPass) {
        res.approved = false;
        res.decision = "BLOCKED_ORIGIN_WEATHER";
        res.failedCheck = "CHECK 2/4 - ORIGIN WEATHER";
    } else if (!res.originAirportPass) {
        res.approved = false;
        res.decision = originAirport.manuallyClosed ? "BLOCKED_ORIGIN_CLOSED" : "BLOCKED_NO_SUITABLE_RUNWAY";
        res.failedCheck = "CHECK 2 - DEPARTURE AIRPORT";
    } else if (!res.destinationNotamPass) {
        res.approved = false;
        res.decision = "BLOCKED_DESTINATION_NOTAM";
        res.failedCheck = "CHECK 3/5 - DESTINATION NOTAM";
    } else if (!res.destinationWeatherPass) {
        res.approved = false;
        res.decision = "BLOCKED_DESTINATION_WEATHER";
        res.failedCheck = "CHECK 3/4 - DESTINATION WEATHER";
    } else if (!res.destinationAirportPass) {
        res.approved = false;
        if (destCapacityBlocked) res.decision = "BLOCKED_CAPACITY";
        else if (destinationAirport.manuallyClosed) res.decision = "BLOCKED_DESTINATION_CLOSED";
        else res.decision = "BLOCKED_NO_SUITABLE_RUNWAY";
        res.failedCheck = "CHECK 3 - DESTINATION AIRPORT";
    } else if (!res.routePass) {
        res.approved = false;
        res.decision = "BLOCKED_ROUTE";
        res.failedCheck = "CHECK 6 - ROUTE FEASIBILITY";
    } else if (!res.alternatePass) {
        res.approved = false;
        res.decision = "BLOCKED_NO_FEASIBLE_ALTERNATE";
        res.failedCheck = "CHECK 6 - ALTERNATE FEASIBILITY";
    } else {
        res.approved = true;
        res.decision = "APPROVED";
        res.failedCheck = "NONE";
        ostringstream ok;
        ok << fixed << setprecision(1)
           << "Departure APPROVED (" << originAirport.code << " -> " << destinationAirport.code
           << "): fuel " << ac.fuelPercent << "% >= " << res.totalRequiredFuelPct
           << "% required (alt " << res.selectedAlternateCode << "), origin/destination/weather/NOTAM/route checks passed.";
        res.reason = ok.str();
        return res;
    }

    // Join all failed reasons transparently
    string joined;
    for (size_t i = 0; i < reasons.size(); ++i) {
        if (i > 0) joined += "; ";
        joined += reasons[i];
    }
    res.reason = joined;
    return res;
}

HoldingDecisionResult OperationalRuleEngine::evaluateHoldingRequest(
    const Aircraft& ac,
    const string& fixId,
    const GeoPoint& fixPos,
    const string& reason,
    double currentSimTimeSec,
    double efcDurationSec
) {
    HoldingDecisionResult res;
    res.audit.triggerEvent = "HOLDING_REQUEST (" + ac.callsign + ")";
    res.audit.applicableRule = "ICAO Doc 4444 / Doc 8168 Designated Holding & Fuel Reserve Check";
    res.audit.requiredConditions = "Valid operational reason, designated fix, remaining fuel after hold >= reserve";
    res.audit.startTimeSec = currentSimTimeSec;
    res.audit.releaseCondition = "Destination runway available or EFC reached";

    if (ac.emergency != EmergencyType::NONE) {
        res.approved = false;
        res.audit.decision = "REJECTED";
        res.audit.reason = "Aircraft has active emergency (" + emergencyToString(ac.emergency) +
            "); emergency flights receive priority landing/diversion instead of holding.";
        return res;
    }

    if (ac.hazardState == "EVACUATING_HAZARD") {
        res.approved = false;
        res.audit.decision = "REJECTED";
        res.audit.reason = "Aircraft is actively evacuating a hazard zone; holding cannot overwrite evacuation.";
        return res;
    }

    double holdMinutes = max(1.0, efcDurationSec / 60.0);
    double holdingBurnPct = holdMinutes * HOLDING_FUEL_BURN_PCT_PER_MIN;
    double projectedFuelAfterHold = ac.fuelPercent - holdingBurnPct - ac.estimatedFuelRequiredPct;

    HoldingAssignment h;
    h.holdingFixId = fixId.empty() ? (ac.destination + "-HOLD") : fixId;
    h.fixPosition = fixPos;
    h.inboundCourseDeg = 280.0;
    h.turnDirection = "RIGHT";
    h.legDurationSec = (ac.altitudeFt <= 14000.0) ? 60.0 : 90.0;
    h.assignedAltitudeFt = max(8000.0, min(ac.altitudeFt, 16000.0));
    h.enteredAtSec = currentSimTimeSec;
    h.expectedFurtherClearanceSec = currentSimTimeSec + efcDurationSec;
    h.reason = reason.empty() ? "Arrival sequencing / runway congestion" : reason;
    h.releaseCondition = "Release when " + ac.destination + " runway slot clears or at EFC";
    h.fuelAllowancePct = holdingBurnPct;
    h.fuelFeasible = (projectedFuelAfterHold >= ac.safetyReservePercent);

    if (!h.fuelFeasible) {
        res.approved = false;
        res.recommendDiversion = true;
        res.assignment = h;
        ostringstream oss;
        oss << fixed << setprecision(1)
            << "Holding at " << h.holdingFixId << " unsafe: projected fuel after "
            << holdMinutes << " min hold + approach is " << projectedFuelAfterHold
            << "% (below " << ac.safetyReservePercent << "% reserve). Diversion evaluation required.";
        res.audit.decision = "REJECTED_LOW_FUEL_DIVERT";
        res.audit.reason = oss.str();
        return res;
    }

    h.active = true;
    res.approved = true;
    res.assignment = h;
    ostringstream oss;
    oss << fixed << setprecision(1)
        << "Cleared to hold at designated fix " << h.holdingFixId << " (" << h.turnDirection
        << " turns, " << h.legDurationSec << "s legs, FL" << static_cast<int>(h.assignedAltitudeFt / 100.0)
        << "). Reason: " << h.reason << ". Projected fuel after hold: " << projectedFuelAfterHold << "%.";
    res.audit.decision = "APPROVED_HOLDING";
    res.audit.reason = oss.str();
    return res;
}

string OperationalRuleEngine::evaluateHoldingContinuation(
    const Aircraft& ac,
    const Airport* destAirport,
    double currentSimTimeSec
) {
    // 1. Fuel check first: never hold below reserve + safety buffer
    double projectedFuel = ac.fuelPercent - ac.estimatedFuelRequiredPct;
    if (projectedFuel < ac.safetyReservePercent + 1.0) {
        return "DIVERT_LOW_FUEL";
    }

    // 2. Destination closed completely -> cannot keep holding indefinitely, evaluate diversion
    if (destAirport && !destAirport->isOperational() &&
        (currentSimTimeSec >= ac.holding.expectedFurtherClearanceSec || projectedFuel < ac.safetyReservePercent + 5.0)) {
        return "DIVERT_DEST_UNAVAILABLE";
    }

    // 3. Release to approach once EFC reached and destination has usable runway
    if (destAirport && destAirport->isOperational() &&
        currentSimTimeSec >= ac.holding.expectedFurtherClearanceSec) {
        return "RELEASE_TO_APPROACH";
    }

    return "CONTINUE_HOLD";
}

vector<EmergencyTeam> OperationalRuleEngine::buildDefaultEmergencyTeams(
    const vector<Airport>& airports
) {
    vector<EmergencyTeam> teams;
    for (const auto& ap : airports) {
        // ARFF units scale with airport emergencyServiceLevel (ICAO Annex 14 Cat 7-10)
        int fireUnits = (ap.emergencyServiceLevel >= 9) ? 2 : 1;
        for (int i = 1; i <= fireUnits; ++i) {
            EmergencyTeam t;
            t.teamId = "ARFF-" + ap.code + "-" + to_string(i);
            t.airportCode = ap.code;
            t.role = "FIRE_RESCUE";
            t.status = "AVAILABLE";
            t.personnelCount = 8;
            t.equipmentSummary = "ARFF Crash Tender (Foam/Water), Thermal Rescue Gear";
            teams.push_back(t);
        }

        EmergencyTeam med;
        med.teamId = "MED-" + ap.code + "-1";
        med.airportCode = ap.code;
        med.role = "MEDICAL_RESPONSE";
        med.status = "AVAILABLE";
        med.personnelCount = 5;
        med.equipmentSummary = "Airport Trauma Ambulance & Paramedic Unit";
        teams.push_back(med);

        EmergencyTeam ops;
        ops.teamId = "OPS-" + ap.code + "-1";
        ops.airportCode = ap.code;
        ops.role = "OPERATIONS_SAFETY";
        ops.status = "AVAILABLE";
        ops.personnelCount = 4;
        ops.equipmentSummary = "Runway Inspection & Emergency Coordination Command Van";
        teams.push_back(ops);
    }
    return teams;
}

EmergencyDispatchResult OperationalRuleEngine::dispatchEmergencyTeams(
    vector<EmergencyTeam>& teams,
    const string& targetAirportCode,
    const Aircraft& ac,
    double currentSimTimeSec
) {
    EmergencyDispatchResult res;

    // Determine required roles based on emergency type
    vector<string> requiredRoles;
    switch (ac.emergency) {
        case EmergencyType::FIRE_SMOKE:
        case EmergencyType::ENGINE_FAILURE:
        case EmergencyType::FORCED_LANDING:
            requiredRoles = {"FIRE_RESCUE", "MEDICAL_RESPONSE", "OPERATIONS_SAFETY"};
            break;
        case EmergencyType::MEDICAL:
        case EmergencyType::CABIN_PRESSURE:
            requiredRoles = {"MEDICAL_RESPONSE", "OPERATIONS_SAFETY"};
            break;
        case EmergencyType::LOW_FUEL:
        default:
            requiredRoles = {"FIRE_RESCUE", "OPERATIONS_SAFETY"};
            break;
    }

    for (const auto& role : requiredRoles) {
        // Prevent double-booking: only pick AVAILABLE teams at targetAirportCode (not already assigned)
        bool alreadyAssigned = false;
        for (const auto& t : teams) {
            if (t.airportCode == targetAirportCode && t.role == role && t.assignedAircraftId == ac.id && t.status != "AVAILABLE") {
                alreadyAssigned = true;
                res.assignedTeamIds.push_back(t.teamId);
                res.rolesAssigned.push_back(t.role);
                break;
            }
        }
        if (alreadyAssigned) continue;

        for (auto& t : teams) {
            if (t.airportCode == targetAirportCode && t.role == role && t.status == "AVAILABLE") {
                t.status = "DISPATCHED";
                t.assignedAircraftId = ac.id;
                t.assignedCallsign = ac.callsign;
                t.emergencyType = emergencyToString(ac.emergency);
                t.dispatchedAtSec = currentSimTimeSec;
                t.releasedAtSec = -1.0;
                res.assignedTeamIds.push_back(t.teamId);
                res.rolesAssigned.push_back(t.role);
                break;
            }
        }
    }

    if (res.assignedTeamIds.empty()) {
        res.summary = "No idle emergency ground teams currently available at " + targetAirportCode + ".";
    } else {
        string joined;
        for (size_t i = 0; i < res.assignedTeamIds.size(); ++i) {
            if (i > 0) joined += ", ";
            joined += res.assignedTeamIds[i];
        }
        res.summary = "Dispatched " + joined + " at " + targetAirportCode + " for " + ac.callsign +
            " (" + emergencyToString(ac.emergency) + ").";
    }
    return res;
}

int OperationalRuleEngine::releaseEmergencyTeams(
    vector<EmergencyTeam>& teams,
    const string& aircraftId,
    double currentSimTimeSec
) {
    int released = 0;
    for (auto& t : teams) {
        if (t.assignedAircraftId == aircraftId && t.status != "AVAILABLE") {
            t.status = "AVAILABLE";
            t.assignedAircraftId.clear();
            t.assignedCallsign.clear();
            t.emergencyType.clear();
            t.releasedAtSec = currentSimTimeSec;
            released++;
        }
    }
    return released;
}

} // namespace atc
