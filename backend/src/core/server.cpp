#include "core/server.h"
#include "httplib.h"
#include "json.hpp"
#include <iostream>
#include <mutex>

using namespace std;

using json = nlohmann::json;

namespace atc {

namespace {

json geoToJson(const GeoPoint& p) {
    return {{"lat", p.lat}, {"lon", p.lon}};
}

json aircraftToJson(const Aircraft& ac) {
    json pts = json::array();
    for (const auto& p : ac.routePoints) pts.push_back(geoToJson(p));
    json prevPts = json::array();
    for (const auto& p : ac.previousRoutePoints) prevPts.push_back(geoToJson(p));
    json travelled = json::array();
    for (const auto& p : ac.travelledPath) travelled.push_back(geoToJson(p));
    json origTraj = json::array();
    for (const auto& p : ac.originalTrajectory) origTraj.push_back(geoToJson(p));
    json propTraj = json::array();
    for (const auto& p : ac.proposedTrajectory) propTraj.push_back(geoToJson(p));
    json divCands = json::array();
    for (const auto& c : ac.diversionCandidates) {
        divCands.push_back({
            {"airportCode", c.airportCode},
            {"airportName", c.airportName},
            {"distanceKm", c.distanceKm},
            {"estimatedFuelRequiredPct", c.estimatedFuelRequiredPct},
            {"estimatedRemainingFuelPct", c.estimatedRemainingFuelPct},
            {"safetyReservePct", c.safetyReservePct},
            {"airportOperational", c.airportOperational},
            {"availableRunways", c.availableRunways},
            {"notamRestricted", c.notamRestricted},
            {"weatherSeverity", c.weatherSeverity},
            {"feasibleWithReserve", c.feasibleWithReserve},
            {"reachableEmergency", c.reachableEmergency},
            {"isOriginalDestination", c.isOriginalDestination},
            {"selected", c.selected},
            {"statusReason", c.statusReason}
        });
    }
    json exitCands = json::array();
    for (const auto& e : ac.exitCandidates) {
        exitCands.push_back({
            {"label", e.label},
            {"exitWpId", e.exitWpId},
            {"dToExitKm", e.dToExitKm},
            {"dOnwardKm", e.dOnwardKm},
            {"dTotalKm", e.dTotalKm},
            {"fuelRequiredPct", e.fuelRequiredPct},
            {"fuelRemainingPct", e.fuelRemainingPct},
            {"weatherValid", e.weatherValid},
            {"fuelFeasible", e.fuelFeasible},
            {"selected", e.selected},
            {"waypoints", e.waypoints},
            {"reason", e.reason}
        });
    }

    return {
        {"id", ac.id},
        {"callsign", ac.callsign},
        {"aircraftType", ac.aircraftType},
        {"origin", ac.origin},
        {"currentRoutingSource", ac.currentRoutingSource},
        {"destination", ac.destination},
        {"originalDestination", ac.originalDestination},
        {"emergencyDiversionDestination", ac.emergencyDiversionDestination},
        {"proposedAdminDestination", ac.proposedAdminDestination},
        {"position", geoToJson(ac.position)},
        {"altitudeFt", ac.altitudeFt},
        {"targetAltitudeFt", ac.targetAltitudeFt},
        {"speedKts", ac.speedKts},
        {"headingDeg", ac.headingDeg},
        {"flightLevel", ac.flightLevel},
        {"status", statusToString(ac.status)},
        {"emergency", emergencyToString(ac.emergency)},
        {"emergencyPriority", ac.emergencyPriority},
        {"emergencyDescription", ac.emergencyDescription},
        {"emergencyDiversionReason", ac.emergencyDiversionReason},
        {"emergencyHistory", ac.emergencyHistory},
        {"emergencyRerouteAuditLog", [&]() {
            json arr = json::array();
            for (const auto& a : ac.emergencyRerouteAuditLog) {
                arr.push_back({
                    {"aircraftId", a.aircraftId},
                    {"emergencyType", a.emergencyType},
                    {"previousDestination", a.previousDestination},
                    {"proposedDestination", a.proposedDestination},
                    {"position", geoToJson(a.position)},
                    {"remainingFuelPct", a.remainingFuelPct},
                    {"previousFeasible", a.previousFeasible},
                    {"proposedFeasible", a.proposedFeasible},
                    {"previousSuitabilityScore", a.previousSuitabilityScore},
                    {"proposedSuitabilityScore", a.proposedSuitabilityScore},
                    {"decision", a.decision},
                    {"reason", a.reason},
                    {"adminId", a.adminId},
                    {"simTimeSec", a.simTimeSec},
                    {"newActiveDestination", a.newActiveDestination}
                });
            }
            return arr;
        }()},
        {"holding", {
            {"active", ac.holding.active},
            {"holdingFixId", ac.holding.holdingFixId},
            {"inboundCourseDeg", ac.holding.inboundCourseDeg},
            {"turnDirection", ac.holding.turnDirection},
            {"legDurationSec", ac.holding.legDurationSec},
            {"assignedAltitudeFt", ac.holding.assignedAltitudeFt},
            {"enteredAtSec", ac.holding.enteredAtSec},
            {"expectedFurtherClearanceSec", ac.holding.expectedFurtherClearanceSec},
            {"reason", ac.holding.reason},
            {"releaseCondition", ac.holding.releaseCondition},
            {"fuelAllowancePct", ac.holding.fuelAllowancePct},
            {"fuelFeasible", ac.holding.fuelFeasible}
        }},
        {"fuelPercent", ac.fuelPercent},
        {"fuelBurnRatePer100Km", ac.fuelBurnRatePer100Km},
        {"safetyReservePercent", ac.safetyReservePercent},
        {"estimatedFuelRequiredPct", ac.estimatedFuelRequiredPct},
        {"estimatedRemainingFuelPct", ac.estimatedRemainingFuelPct},
        {"routeFuelFeasible", ac.routeFuelFeasible},
        {"fuelStatus", ac.fuelStatus},
        {"isFuelDiversion", ac.isFuelDiversion},
        {"refuellingRemainingSec", ac.refuellingRemainingSec},
        {"hazardState", ac.hazardState},
        {"activeHazardName", ac.activeHazardName},
        {"activeHazardType", ac.activeHazardType},
        {"hazardActionTaken", ac.hazardActionTaken},
        {"lastRoutingAlgorithm", ac.lastRoutingAlgorithm},
        {"lastRerouteReason", ac.lastRerouteReason},
        {"lastNodesExpanded", ac.lastNodesExpanded},
        {"lastCalcTimeMs", ac.lastCalcTimeMs},
        {"previousRemainingDistanceKm", ac.previousRemainingDistanceKm},
        {"activeRouteDistanceKm", ac.activeRouteDistanceKm},
        {"operationalExplanation", ac.operationalExplanation},
        {"diversionExplanation", ac.diversionExplanation},
        {"diversionCandidates", divCands},
        {"exitCandidates", exitCands},
        {"previousRouteIntersectsWeather", ac.previousRouteIntersectsWeather},
        {"activeRouteIntersectsWeather", ac.activeRouteIntersectsWeather},
        {"timeline", ac.timeline},
        {"currentSectorId", ac.currentSectorId},
        {"assignedRunwayId", ac.assignedRunwayId},
        {"scheduledSlotTimeSec", ac.scheduledSlotTimeSec},
        {"rerouteCount", ac.rerouteCount},
        {"adminRerouteCount", ac.adminRerouteCount},
        {"requiresAtcReview", ac.requiresAtcReview},
        {"atcReviewReason", ac.atcReviewReason},
        {"currentDiversionDecision", ac.currentDiversionDecision},
        {"previousDiversionDestinations", ac.previousDiversionDestinations},
        {"failedCandidateReasons", ac.failedCandidateReasons},
        {"departureValidation", {
            {"evaluated", ac.lastDepartureValidation.evaluated},
            {"approved", ac.lastDepartureValidation.approved},
            {"decision", ac.lastDepartureValidation.decision},
            {"failedCheck", ac.lastDepartureValidation.failedCheck},
            {"reason", ac.lastDepartureValidation.reason},
            {"fuelPass", ac.lastDepartureValidation.fuelPass},
            {"originAirportPass", ac.lastDepartureValidation.originAirportPass},
            {"originWeatherPass", ac.lastDepartureValidation.originWeatherPass},
            {"originNotamPass", ac.lastDepartureValidation.originNotamPass},
            {"destinationAirportPass", ac.lastDepartureValidation.destinationAirportPass},
            {"destinationWeatherPass", ac.lastDepartureValidation.destinationWeatherPass},
            {"destinationNotamPass", ac.lastDepartureValidation.destinationNotamPass},
            {"routePass", ac.lastDepartureValidation.routePass},
            {"alternatePass", ac.lastDepartureValidation.alternatePass},
            {"requiredFuelPct", ac.lastDepartureValidation.requiredFuelPct},
            {"alternateFuelPct", ac.lastDepartureValidation.alternateFuelPct},
            {"totalRequiredFuelPct", ac.lastDepartureValidation.totalRequiredFuelPct},
            {"availableFuelPct", ac.lastDepartureValidation.availableFuelPct},
            {"selectedAlternateCode", ac.lastDepartureValidation.selectedAlternateCode},
            {"validatedAtSimTimeSec", ac.lastDepartureValidation.validatedAtSimTimeSec}
        }},
        {"routeWaypoints", ac.routeWaypoints},
        {"routePoints", pts},
        {"previousRouteWaypoints", ac.previousRouteWaypoints},
        {"previousRoutePoints", prevPts},
        {"currentWaypointIndex", ac.currentWaypointIndex},
        {"travelledPath", travelled},
        {"hasConflict", ac.hasConflict},
        {"conflictWithId", ac.conflictWithId},
        {"originalTrajectory", origTraj},
        {"proposedTrajectory", propTraj}
    };
}

json runwayToJson(const Runway& rwy) {
    json occs = json::array();
    for (const auto& o : rwy.occupancies) {
        occs.push_back({
            {"occupancyId", o.occupancyId},
            {"actorId", o.actorId},
            {"actorLabel", o.actorLabel},
            {"activity", runwayActivityToString(o.activity)},
            {"startTimeSec", o.startTimeSec},
            {"endTimeSec", o.endTimeSec},
            {"active", o.active}
        });
    }
    return {
        {"id", rwy.id},
        {"airportCode", rwy.airportCode},
        {"name", rwy.name},
        {"lengthMeters", rwy.lengthMeters},
        {"headingDeg", rwy.headingDeg},
        {"available", rwy.available},
        {"underMaintenance", rwy.underMaintenance},
        {"closedByNotam", rwy.closedByNotam},
        {"isProtectedEmergencyRunway", rwy.isProtectedEmergencyRunway},
        {"weatherRestricted", rwy.weatherRestricted},
        {"weatherRestrictionReason", rwy.weatherRestrictionReason},
        {"maxCrosswindKts", rwy.maxCrosswindKts},
        {"currentCrosswindKts", rwy.currentCrosswindKts},
        {"minVisibilityKm", rwy.minVisibilityKm},
        {"currentVisibilityKm", rwy.currentVisibilityKm},
        {"runwayStatus", rwy.runwayStatus()},
        {"operational", rwy.isOperational()},
        {"occupancies", occs}
    };
}

json airportToJson(const Airport& ap) {
    json rwys = json::array();
    for (const auto& r : ap.runways) rwys.push_back(runwayToJson(r));
    return {
        {"code", ap.code},
        {"name", ap.name},
        {"city", ap.city},
        {"position", geoToJson(ap.position)},
        {"capacity", ap.capacity},
        {"emergencyServiceLevel", ap.emergencyServiceLevel},
        {"open", ap.isOperational()},
        {"manuallyClosed", ap.manuallyClosed},
        {"isProtectedEmergencyHub", ap.isProtectedEmergencyHub},
        {"protectedEmergencyRunwayId", ap.protectedEmergencyRunwayId},
        {"operationalStatus", ap.operationalStatus()},
        {"unavailabilityReason", ap.unavailabilityReason()},
        {"closureReason", ap.unavailabilityReason()},
        {"availableRunways", ap.availableRunwayCount()},
        {"totalArrivals", ap.totalArrivals},
        {"totalDepartures", ap.totalDepartures},
        {"activeInboundCount", ap.activeInboundCount},
        {"activeOutboundCount", ap.activeOutboundCount},
        {"scheduledOutboundCount", ap.scheduledOutboundCount},
        {"runways", rwys}
    };
}

json sectorToJson(const Sector& s) {
    return {
        {"id", s.id},
        {"name", s.name},
        {"controllerName", s.controllerName},
        {"minLat", s.minLat},
        {"maxLat", s.maxLat},
        {"minLon", s.minLon},
        {"maxLon", s.maxLon},
        {"capacity", s.capacity},
        {"currentAircraftCount", s.currentAircraftCount},
        {"incomingCount", s.incomingCount},
        {"outgoingCount", s.outgoingCount},
        {"loadRatio", s.loadRatio()},
        {"restricted", s.restricted},
        {"restrictionReason", s.restrictionReason},
        {"overloaded", s.currentAircraftCount > s.capacity}
    };
}

json weatherToJson(const WeatherZone& w, double simTimeSec = 0.0) {
    return {
        {"id", w.id},
        {"name", w.name},
        {"type", weatherToString(w.type)},
        {"center", geoToJson(w.center)},
        {"radiusKm", w.radiusKm},
        {"severity", w.severity},
        {"windSpeedKts", w.windSpeedKts},
        {"windDirectionDeg", w.windDirectionDeg},
        {"visibilityKm", w.visibilityKm},
        {"temperatureC", w.temperatureC},
        {"nearestAirportCode", w.nearestAirportCode},
        {"enforcement", w.enforcementCategory()},
        {"issueTimeSec", w.issueTimeSec},
        {"startTimeSec", w.startTimeSec},
        {"endTimeSec", w.endTimeSec},
        {"lastUpdatedSec", w.lastUpdatedSec},
        {"classification", w.classification},
        {"dataSource", w.dataSource},
        {"operationalEffect", w.operationalEffect},
        {"lifecycleStatus", weatherLifecycleToString(w.lifecycleStatus)},
        {"timeRemainingSec", w.timeRemainingSec(simTimeSec)},
        {"active", w.active}
    };
}

json notamToJson(const Notam& n, double simTimeSec = 0.0) {
    return {
        {"id", n.id},
        {"category", notamCategoryToString(n.category)},
        {"enforcement", enforcementToString(n.enforcement)},
        {"targetId", n.targetId},
        {"description", n.description},
        {"issuer", n.issuer},
        {"issueTimeSec", n.issueTimeSec},
        {"startTimeSec", n.startTimeSec},
        {"endTimeSec", n.endTimeSec},
        {"scheduleCycleSec", n.scheduleCycleSec},
        {"scheduleActiveDurationSec", n.scheduleActiveDurationSec},
        {"replacesNotamId", n.replacesNotamId},
        {"lifecycleStatus", notamLifecycleToString(n.lifecycleStatus)},
        {"timeRemainingSec", n.timeRemainingSec(simTimeSec)},
        {"severity", n.severity},
        {"active", n.active}
    };
}

json emergencyTeamToJson(const EmergencyTeam& t) {
    return {
        {"teamId", t.teamId},
        {"airportCode", t.airportCode},
        {"role", t.role},
        {"status", t.status},
        {"assignedAircraftId", t.assignedAircraftId},
        {"assignedCallsign", t.assignedCallsign},
        {"emergencyType", t.emergencyType},
        {"dispatchedAtSec", t.dispatchedAtSec},
        {"releasedAtSec", t.releasedAtSec},
        {"personnelCount", t.personnelCount},
        {"equipmentSummary", t.equipmentSummary}
    };
}

json clearanceToJson(const ClearanceDecision& d) {
    return {
        {"granted", d.granted},
        {"runwayId", d.runwayId},
        {"actorId", d.actorId},
        {"actorLabel", d.actorLabel},
        {"activity", runwayActivityToString(d.activity)},
        {"grantedStartSec", d.grantedStartSec},
        {"grantedEndSec", d.grantedEndSec},
        {"conflictingActorLabel", d.conflictingActorLabel},
        {"reason", d.reason},
        {"suggestedSafeStartSec", d.suggestedSafeStartSec},
        {"suggestedSafeEndSec", d.suggestedSafeEndSec}
    };
}

json delayReportToJson(const DelayAnalysisReport& rep) {
    json flights = json::array();
    for (const auto& f : rep.flights) {
        flights.push_back({
            {"flightId", f.flightId},
            {"callsign", f.callsign},
            {"aircraftTail", f.aircraftTail},
            {"origin", f.origin},
            {"destination", f.destination},
            {"scheduledDepartureMin", f.scheduledDepartureMin},
            {"scheduledArrivalMin", f.scheduledArrivalMin},
            {"turnaroundMinutes", f.turnaroundMinutes},
            {"initialDelayMin", f.initialDelayMin},
            {"predictedDepartureDelayMin", f.predictedDepartureDelayMin},
            {"predictedArrivalDelayMin", f.predictedArrivalDelayMin},
            {"recoveredDepartureDelayMin", f.recoveredDepartureDelayMin},
            {"recoveredArrivalDelayMin", f.recoveredArrivalDelayMin},
            {"recoveryAction", f.recoveryAction},
            {"dependentFlightIds", f.dependentFlightIds}
        });
    }
    return {
        {"disruptedFlightId", rep.disruptedFlightId},
        {"injectedDelayMin", rep.injectedDelayMin},
        {"topologicalOrder", rep.topologicalOrder},
        {"flights", flights},
        {"totalDelayBeforeRecoveryMin", rep.totalDelayBeforeRecoveryMin},
        {"totalDelayAfterRecoveryMin", rep.totalDelayAfterRecoveryMin},
        {"affectedFlightCount", rep.affectedFlightCount},
        {"summary", rep.summary}
    };
}

void setCorsHeaders(httplib::Response& res) {
    res.set_header("Access-Control-Allow-Origin", "*");
    res.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
    res.set_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
}

void sendJson(httplib::Response& res, const json& body, int status = 200) {
    setCorsHeaders(res);
    res.status = status;
    res.set_content(body.dump(), "application/json");
}

} // namespace

ApiServer::ApiServer(SimulationEngine& engine) : engine_(engine) {}

void ApiServer::start(const string& host, int port) {
    httplib::Server svr;

    // Handle CORS preflight for all routes
    svr.Options(R"(.*)", [](const httplib::Request&, httplib::Response& res) {
        setCorsHeaders(res);
        res.status = 204;
    });

    // Health check endpoint (required for Render & monitoring)
    svr.Get("/api/health", [this](const httplib::Request&, httplib::Response& res) {
        sendJson(res, {
            {"status", "ok"},
            {"service", "ATC Nexus C++17 Backend"},
            {"sessionId", engine_.getCurrentSessionId()},
            {"simulationRunning", engine_.isRunning()},
            {"simTimeSec", engine_.getSimTimeSec()}
        });
    });

    // Simulation status
    svr.Get("/api/simulation/status", [this](const httplib::Request&, httplib::Response& res) {
        auto cfg = engine_.getConfig();
        sendJson(res, {
            {"sessionId", engine_.getCurrentSessionId()},
            {"running", engine_.isRunning()},
            {"simTimeSec", engine_.getSimTimeSec()},
            {"initialAircraftCount", cfg.initialAircraftCount},
            {"speedMultiplier", cfg.speedMultiplier},
            {"randomSeed", cfg.randomSeed},
            {"minHorizontalSepKm", cfg.minHorizontalSepKm},
            {"minVerticalSepFt", cfg.minVerticalSepFt},
            {"autoResolveConflicts", cfg.autoResolveConflicts}
        });
    });

    // Dashboard aggregated payload
    svr.Get("/api/dashboard", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        // Single authoritative network & airport statistics pass (shared with /api/airports)
        NetworkStatistics stats = engine_.computeNetworkStatistics();

        json flightsJson = json::array();
        for (const auto& ac : engine_.getAircraft()) {
            flightsJson.push_back(aircraftToJson(ac));
        }

        json airportsJson = json::array();
        for (const auto& ap : engine_.getAirports()) airportsJson.push_back(airportToJson(ap));

        json sectorsJson = json::array();
        for (const auto& s : engine_.getSectors()) sectorsJson.push_back(sectorToJson(s));

        json weatherJson = json::array();
        double nowSim = engine_.getSimTimeSec();
        for (const auto& w : engine_.getWeatherZones()) weatherJson.push_back(weatherToJson(w, nowSim));

        json alertsJson = json::array();
        for (const auto& a : engine_.getAlerts()) {
            alertsJson.push_back({
                {"id", a.id}, {"type", a.type}, {"severity", a.severity},
                {"title", a.title}, {"detail", a.detail}, {"simTimeSec", a.simTimeSec}
            });
        }

        json conflictsJson = json::array();
        for (const auto& c : engine_.getActiveConflicts()) {
            conflictsJson.push_back({
                {"conflictId", c.conflictId},
                {"aircraftAId", c.aircraftAId},
                {"aircraftACallsign", c.aircraftACallsign},
                {"aircraftBId", c.aircraftBId},
                {"aircraftBCallsign", c.aircraftBCallsign},
                {"cpaHorizontalKm", c.cpaHorizontalKm},
                {"cpaVerticalFt", c.cpaVerticalFt},
                {"tcpaSec", c.tcpaSec},
                {"severity", severityToString(c.severity)},
                {"description", c.description}
            });
        }

        json waypointsJson = json::array();
        for (const auto& kv : engine_.getAirspaceGraph().getNodes()) {
            waypointsJson.push_back({
                {"id", kv.second.id},
                {"name", kv.second.name},
                {"position", geoToJson(kv.second.position)},
                {"sectorId", kv.second.sectorId},
                {"restricted", kv.second.restricted},
                {"restrictionReason", kv.second.restrictionReason}
            });
        }

        const auto& md = engine_.getLastMassDiversionReport();
        json assignedMap = json::object();
        for (const auto& kv : md.assignedPerAirport) assignedMap[kv.first] = kv.second;

        sendJson(res, {
            {"simTimeSec", engine_.getSimTimeSec()},
            {"simEpochUtcSec", engine_.getSimEpochUtcSec()},
            {"running", engine_.isRunning()},
            {"speedMultiplier", engine_.getConfig().speedMultiplier},
            {"actualTickHz", engine_.getActualTickHz()},
            {"lastMassDiversion", {
                {"closedAirportCode", md.closedAirportCode},
                {"closureReason", md.closureReason},
                {"groundedPreservedCount", md.groundedPreservedCount},
                {"departingDelayedCount", md.departingDelayedCount},
                {"airborneAffectedCount", md.airborneAffectedCount},
                {"divertedCount", md.divertedCount},
                {"requiresReviewCount", md.requiresReviewCount},
                {"assignedPerAirport", assignedMap},
                {"summary", md.summary}
            }},
            {"overview", {
                {"totalAircraft", stats.totalAircraft},
                {"activeFlights", stats.activeFlights},
                {"scheduledFlights", stats.scheduledFlights},
                {"landedFlights", stats.landedFlights},
                {"arrivals", stats.arrivals},
                {"departures", stats.departures},
                {"holding", stats.holding},
                {"emergencies", stats.emergencies},
                {"diverted", stats.diverted},
                {"requiresReview", stats.requiresReview},
                {"totalInboundAirborne", stats.totalInboundAirborne},
                {"totalOutboundAirborne", stats.totalOutboundAirborne},
                {"totalCompletedArrivals", stats.totalCompletedArrivals},
                {"totalCompletedDepartures", stats.totalCompletedDepartures},
                {"activeConflicts", engine_.getActiveConflicts().size()},
                {"conflictsResolvedTotal", engine_.getConflictsResolvedTotal()},
                {"runwayIncursionsPrevented", engine_.getRunwayIncursionsPrevented()}
            }},
            {"flights", flightsJson},
            {"airports", airportsJson},
            {"sectors", sectorsJson},
            {"weather", weatherJson},
            {"waypoints", waypointsJson},
            {"conflicts", conflictsJson},
            {"alerts", alertsJson}
        });
    });

    // Flights endpoints
    svr.Get("/api/flights", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        json arr = json::array();
        for (const auto& ac : engine_.getAircraft()) arr.push_back(aircraftToJson(ac));
        sendJson(res, {{"count", arr.size()}, {"flights", arr}});
    });

    svr.Get(R"(/api/flights/([A-Za-z0-9_-]+)/diversion-candidates)", [this](const httplib::Request& req, httplib::Response& res) {
        auto list = engine_.evaluateDiversionCandidates(req.matches[1]);
        json arr = json::array();
        for (const auto& c : list) {
            arr.push_back({
                {"airportCode", c.airportCode},
                {"airportName", c.airportName},
                {"distanceKm", c.distanceKm},
                {"estimatedFuelRequiredPct", c.estimatedFuelRequiredPct},
                {"estimatedRemainingFuelPct", c.estimatedRemainingFuelPct},
                {"safetyReservePct", c.safetyReservePct},
                {"airportOperational", c.airportOperational},
                {"availableRunways", c.availableRunways},
                {"notamRestricted", c.notamRestricted},
                {"weatherSeverity", c.weatherSeverity},
                {"feasibleWithReserve", c.feasibleWithReserve},
                {"reachableEmergency", c.reachableEmergency},
                {"isOriginalDestination", c.isOriginalDestination},
                {"selected", c.selected},
                {"statusReason", c.statusReason}
            });
        }
        sendJson(res, {{"aircraftId", req.matches[1].str()}, {"candidates", arr}});
    });

    svr.Get(R"(/api/flights/([A-Za-z0-9_-]+))", [this](const httplib::Request& req, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        const Aircraft* ac = engine_.findAircraftById(req.matches[1]);
        if (!ac) {
            sendJson(res, {{"error", "Flight not found"}}, 404);
            return;
        }
        sendJson(res, aircraftToJson(*ac));
    });

    // Airports & Runways (uses the exact same computeNetworkStatistics() pass as /api/dashboard!)
    svr.Get("/api/airports", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        NetworkStatistics stats = engine_.computeNetworkStatistics();
        json arr = json::array();
        for (const auto& ap : engine_.getAirports()) arr.push_back(airportToJson(ap));
        sendJson(res, {
            {"airports", arr},
            {"overview", {
                {"totalAircraft", stats.totalAircraft},
                {"activeFlights", stats.activeFlights},
                {"scheduledFlights", stats.scheduledFlights},
                {"landedFlights", stats.landedFlights},
                {"arrivals", stats.arrivals},
                {"departures", stats.departures},
                {"holding", stats.holding},
                {"emergencies", stats.emergencies},
                {"diverted", stats.diverted},
                {"requiresReview", stats.requiresReview},
                {"totalInboundAirborne", stats.totalInboundAirborne},
                {"totalOutboundAirborne", stats.totalOutboundAirborne},
                {"totalCompletedArrivals", stats.totalCompletedArrivals},
                {"totalCompletedDepartures", stats.totalCompletedDepartures}
            }}
        });
    });

    svr.Get("/api/runways", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        json arr = json::array();
        for (const auto& ap : engine_.getAirports()) {
            for (const auto& rwy : ap.runways) arr.push_back(runwayToJson(rwy));
        }
        sendJson(res, {{"runways", arr}});
    });

    // Airspace sectors
    svr.Get("/api/airspace/sectors", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        json arr = json::array();
        for (const auto& s : engine_.getSectors()) arr.push_back(sectorToJson(s));
        const auto& lb = engine_.getLastLoadBalanceReport();
        sendJson(res, {
            {"sectors", arr},
            {"lastLoadBalance", {
                {"loadBefore", lb.loadBefore},
                {"loadAfter", lb.loadAfter},
                {"reroutedAircraftCount", lb.reroutedAircraftCount},
                {"reroutedCallsigns", lb.reroutedCallsigns},
                {"summary", lb.summary}
            }}
        });
    });

    // Weather
    svr.Get("/api/weather", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        double nowSim = engine_.getSimTimeSec();
        json arr = json::array();
        for (const auto& w : engine_.getWeatherZones()) arr.push_back(weatherToJson(w, nowSim));
        sendJson(res, {{"weatherZones", arr}, {"simTimeSec", nowSim}, {"simEpochUtcSec", engine_.getSimEpochUtcSec()}, {"simulatedNotice", "All weather cells are educationally simulated."}});
    });

    // NOTAMs
    svr.Get("/api/notams", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        double nowSim = engine_.getSimTimeSec();
        json arr = json::array();
        for (const auto& n : engine_.getNotams()) arr.push_back(notamToJson(n, nowSim));
        sendJson(res, {{"notams", arr}, {"simTimeSec", nowSim}, {"simEpochUtcSec", engine_.getSimEpochUtcSec()}, {"simulatedNotice", "Educational simulated NOTAM feed."}});
    });

    // Emergencies
    svr.Get("/api/emergencies", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        json activeEmerg = json::array();
        for (const auto& ac : engine_.getAircraft()) {
            if (ac.emergency != EmergencyType::NONE) activeEmerg.push_back(aircraftToJson(ac));
        }
        json plans = json::array();
        for (const auto& p : engine_.getEmergencyPlans()) {
            json ranked = json::array();
            for (const auto& c : p.rankedAirports) {
                ranked.push_back({
                    {"airportCode", c.airportCode}, {"airportName", c.airportName},
                    {"distanceKm", c.distanceKm}, {"availableRunways", c.availableRunways},
                    {"maxRunwayLengthM", c.maxRunwayLengthM}, {"weatherSeverity", c.weatherSeverity},
                    {"remainingCapacity", c.remainingCapacity}, {"emergencyServiceLevel", c.emergencyServiceLevel},
                    {"suitabilityScore", c.suitabilityScore}, {"reason", c.reason}
                });
            }
            plans.push_back({
                {"diverted", p.diverted}, {"aircraftId", p.aircraftId}, {"callsign", p.callsign},
                {"emergencyType", emergencyToString(p.emergencyType)},
                {"selectedAirportCode", p.selectedAirportCode}, {"assignedRunwayId", p.assignedRunwayId},
                {"estimatedArrivalMin", p.estimatedArrivalMin}, {"summary", p.summary},
                {"rankedAirports", ranked}
            });
        }
        sendJson(res, {{"activeEmergencies", activeEmerg}, {"responsePlans", plans}});
    });

    // Ground operations & Runway Guard
    svr.Get("/api/ground", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        json vehs = json::array();
        for (const auto& v : engine_.getGroundVehicles()) {
            vehs.push_back({
                {"id", v.id}, {"callsign", v.callsign}, {"type", vehicleTypeToString(v.type)},
                {"airportCode", v.airportCode}, {"currentNode", v.currentNode},
                {"targetNode", v.targetNode}, {"crossingRunwayId", v.crossingRunwayId},
                {"status", v.status}, {"lastClearanceMessage", v.lastClearanceMessage},
                {"assignedTaxiRoute", v.assignedTaxiRoute}
            });
        }
        json decs = json::array();
        for (const auto& d : engine_.getRunwayDecisions()) decs.push_back(clearanceToJson(d));

        json nodes = json::array();
        for (const auto& kv : engine_.getTaxiwayGraph().getNodes()) {
            nodes.push_back({{"id", kv.second.id}, {"name", kv.second.name}, {"position", geoToJson(kv.second.position)}});
        }
        json teams = json::array();
        for (const auto& t : engine_.getEmergencyTeams()) teams.push_back(emergencyTeamToJson(t));

        sendJson(res, {{"vehicles", vehs}, {"emergencyTeams", teams}, {"clearanceDecisions", decs}, {"taxiwayNodes", nodes}});
    });

    // Alerts, Events, Decisions, Replay
    svr.Get("/api/alerts", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        json arr = json::array();
        for (const auto& a : engine_.getAlerts()) {
            arr.push_back({{"id", a.id}, {"type", a.type}, {"severity", a.severity},
                           {"title", a.title}, {"detail", a.detail}, {"simTimeSec", a.simTimeSec}});
        }
        sendJson(res, {{"alerts", arr}});
    });

    svr.Get("/api/events", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        json evs = json::array();
        for (const auto& e : engine_.getEventLogger().getEvents()) {
            evs.push_back({{"id", e.id}, {"simTimeSec", e.simTimeSec}, {"category", e.category},
                           {"severity", e.severity}, {"entity", e.entity}, {"message", e.message}});
        }
        json decs = json::array();
        for (const auto& d : engine_.getDecisionExplainer().getDecisions()) {
            decs.push_back({{"id", d.id}, {"simTimeSec", d.simTimeSec}, {"problemDetected", d.problemDetected},
                            {"affectedEntity", d.affectedEntity}, {"algorithmUsed", d.algorithmUsed},
                            {"decisionTaken", d.decisionTaken}, {"reason", d.reason},
                            {"alternativesConsidered", d.alternativesConsidered}, {"result", d.result}});
        }
        sendJson(res, {{"events", evs}, {"decisions", decs}});
    });

    svr.Get("/api/replay", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        json frames = json::array();
        for (const auto& f : engine_.getEventLogger().getReplayFrames()) {
            json acs = json::array();
            for (const auto& a : f.aircraft) {
                acs.push_back({{"id", a.id}, {"callsign", a.callsign}, {"lat", a.lat}, {"lon", a.lon},
                               {"altitudeFt", a.altitudeFt}, {"speedKts", a.speedKts},
                               {"headingDeg", a.headingDeg}, {"status", a.status}});
            }
            frames.push_back({{"simTimeSec", f.simTimeSec}, {"activeFlights", f.activeFlights},
                              {"conflictCount", f.conflictCount}, {"aircraft", acs}});
        }
        sendJson(res, {{"frames", frames}});
    });

    // Historical Simulation Sessions (SQLite persistence)
    svr.Get("/api/sessions", [this](const httplib::Request&, httplib::Response& res) {
        auto list = engine_.listSessions();
        json arr = json::array();
        for (const auto& s : list) {
            arr.push_back({
                {"sessionId", s.sessionId},
                {"startedAt", s.startedAt},
                {"endedAt", s.endedAt},
                {"status", s.status},
                {"randomSeed", s.randomSeed},
                {"initialAircraft", s.initialAircraft},
                {"simDurationSec", s.simDurationSec},
                {"conflictsResolved", s.conflictsResolved},
                {"incursionsPrevented", s.incursionsPrevented},
                {"totalEvents", s.totalEvents}
            });
        }
        sendJson(res, {{"currentSessionId", engine_.getCurrentSessionId()}, {"sessions", arr}});
    });

    svr.Get(R"(/api/sessions/([A-Za-z0-9_-]+)/events)", [this](const httplib::Request& req, httplib::Response& res) {
        string sid = req.matches[1];
        auto events = engine_.getSessionEvents(sid);
        auto decisions = engine_.getSessionDecisions(sid);
        json evs = json::array();
        for (const auto& e : events) {
            evs.push_back({{"id", e.id}, {"simTimeSec", e.simTimeSec}, {"category", e.category},
                           {"severity", e.severity}, {"entity", e.entity}, {"message", e.message}});
        }
        json decs = json::array();
        for (const auto& d : decisions) {
            decs.push_back({{"id", d.id}, {"simTimeSec", d.simTimeSec}, {"problemDetected", d.problemDetected},
                            {"affectedEntity", d.affectedEntity}, {"algorithmUsed", d.algorithmUsed},
                            {"decisionTaken", d.decisionTaken}, {"reason", d.reason},
                            {"alternativesConsidered", d.alternativesConsidered}, {"result", d.result}});
        }
        sendJson(res, {{"sessionId", sid}, {"events", evs}, {"decisions", decs}});
    });

    svr.Get(R"(/api/sessions/([A-Za-z0-9_-]+)/replay)", [this](const httplib::Request& req, httplib::Response& res) {
        string sid = req.matches[1];
        auto stored = engine_.getSessionReplayFrames(sid);
        json frames = json::array();
        for (const auto& f : stored) {
            json acs = json::array();
            try {
                acs = json::parse(f.aircraftJson);
            } catch (...) {}
            frames.push_back({
                {"frameId", f.frameId},
                {"simTimeSec", f.simTimeSec},
                {"activeFlights", f.activeFlights},
                {"conflictCount", f.conflictCount},
                {"aircraft", acs}
            });
        }
        sendJson(res, {{"sessionId", sid}, {"frames", frames}});
    });

    svr.Delete(R"(/api/sessions/([A-Za-z0-9_-]+))", [this](const httplib::Request& req, httplib::Response& res) {
        string sid = req.matches[1];
        if (sid == engine_.getCurrentSessionId()) {
            sendJson(res, {{"error", "Cannot delete the currently active simulation session."}}, 400);
            return;
        }
        bool ok = engine_.deleteSession(sid);
        if (!ok) {
            sendJson(res, {{"error", "Session not found."}}, 404);
            return;
        }
        sendJson(res, {{"ok", true}, {"deletedSessionId", sid}});
    });

    // Analytics & Before-and-After Optimization
    svr.Get("/api/analytics", [this](const httplib::Request&, httplib::Response& res) {
        lock_guard<recursive_mutex> lock(engine_.getMutex());
        const auto& sc = engine_.getLastScheduleComparison();
        const auto& lb = engine_.getLastLoadBalanceReport();
        const auto& dr = engine_.getLastDelayReport();

        json slots = json::array();
        for (const auto& s : sc.assignedSlots) {
            slots.push_back({
                {"callsign", s.callsign}, {"runwayId", s.runwayId}, {"delaySec", s.delaySec},
                {"isEmergency", s.isEmergency}, {"assignedStartSec", s.assignedStartSec}
            });
        }

        sendJson(res, {
            {"conflictsResolvedTotal", engine_.getConflictsResolvedTotal()},
            {"runwayIncursionsPrevented", engine_.getRunwayIncursionsPrevented()},
            {"runwayScheduling", {
                {"fifoTotalDelaySec", sc.fifoTotalDelaySec},
                {"optimizedTotalDelaySec", sc.optimizedTotalDelaySec},
                {"emergencyWaitReducedSec", sc.emergencyWaitReducedSec},
                {"assignedSlots", slots}
            }},
            {"loadBalancing", {
                {"loadBefore", lb.loadBefore},
                {"loadAfter", lb.loadAfter},
                {"reroutedAircraftCount", lb.reroutedAircraftCount},
                {"summary", lb.summary}
            }},
            {"cascadingDelays", delayReportToJson(dr)}
        });
    });

    // ---------------- POST COMMANDS (with input validation) ----------------

    svr.Post("/api/simulation/start", [this](const httplib::Request&, httplib::Response& res) {
        engine_.start();
        sendJson(res, {{"ok", true}, {"running", true}});
    });

    svr.Post("/api/simulation/pause", [this](const httplib::Request&, httplib::Response& res) {
        engine_.pause();
        sendJson(res, {{"ok", true}, {"running", false}});
    });

    svr.Post("/api/simulation/resume", [this](const httplib::Request&, httplib::Response& res) {
        engine_.resume();
        sendJson(res, {{"ok", true}, {"running", true}});
    });

    svr.Post("/api/simulation/reset", [this](const httplib::Request& req, httplib::Response& res) {
        SimulationConfig cfg = engine_.getConfig();
        if (!req.body.empty()) {
            try {
                auto body = json::parse(req.body);
                if (body.contains("initialAircraftCount")) cfg.initialAircraftCount = clamp(body["initialAircraftCount"].get<int>(), 10, 300);
                if (body.contains("randomSeed")) cfg.randomSeed = body["randomSeed"].get<unsigned int>();
                if (body.contains("speedMultiplier")) cfg.speedMultiplier = clamp(body["speedMultiplier"].get<double>(), 0.25, 10.0);
                if (body.contains("minHorizontalSepKm")) cfg.minHorizontalSepKm = clamp(body["minHorizontalSepKm"].get<double>(), 2.0, 30.0);
                if (body.contains("minVerticalSepFt")) cfg.minVerticalSepFt = clamp(body["minVerticalSepFt"].get<double>(), 500.0, 4000.0);
            } catch (...) {
                sendJson(res, {{"error", "Invalid JSON payload"}}, 400);
                return;
            }
        }
        engine_.reset(cfg);
        sendJson(res, {{"ok", true}, {"seed", cfg.randomSeed}, {"aircraftCount", cfg.initialAircraftCount}});
    });

    svr.Post("/api/simulation/speed", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            if (!body.contains("speedMultiplier")) {
                sendJson(res, {{"error", "Missing speedMultiplier"}}, 400);
                return;
            }
            double spd = body["speedMultiplier"].get<double>();
            engine_.setSpeed(spd);
            sendJson(res, {{"ok", true}, {"speedMultiplier", engine_.getConfig().speedMultiplier}});
        } catch (...) {
            sendJson(res, {{"error", "Invalid JSON"}}, 400);
        }
    });

    svr.Post("/api/simulation/generate-traffic", [this](const httplib::Request& req, httplib::Response& res) {
        int count = 20;
        if (!req.body.empty()) {
            try {
                auto body = json::parse(req.body);
                if (body.contains("count")) count = body["count"].get<int>();
            } catch (...) {
                sendJson(res, {{"error", "Invalid JSON"}}, 400);
                return;
            }
        }
        int total = engine_.generateAdditionalTraffic(count);
        sendJson(res, {{"ok", true}, {"totalAircraft", total}});
    });

    svr.Post(R"(/api/flights/([A-Za-z0-9_-]+)/reroute)", [this](const httplib::Request& req, httplib::Response& res) {
        string algo = "A*";
        string mode = "alternative";
        string targetDestination;
        bool allowAutoFallback = true;
        string adminId = "ATC-ADMIN";
        if (!req.body.empty()) {
            try {
                auto body = json::parse(req.body);
                if (body.contains("algorithm")) algo = body["algorithm"].get<string>();
                if (body.contains("mode")) mode = body["mode"].get<string>();
                if (body.contains("targetDestination")) targetDestination = body["targetDestination"].get<string>();
                if (body.contains("allowAutoFallback")) allowAutoFallback = body["allowAutoFallback"].get<bool>();
                if (body.contains("adminId")) adminId = body["adminId"].get<string>();
            } catch (...) {}
        }
        RerouteResult rr = engine_.rerouteAircraft(req.matches[1], algo, mode, targetDestination, allowAutoFallback, adminId);
        if (!rr.ok) {
            sendJson(res, {
                {"ok", false},
                {"rejected", rr.rejected},
                {"requiresAtcReview", rr.requiresAtcReview},
                {"requestedDestination", rr.requestedDestination},
                {"activeDestination", rr.activeDestination},
                {"rejectionReason", rr.rejectionReason},
                {"error", rr.reason}
            }, rr.httpStatus);
            return;
        }
        json pts = json::array();
        for (const auto& p : rr.newRoutePoints) pts.push_back(geoToJson(p));
        sendJson(res, {
            {"ok", true},
            {"changed", rr.changed},
            {"rejected", rr.rejected},
            {"fallbackApplied", rr.fallbackApplied},
            {"requiresAtcReview", rr.requiresAtcReview},
            {"aircraftId", rr.aircraftId},
            {"callsign", rr.callsign},
            {"algorithm", rr.algorithm},
            {"mode", rr.mode},
            {"routingSource", rr.routingSource},
            {"requestedDestination", rr.requestedDestination},
            {"activeDestination", rr.activeDestination},
            {"rejectionReason", rr.rejectionReason},
            {"previousRoute", rr.previousRoute},
            {"newRoute", rr.newRoute},
            {"newRoutePoints", pts},
            {"previousDistanceKm", rr.previousDistanceKm},
            {"distanceKm", rr.distanceKm},
            {"nodesExpanded", rr.nodesExpanded},
            {"calculationTimeMs", rr.calculationTimeMs},
            {"fuelFeasible", rr.fuelFeasible},
            {"estimatedFuelRequiredPct", rr.estimatedFuelRequiredPct},
            {"estimatedRemainingFuelPct", rr.estimatedRemainingFuelPct},
            {"fuelDiverted", rr.fuelDiverted},
            {"divertedAirportCode", rr.divertedAirportCode},
            {"reason", rr.reason}
        });
    });

    svr.Post(R"(/api/flights/([A-Za-z0-9_-]+)/set-fuel)", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            double fuelPct = body.at("fuelPercent").get<double>();
            bool ok = engine_.setAircraftFuel(req.matches[1], fuelPct);
            if (!ok) { sendJson(res, {{"error", "Aircraft not found"}}, 404); return; }
            sendJson(res, {{"ok", true}, {"aircraftId", req.matches[1].str()}, {"fuelPercent", fuelPct}});
        } catch (...) {
            sendJson(res, {{"error", "Expected fuelPercent"}}, 400);
        }
    });

    svr.Post(R"(/api/flights/([A-Za-z0-9_-]+)/declare-emergency)", [this](const httplib::Request& req, httplib::Response& res) {
        EmergencyType type = EmergencyType::ENGINE_FAILURE;
        string description;
        if (!req.body.empty()) {
            try {
                auto body = json::parse(req.body);
                if (body.contains("type")) type = stringToEmergency(body["type"].get<string>());
                if (body.contains("description")) description = body["description"].get<string>();
            } catch (...) {}
        }
        auto plan = engine_.declareEmergency(req.matches[1], type, description);
        json ranked = json::array();
        for (const auto& c : plan.rankedAirports) {
            ranked.push_back({
                {"airportCode", c.airportCode}, {"airportName", c.airportName},
                {"distanceKm", c.distanceKm}, {"suitabilityScore", c.suitabilityScore},
                {"reason", c.reason}
            });
        }
        sendJson(res, {
            {"ok", plan.diverted},
            {"aircraftId", plan.aircraftId},
            {"callsign", plan.callsign},
            {"emergencyType", emergencyToString(plan.emergencyType)},
            {"priority", plan.priority},
            {"description", plan.description},
            {"selectedAirportCode", plan.selectedAirportCode},
            {"selectedAirportName", plan.selectedAirportName},
            {"assignedRunwayId", plan.assignedRunwayId},
            {"runwayStatus", plan.runwayStatus},
            {"routeDistanceKm", plan.routeDistanceKm},
            {"estimatedArrivalMin", plan.estimatedArrivalMin},
            {"selectionReason", plan.selectionReason},
            {"restrictionsNote", plan.restrictionsNote},
            {"responseStatus", plan.responseStatus},
            {"rankedAirports", ranked},
            {"summary", plan.summary}
        });
    });

    svr.Post("/api/airports/status", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            string code = body.at("airportCode").get<string>();
            bool open = body.at("open").get<bool>();
            string reason = body.value("reason", "");
            bool forceOverride = body.value("forceOverrideProtected", false);
            bool ok = engine_.setAirportOpen(code, open, reason, forceOverride);
            if (!ok) {
                if (!open && code == engine_.getProtectedHubCode() && !forceOverride) {
                    sendJson(res, {{"ok", false}, {"error", "Airport " + code + " is designated PROTECTED_EMERGENCY_HUB and cannot be closed by ordinary closure commands."}}, 409);
                } else {
                    sendJson(res, {{"error", "Airport not found"}}, 404);
                }
                return;
            }
            const auto& md = engine_.getLastMassDiversionReport();
            sendJson(res, {{"ok", true}, {"airportCode", code}, {"open", open}, {"massDiversionSummary", md.summary}});
        } catch (...) {
            sendJson(res, {{"error", "Invalid payload; expected airportCode and open"}}, 400);
        }
    });

    svr.Post("/api/runways/maintenance", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            string rwyId = body.at("runwayId").get<string>();
            bool maint = body.at("underMaintenance").get<bool>();
            bool ok = engine_.setRunwayMaintenance(rwyId, maint);
            if (!ok) {
                sendJson(res, {{"ok", false}, {"error", "Runway not found or protected emergency runway cannot be closed."}}, 409);
                return;
            }
            sendJson(res, {{"ok", true}, {"runwayId", rwyId}, {"underMaintenance", maint}});
        } catch (...) {
            sendJson(res, {{"error", "Invalid payload"}}, 400);
        }
    });

    svr.Post(R"(/api/flights/([A-Za-z0-9_-]+)/propose-emergency-diversion)", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            string proposedDest = body.at("proposedDestination").get<string>();
            string adminId = body.value("adminId", "ATC-ADMIN");
            auto p = engine_.proposeEmergencyDiversion(req.matches[1], proposedDest, adminId);
            auto evalToJson = [](const EmergencyCandidateEval& e) {
                return json{
                    {"airportCode", e.airportCode}, {"airportName", e.airportName},
                    {"feasible", e.feasible}, {"airportOpen", e.airportOpen},
                    {"routeWeatherClear", e.routeWeatherClear}, {"airportWeatherOk", e.airportWeatherOk},
                    {"notamOk", e.notamOk}, {"fuelWithReserve", e.fuelWithReserve},
                    {"fuelReachable", e.fuelReachable}, {"usableRunways", e.usableRunways},
                    {"maxRunwayLengthM", e.maxRunwayLengthM}, {"arffLevel", e.arffLevel},
                    {"distanceKm", e.distanceKm}, {"etaMin", e.etaMin},
                    {"requiredFuelPct", e.requiredFuelPct}, {"remainingFuelPct", e.remainingFuelPct},
                    {"suitabilityScore", e.suitabilityScore}, {"reason", e.reason}
                };
            };
            sendJson(res, {
                {"validRequest", p.validRequest}, {"aircraftId", p.aircraftId},
                {"callsign", p.callsign}, {"emergencyType", p.emergencyType},
                {"decision", p.decision}, {"reason", p.reason},
                {"adminId", p.adminId}, {"simTimeSec", p.simTimeSec},
                {"recommendedFallbackCode", p.recommendedFallbackCode},
                {"currentEval", evalToJson(p.currentEval)},
                {"proposedEval", evalToJson(p.proposedEval)}
            });
        } catch (...) {
            sendJson(res, {{"error", "Expected proposedDestination"}}, 400);
        }
    });

    svr.Post(R"(/api/flights/([A-Za-z0-9_-]+)/authorize-emergency-diversion)", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            string proposedDest = body.at("proposedDestination").get<string>();
            string algo = body.value("algorithm", "A*");
            string adminId = body.value("adminId", "ATC-ADMIN");
            auto rr = engine_.authorizeEmergencyDiversion(req.matches[1], proposedDest, algo, adminId);
            sendJson(res, {
                {"ok", rr.ok}, {"changed", rr.changed}, {"rejected", rr.rejected},
                {"aircraftId", rr.aircraftId}, {"callsign", rr.callsign},
                {"requestedDestination", rr.requestedDestination},
                {"activeDestination", rr.activeDestination},
                {"rejectionReason", rr.rejectionReason},
                {"reason", rr.reason}
            }, rr.httpStatus);
        } catch (...) {
            sendJson(res, {{"error", "Expected proposedDestination"}}, 400);
        }
    });

    svr.Get(R"(/api/flights/([A-Za-z0-9_-]+)/departure-check)", [this](const httplib::Request& req, httplib::Response& res) {
        auto v = engine_.validateDepartureFeasibility(req.matches[1]);
        sendJson(res, {
            {"aircraftId", req.matches[1].str()},
            {"evaluated", v.evaluated},
            {"approved", v.approved},
            {"decision", v.decision},
            {"failedCheck", v.failedCheck},
            {"reason", v.reason},
            {"fuelPass", v.fuelPass},
            {"originAirportPass", v.originAirportPass},
            {"originWeatherPass", v.originWeatherPass},
            {"originNotamPass", v.originNotamPass},
            {"destinationAirportPass", v.destinationAirportPass},
            {"destinationWeatherPass", v.destinationWeatherPass},
            {"destinationNotamPass", v.destinationNotamPass},
            {"routePass", v.routePass},
            {"alternatePass", v.alternatePass},
            {"requiredFuelPct", v.requiredFuelPct},
            {"alternateFuelPct", v.alternateFuelPct},
            {"totalRequiredFuelPct", v.totalRequiredFuelPct},
            {"availableFuelPct", v.availableFuelPct},
            {"selectedAlternateCode", v.selectedAlternateCode},
            {"validatedAtSimTimeSec", v.validatedAtSimTimeSec}
        });
    });

    svr.Post(R"(/api/flights/([A-Za-z0-9_-]+)/hold)", [this](const httplib::Request& req, httplib::Response& res) {
        string fixId;
        string reason = "Arrival sequencing / runway congestion";
        double efcDurationSec = 180.0;
        if (!req.body.empty()) {
            try {
                auto body = json::parse(req.body);
                fixId = body.value("fixId", "");
                reason = body.value("reason", reason);
                efcDurationSec = body.value("efcDurationSec", 180.0);
            } catch (...) {}
        }
        auto result = engine_.assignHolding(req.matches[1], fixId, reason, efcDurationSec);
        sendJson(res, {
            {"approved", result.approved},
            {"recommendDiversion", result.recommendDiversion},
            {"decision", result.audit.decision},
            {"reason", result.audit.reason},
            {"holdingFixId", result.assignment.holdingFixId},
            {"expectedFurtherClearanceSec", result.assignment.expectedFurtherClearanceSec}
        });
    });

    svr.Post(R"(/api/flights/([A-Za-z0-9_-]+)/release-hold)", [this](const httplib::Request& req, httplib::Response& res) {
        bool ok = engine_.releaseHolding(req.matches[1]);
        sendJson(res, {{"ok", ok}});
    });

    svr.Post("/api/weather/toggle", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            bool ok = engine_.toggleWeatherZone(body.at("zoneId").get<string>(), body.at("active").get<bool>());
            if (!ok) { sendJson(res, {{"error", "Weather zone not found"}}, 404); return; }
            sendJson(res, {{"ok", true}});
        } catch (...) {
            sendJson(res, {{"error", "Invalid payload"}}, 400);
        }
    });

    svr.Post("/api/notams", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            Notam n;
            n.category = stringToNotamCategory(body.value("category", "AIRSPACE_RESTRICTION"));
            n.enforcement = stringToEnforcement(body.value("enforcement", "PROHIBITED"));
            n.targetId = body.at("targetId").get<string>();
            n.description = body.at("description").get<string>();
            n.severity = body.value("severity", "HIGH");
            double nowSim = engine_.getSimTimeSec();
            n.issueTimeSec = nowSim;
            n.startTimeSec = body.value("startTimeSec", nowSim);
            n.endTimeSec = n.startTimeSec + body.value("durationSec", 3600.0);
            n.scheduleCycleSec = body.value("scheduleCycleSec", 0.0);
            n.scheduleActiveDurationSec = body.value("scheduleActiveDurationSec", 0.0);
            n.cancelled = !body.value("active", true);
            Notam created = engine_.addNotam(n);
            sendJson(res, {{"ok", true}, {"notam", notamToJson(created, nowSim)}}, 201);
        } catch (...) {
            sendJson(res, {{"error", "Invalid NOTAM payload; targetId and description required"}}, 400);
        }
    });

    svr.Post(R"(/api/notams/([A-Za-z0-9_-]+)/activate)", [this](const httplib::Request& req, httplib::Response& res) {
        bool active = true;
        if (!req.body.empty()) {
            try {
                auto body = json::parse(req.body);
                if (body.contains("active")) active = body["active"].get<bool>();
            } catch (...) {}
        }
        bool ok = engine_.setNotamActive(req.matches[1], active);
        if (!ok) { sendJson(res, {{"error", "NOTAM not found"}}, 404); return; }
        sendJson(res, {{"ok", true}, {"id", req.matches[1].str()}, {"active", active}});
    });

    svr.Post("/api/airspace/balance", [this](const httplib::Request&, httplib::Response& res) {
        auto rep = engine_.runAirspaceLoadBalancer();
        sendJson(res, {
            {"ok", true},
            {"loadBefore", rep.loadBefore},
            {"loadAfter", rep.loadAfter},
            {"reroutedAircraftCount", rep.reroutedAircraftCount},
            {"summary", rep.summary}
        });
    });

    svr.Post("/api/ground/dispatch", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            auto plan = engine_.dispatchGroundVehicle(
                body.at("vehicleId").get<string>(),
                body.at("targetNode").get<string>()
            );
            sendJson(res, {
                {"ok", plan.found},
                {"vehicleId", plan.vehicleId},
                {"taxiwayNodes", plan.taxiwayNodes},
                {"requiresRunwayCrossing", plan.requiresRunwayCrossing},
                {"crossingRunwayId", plan.crossingRunwayId},
                {"crossingDecision", clearanceToJson(plan.crossingDecision)}
            });
        } catch (...) {
            sendJson(res, {{"error", "Invalid payload; vehicleId and targetNode required"}}, 400);
        }
    });

    svr.Post("/api/ground/test-incursion", [this](const httplib::Request&, httplib::Response& res) {
        auto dec = engine_.testRunwayIncursionScenario();
        sendJson(res, {{"ok", true}, {"decision", clearanceToJson(dec)}});
    });

    svr.Post("/api/delays/simulate", [this](const httplib::Request& req, httplib::Response& res) {
        string flightId = "FL-1";
        double delayMin = 45.0;
        if (!req.body.empty()) {
            try {
                auto body = json::parse(req.body);
                if (body.contains("flightId")) flightId = body["flightId"].get<string>();
                if (body.contains("delayMin")) delayMin = clamp(body["delayMin"].get<double>(), 5.0, 180.0);
            } catch (...) {}
        }
        auto rep = engine_.runCascadingDelayScenario(flightId, delayMin);
        sendJson(res, delayReportToJson(rep));
    });

    svr.Post("/api/scenarios/run", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            string scenarioId = body.at("scenarioId").get<string>();
            auto r = engine_.runScenario(scenarioId);
            sendJson(res, {
                {"success", r.success},
                {"scenarioId", r.scenarioId},
                {"title", r.title},
                {"summary", r.summary},
                {"steps", r.steps}
            }, r.success ? 200 : 400);
        } catch (...) {
            sendJson(res, {{"error", "Invalid payload; expected scenarioId (A-G)"}}, 400);
        }
    });

    // DSA Laboratory live algorithm execution endpoints
    svr.Post("/api/dsa/route", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            string origin = body.at("origin").get<string>();
            string dest = body.at("destination").get<string>();

            auto dij = engine_.compareRoute(origin, dest, "Dijkstra");
            auto astar = engine_.compareRoute(origin, dest, "A*");

            auto pack = [](const RouteResult& r) {
                return json{
                    {"found", r.found}, {"algorithm", r.algorithm},
                    {"waypoints", r.waypoints}, {"totalDistanceKm", r.totalDistanceKm},
                    {"totalCost", r.totalCost}, {"estimatedMinutes", r.estimatedMinutes},
                    {"nodesExpanded", r.nodesExpanded}, {"executionTimeMs", r.executionTimeMs},
                    {"note", r.note}
                };
            };
            sendJson(res, {{"dijkstra", pack(dij)}, {"astar", pack(astar)}});
        } catch (...) {
            sendJson(res, {{"error", "Expected origin and destination"}}, 400);
        }
    });

    svr.Post("/api/dsa/traversal", [this](const httplib::Request& req, httplib::Response& res) {
        try {
            auto body = json::parse(req.body);
            string startNode = body.value("startNode", "ISB");
            string algo = body.value("algorithm", "BFS");
            auto t = engine_.runGraphTraversal(startNode, algo);
            sendJson(res, {
                {"algorithm", algo},
                {"startNode", startNode},
                {"visitedOrder", t.visitedOrder},
                {"nodesVisited", t.nodesVisited},
                {"edgesExplored", t.edgesExplored},
                {"executionTimeMs", t.executionTimeMs}
            });
        } catch (...) {
            sendJson(res, {{"error", "Invalid traversal payload"}}, 400);
        }
    });

    cout << "[ATC Nexus] C++17 REST Server listening on http://" << host << ":" << port << endl;
    svr.listen(host, port);
}

} // namespace atc
