#pragma once

#include "models/types.h"
#include <string>
#include <vector>

namespace atc {

struct RunwayOccupancy {
    std::string occupancyId;
    std::string actorId;
    std::string actorLabel;
    RunwayActivityType activity = RunwayActivityType::AIRCRAFT_LANDING;
    double startTimeSec = 0.0;
    double endTimeSec = 0.0;
    bool active = true;
};

struct Runway {
    std::string id;           // e.g., "ISB-28L"
    std::string airportCode;  // e.g., "ISB"
    std::string name;         // e.g., "28L"
    int lengthMeters = 3600;
    double headingDeg = 280.0;
    bool available = true;
    bool underMaintenance = false;
    bool closedByNotam = false;
    bool isProtectedEmergencyRunway = false; // Protected fallback runway on PROTECTED_EMERGENCY_HUB
    double maintenanceEndSec = 0.0;

    // Configurable weather/wind limits per runway (educational defaults)
    double maxCrosswindKts = 25.0;
    double minVisibilityKm = 1.5;
    double currentCrosswindKts = 0.0;
    double currentVisibilityKm = 10.0;
    bool weatherRestricted = false;
    std::string weatherRestrictionReason;

    std::vector<RunwayOccupancy> occupancies;

    double computeCrosswindKts(double windSpeedKts, double windDirDeg) const;
    void evaluateWeatherSuitability(double windSpeedKts, double windDirDeg, double visibilityKm);
    std::string runwayStatus() const; // AVAILABLE, RESTRICTED, UNDER_MAINTENANCE, CLOSED
    bool isOperational() const;
    void pruneExpiredOccupancies(double currentSimTimeSec);
};

} // namespace atc
