#pragma once

#include "models/aircraft.h"
#include "models/airport.h"
#include "models/weather.h"
#include <string>
#include <vector>

namespace atc {

struct DiversionCandidate {
    std::string airportCode;
    std::string airportName;
    double distanceKm = 0.0;
    int availableRunways = 0;
    int maxRunwayLengthM = 0;
    double weatherSeverity = 0.0;
    int remainingCapacity = 0;
    int emergencyServiceLevel = 0;
    double suitabilityScore = 0.0; // Higher is better
    std::string reason;
};

struct EmergencyResponsePlan {
    bool diverted = false;
    std::string aircraftId;
    std::string callsign;
    EmergencyType emergencyType = EmergencyType::NONE;
    std::string priority = "HIGH"; // CRITICAL, HIGH, MEDIUM
    std::string description;
    std::string selectedAirportCode;
    std::string selectedAirportName;
    std::string assignedRunwayId;
    std::string runwayStatus;
    double routeDistanceKm = 0.0;
    double estimatedArrivalMin = 0.0;
    std::string selectionReason;
    std::string restrictionsNote;
    std::string responseStatus;
    std::vector<DiversionCandidate> rankedAirports;
    std::string summary;
};

class EmergencyManager {
public:
    static std::string getPriorityForEmergency(EmergencyType type);

    static std::vector<DiversionCandidate> rankDiversionAirports(
        const Aircraft& ac,
        const std::vector<Airport>& airports,
        const std::vector<WeatherZone>& weatherZones
    );

    static EmergencyResponsePlan handleEmergency(
        Aircraft& ac,
        EmergencyType type,
        std::vector<Airport>& airports,
        const std::vector<WeatherZone>& weatherZones,
        double currentSimTimeSec,
        const std::string& description = ""
    );
};

} // namespace atc
