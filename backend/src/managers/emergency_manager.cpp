#include "managers/emergency_manager.h"
#include "algorithms/runway_scheduler.h"
#include "managers/weather_manager.h"
#include <algorithm>
#include <sstream>

using namespace std;

namespace atc {

string EmergencyManager::getPriorityForEmergency(EmergencyType type) {
    switch (type) {
        case EmergencyType::FIRE_SMOKE:
        case EmergencyType::ENGINE_FAILURE:
        case EmergencyType::LOW_FUEL:
        case EmergencyType::FORCED_LANDING:
            return "CRITICAL";
        case EmergencyType::MEDICAL:
        case EmergencyType::CABIN_PRESSURE:
        case EmergencyType::ELECTRICAL_FAILURE:
        case EmergencyType::HYDRAULIC_FAILURE:
        case EmergencyType::CABIN_EMERGENCY:
        case EmergencyType::GENERAL_EMERGENCY:
            return "HIGH";
        case EmergencyType::COMMUNICATION_FAILURE:
            return "MEDIUM";
        case EmergencyType::NONE:
            return "NONE";
    }
    return "HIGH";
}

// Scores and sorts all open, runway-compatible airports using type-specific emergency rules
vector<DiversionCandidate> EmergencyManager::rankDiversionAirports(
    const Aircraft& ac,
    const vector<Airport>& airports,
    const vector<WeatherZone>& weatherZones
) {
    vector<DiversionCandidate> candidates;

    for (const auto& ap : airports) {
        if (!ap.isOperational()) continue;
        int availRunways = ap.availableRunwayCount();
        if (availRunways <= 0) continue;

        DiversionCandidate cand;
        cand.airportCode = ap.code;
        cand.airportName = ap.name;
        cand.distanceKm = distanceKm(ac.position, ap.position);
        cand.availableRunways = availRunways;
        cand.maxRunwayLengthM = ap.maxAvailableRunwayLength();
        cand.weatherSeverity = WeatherManager::getAirportWeatherSeverity(ap.position, weatherZones);
        cand.remainingCapacity = max(0, ap.capacity - ap.activeInboundCount);
        cand.emergencyServiceLevel = ap.emergencyServiceLevel;

        // Base multi-factor suitability score
        double score = 100.0;
        score -= (cand.distanceKm * 0.08);
        score -= (cand.weatherSeverity * 35.0);
        score += min(15.0, cand.availableRunways * 5.0);
        score += (cand.maxRunwayLengthM >= 3200 ? 12.0 : (cand.maxRunwayLengthM >= 2500 ? 6.0 : -15.0));
        score += (cand.emergencyServiceLevel * 1.8);
        score += min(10.0, cand.remainingCapacity * 0.8);

        // Emergency-specific explainable rules:
        if (ac.emergency == EmergencyType::LOW_FUEL || ac.emergency == EmergencyType::FORCED_LANDING) {
            // Strongly prioritize closest usable runway; avoid route extensions
            score -= (cand.distanceKm * 0.12);
        } else if (ac.emergency == EmergencyType::FIRE_SMOKE) {
            // Urgent landing + maximum ARFF fire-fighting readiness
            score -= (cand.distanceKm * 0.10);
            score += (cand.emergencyServiceLevel * 2.5);
        } else if (ac.emergency == EmergencyType::MEDICAL) {
            // Prioritize major hubs with top medical/emergency ground facilities (ARFF >= 9)
            score += (cand.emergencyServiceLevel >= 9 ? 18.0 : 0.0);
            score += (ap.capacity >= 28 ? 8.0 : 0.0);
        } else if (ac.emergency == EmergencyType::ENGINE_FAILURE ||
                   ac.emergency == EmergencyType::HYDRAULIC_FAILURE ||
                   ac.emergency == EmergencyType::ELECTRICAL_FAILURE) {
            // Prefer long runways and clear weather for degraded-systems landing
            if (cand.maxRunwayLengthM >= 3500) score += 12.0;
            score -= (cand.weatherSeverity * 15.0);
        } else if (ac.emergency == EmergencyType::CABIN_PRESSURE) {
            // Prioritize closest suitable airport for rapid descent & landing
            score -= (cand.distanceKm * 0.09);
        }

        cand.suitabilityScore = score;
        ostringstream oss;
        oss << static_cast<int>(cand.distanceKm) << " km, "
            << cand.availableRunways << " usable rwy (" << cand.maxRunwayLengthM << "m), "
            << "ARFF-" << cand.emergencyServiceLevel
            << ", wx " << static_cast<int>(cand.weatherSeverity * 100) << "%";
        cand.reason = oss.str();

        candidates.push_back(cand);
    }

    sort(candidates.begin(), candidates.end(),
        [](const DiversionCandidate& a, const DiversionCandidate& b) {
            return a.suitabilityScore > b.suitabilityScore;
        });

    return candidates;
}

EmergencyResponsePlan EmergencyManager::handleEmergency(
    Aircraft& ac,
    EmergencyType type,
    vector<Airport>& airports,
    const vector<WeatherZone>& weatherZones,
    double currentSimTimeSec,
    const string& description
) {
    EmergencyResponsePlan plan;
    plan.aircraftId = ac.id;
    plan.callsign = ac.callsign;
    plan.emergencyType = type;
    plan.priority = getPriorityForEmergency(type);
    plan.description = description;

    ac.emergency = type;
    ac.emergencyPriority = plan.priority;
    ac.emergencyDescription = description;
    ac.transitionTo(AircraftStatus::EMERGENCY);

    // Cabin pressure emergency triggers immediate emergency descent to 10,000 ft
    if (type == EmergencyType::CABIN_PRESSURE && ac.altitudeFt > 10000.0) {
        ac.targetAltitudeFt = 10000.0;
    }

    plan.rankedAirports = rankDiversionAirports(ac, airports, weatherZones);
    if (plan.rankedAirports.empty()) {
        plan.diverted = false;
        plan.responseStatus = "NO_FEASIBLE_AIRPORT";
        plan.restrictionsNote = "All airports in the network are currently closed or have zero operational runways.";
        plan.summary = "WARNING: No feasible diversion airport available for " + ac.callsign +
                       ". All airports are closed or under full runway maintenance.";
        ac.emergencyDiversionReason = plan.summary;
        return plan;
    }

    const DiversionCandidate& best = plan.rankedAirports.front();
    plan.selectedAirportCode = best.airportCode;
    plan.selectedAirportName = best.airportName;
    plan.routeDistanceKm = best.distanceKm;
    double speedKmh = max(260.0, ac.speedKts * 1.852);
    plan.estimatedArrivalMin = (best.distanceKm / speedKmh) * 60.0;

    // Preserve previous route before overwriting with emergency diversion route
    if (!ac.routePoints.empty()) {
        ac.previousRouteWaypoints = ac.routeWaypoints;
        ac.previousRoutePoints = ac.routePoints;
    }

    for (auto& ap : airports) {
        if (ap.code == best.airportCode) {
            RunwaySlotRequest req;
            req.aircraftId = ac.id;
            req.callsign = ac.callsign;
            req.isArrival = true;
            req.isEmergency = true;
            req.priorityScore = (plan.priority == "CRITICAL") ? 120 : 100;
            req.requestedTimeSec = currentSimTimeSec + (plan.estimatedArrivalMin * 60.0);
            req.occupancyDurationSec = 90.0;

            ScheduledRunwaySlot slot = RunwayScheduler::assignRunway(ap, req);
            plan.assignedRunwayId = slot.runwayId;
            plan.runwayStatus = ap.operationalStatus() + " (" + to_string(ap.availableRunwayCount()) +
                                "/" + to_string(ap.runways.size()) + " runways usable)";
            plan.restrictionsNote = best.weatherSeverity >= 0.4
                ? "Active weather near destination (" + to_string(static_cast<int>(best.weatherSeverity * 100)) + "% severity); priority ILS/ARFF alerted."
                : "No airspace or runway restrictions blocking emergency approach.";

            string protocolNote = (type == EmergencyType::FORCED_LANDING)
                ? "FORCED LANDING PROTOCOL ACTIVE"
                : (type == EmergencyType::FIRE_SMOKE)
                ? "URGENT LANDING + ARFF FIRE RESPONSE DISPATCHED"
                : (type == EmergencyType::MEDICAL)
                ? "PRIORITY MEDICAL HUB DIVERSION"
                : (type == EmergencyType::CABIN_PRESSURE)
                ? "EMERGENCY DESCENT TO FL100 + DIVERSION"
                : "PRIORITY EMERGENCY DIVERSION";

            plan.responseStatus = protocolNote;
            plan.selectionReason = "Ranked #1 of " + to_string(plan.rankedAirports.size()) +
                                   " operational airports (score " + to_string(static_cast<int>(best.suitabilityScore)) +
                                   ": " + best.reason + ").";

            ac.assignedRunwayId = slot.runwayId;
            ac.scheduledSlotTimeSec = slot.assignedStartSec;
            if (ac.originalDestination.empty()) ac.originalDestination = ac.destination;
            ac.destination = ap.code;
            ac.emergencyDiversionDestination = ap.code;
            ac.currentDiversionDecision = "EMERGENCY_DIVERT_" + ap.code;
            ac.routeWaypoints = {"POS", ap.code};
            ac.routePoints = {ac.position, ap.position};
            ac.currentWaypointIndex = 1;
            ac.headingDeg = bearingDegrees(ac.position, ap.position);
            ac.emergencyDiversionReason = plan.selectionReason;
            // Keep status as EMERGENCY so radar unmistakably renders the emergency state & red route
            ac.status = AircraftStatus::EMERGENCY;
            plan.diverted = true;
            break;
        }
    }

    ostringstream oss;
    oss << "[" << plan.priority << "] " << emergencyToString(type) << " for " << ac.callsign
        << " -> Diverted to " << plan.selectedAirportCode << " (" << plan.selectedAirportName
        << ", RWY " << plan.assignedRunwayId << ", " << static_cast<int>(plan.routeDistanceKm)
        << " km, ETA " << static_cast<int>(plan.estimatedArrivalMin) << " min). " << plan.selectionReason;
    plan.summary = oss.str();
    return plan;
}

} // namespace atc
