#pragma once

#include "models/runway.h"
#include "models/types.h"
#include <queue>
#include <string>
#include <vector>

namespace atc {

struct Airport {
    std::string code;     // e.g., "ISB"
    std::string name;     // e.g., "Islamabad International Airport"
    std::string city;
    GeoPoint position;

    int capacity = 25;
    int emergencyServiceLevel = 9; // ARFF category 1-10
    bool open = true;              // Effective operational state (derived via isOperational())
    bool manuallyClosed = false;   // Explicitly closed by an operator
    bool isProtectedEmergencyHub = false; // Simulator safety-net fallback hub (PROTECTED_EMERGENCY_HUB)
    std::string protectedEmergencyRunwayId;
    std::string closureReason;

    std::vector<Runway> runways;
    std::queue<std::string> arrivalQueue;
    std::queue<std::string> departureQueue;

    // Live traffic statistics (authoritatively refreshed by SimulationEngine::refreshNetworkStatistics)
    int totalArrivals = 0;          // Cumulative completed landings at this airport
    int totalDepartures = 0;        // Cumulative completed take-offs from this airport
    int activeInboundCount = 0;     // Live airborne aircraft currently destined for this airport
    int activeOutboundCount = 0;    // Live airborne aircraft that departed from this airport
    int scheduledOutboundCount = 0; // Grounded SCHEDULED/TAXIING aircraft awaiting departure from this airport

    int availableRunwayCount() const;
    int maxAvailableRunwayLength() const;

    // Core availability rule: operational iff at least one usable runway AND not manually closed
    bool isOperational() const;
    std::string operationalStatus() const;
    std::string unavailabilityReason() const;
};

} // namespace atc
