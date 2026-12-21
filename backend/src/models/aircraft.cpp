#include "models/aircraft.h"
#include <algorithm>
#include <cmath>

using namespace std;

namespace atc {

double degreesToRadians(double deg) {
    return deg * PI / 180.0;
}

double radiansToDegrees(double rad) {
    return rad * 180.0 / PI;
}

// Great-circle distance using Haversine formula (in kilometers)
double distanceKm(const GeoPoint& a, const GeoPoint& b) {
    double dLat = degreesToRadians(b.lat - a.lat);
    double dLon = degreesToRadians(b.lon - a.lon);
    double lat1 = degreesToRadians(a.lat);
    double lat2 = degreesToRadians(b.lat);

    double sinLat = sin(dLat / 2.0);
    double sinLon = sin(dLon / 2.0);
    double h = sinLat * sinLat + cos(lat1) * cos(lat2) * sinLon * sinLon;
    double c = 2.0 * atan2(sqrt(h), sqrt(max(0.0, 1.0 - h)));
    return EARTH_RADIUS_KM * c;
}

// Initial compass bearing in degrees [0, 360) from point 'from' to point 'to'
double bearingDegrees(const GeoPoint& from, const GeoPoint& to) {
    double lat1 = degreesToRadians(from.lat);
    double lat2 = degreesToRadians(to.lat);
    double dLon = degreesToRadians(to.lon - from.lon);

    double y = sin(dLon) * cos(lat2);
    double x = cos(lat1) * sin(lat2) - sin(lat1) * cos(lat2) * cos(dLon);
    double brng = radiansToDegrees(atan2(y, x));
    return fmod(brng + 360.0, 360.0);
}

// Move a geographic point along a bearing by distKm
GeoPoint movePointKm(const GeoPoint& start, double bearingDeg, double distKm) {
    double radBearing = degreesToRadians(bearingDeg);
    double dLat = (distKm * cos(radBearing)) / 111.32;
    double cosLat = max(0.1, cos(degreesToRadians(start.lat)));
    double dLon = (distKm * sin(radBearing)) / (111.32 * cosLat);
    return {start.lat + dLat, start.lon + dLon};
}

string statusToString(AircraftStatus status) {
    switch (status) {
        case AircraftStatus::SCHEDULED:  return "SCHEDULED";
        case AircraftStatus::TAXIING:    return "TAXIING";
        case AircraftStatus::TAKEOFF:    return "TAKEOFF";
        case AircraftStatus::CLIMBING:   return "CLIMBING";
        case AircraftStatus::EN_ROUTE:   return "EN_ROUTE";
        case AircraftStatus::DESCENDING: return "DESCENDING";
        case AircraftStatus::APPROACH:   return "APPROACH";
        case AircraftStatus::HOLDING:    return "HOLDING";
        case AircraftStatus::LANDING:    return "LANDING";
        case AircraftStatus::LANDED:     return "LANDED";
        case AircraftStatus::EMERGENCY:  return "EMERGENCY";
        case AircraftStatus::DIVERTED:   return "DIVERTED";
        case AircraftStatus::CANCELLED:  return "CANCELLED";
    }
    return "UNKNOWN";
}

string emergencyToString(EmergencyType type) {
    switch (type) {
        case EmergencyType::NONE:                  return "NONE";
        case EmergencyType::ENGINE_FAILURE:        return "ENGINE_FAILURE";
        case EmergencyType::LOW_FUEL:              return "LOW_FUEL";
        case EmergencyType::MEDICAL:               return "MEDICAL";
        case EmergencyType::FIRE_SMOKE:            return "FIRE_SMOKE";
        case EmergencyType::CABIN_PRESSURE:        return "CABIN_PRESSURE";
        case EmergencyType::COMMUNICATION_FAILURE: return "COMMUNICATION_FAILURE";
        case EmergencyType::ELECTRICAL_FAILURE:    return "ELECTRICAL_FAILURE";
        case EmergencyType::FORCED_LANDING:        return "FORCED_LANDING";
        case EmergencyType::GENERAL_EMERGENCY:     return "GENERAL_EMERGENCY";
        case EmergencyType::CABIN_EMERGENCY:       return "CABIN_EMERGENCY";
        case EmergencyType::HYDRAULIC_FAILURE:     return "HYDRAULIC_FAILURE";
    }
    return "NONE";
}

EmergencyType stringToEmergency(const string& s) {
    if (s == "ENGINE_FAILURE") return EmergencyType::ENGINE_FAILURE;
    if (s == "LOW_FUEL") return EmergencyType::LOW_FUEL;
    if (s == "MEDICAL") return EmergencyType::MEDICAL;
    if (s == "FIRE_SMOKE") return EmergencyType::FIRE_SMOKE;
    if (s == "CABIN_PRESSURE") return EmergencyType::CABIN_PRESSURE;
    if (s == "COMMUNICATION_FAILURE") return EmergencyType::COMMUNICATION_FAILURE;
    if (s == "ELECTRICAL_FAILURE") return EmergencyType::ELECTRICAL_FAILURE;
    if (s == "FORCED_LANDING") return EmergencyType::FORCED_LANDING;
    if (s == "GENERAL_EMERGENCY") return EmergencyType::GENERAL_EMERGENCY;
    if (s == "CABIN_EMERGENCY") return EmergencyType::CABIN_EMERGENCY;
    if (s == "HYDRAULIC_FAILURE") return EmergencyType::HYDRAULIC_FAILURE;
    return EmergencyType::GENERAL_EMERGENCY;
}

string weatherToString(WeatherType type) {
    switch (type) {
        case WeatherType::CLEAR:          return "CLEAR";
        case WeatherType::THUNDERSTORM:   return "THUNDERSTORM";
        case WeatherType::HEAVY_RAIN:     return "HEAVY_RAIN";
        case WeatherType::FOG:            return "FOG";
        case WeatherType::LOW_VISIBILITY: return "LOW_VISIBILITY";
        case WeatherType::STRONG_WINDS:   return "STRONG_WINDS";
        case WeatherType::TURBULENCE:     return "TURBULENCE";
    }
    return "CLEAR";
}

WeatherType stringToWeather(const string& s) {
    if (s == "THUNDERSTORM") return WeatherType::THUNDERSTORM;
    if (s == "HEAVY_RAIN") return WeatherType::HEAVY_RAIN;
    if (s == "FOG") return WeatherType::FOG;
    if (s == "LOW_VISIBILITY") return WeatherType::LOW_VISIBILITY;
    if (s == "STRONG_WINDS") return WeatherType::STRONG_WINDS;
    if (s == "TURBULENCE") return WeatherType::TURBULENCE;
    return WeatherType::CLEAR;
}

string notamCategoryToString(NotamCategory cat) {
    switch (cat) {
        case NotamCategory::RUNWAY_CLOSURE:            return "RUNWAY_CLOSURE";
        case NotamCategory::TAXIWAY_CLOSURE:           return "TAXIWAY_CLOSURE";
        case NotamCategory::AIRSPACE_RESTRICTION:      return "AIRSPACE_RESTRICTION";
        case NotamCategory::NAVAID_UNAVAILABLE:        return "NAVAID_UNAVAILABLE";
        case NotamCategory::AIRPORT_FACILITY:          return "AIRPORT_FACILITY";
        case NotamCategory::TEMPORARY_RESTRICTED_AREA: return "TEMPORARY_RESTRICTED_AREA";
        case NotamCategory::RUNWAY_MAINTENANCE:        return "RUNWAY_MAINTENANCE";
        case NotamCategory::TIME_LIMITED_RESTRICTION:  return "TIME_LIMITED_RESTRICTION";
    }
    return "AIRSPACE_RESTRICTION";
}

NotamCategory stringToNotamCategory(const string& s) {
    if (s == "RUNWAY_CLOSURE") return NotamCategory::RUNWAY_CLOSURE;
    if (s == "TAXIWAY_CLOSURE") return NotamCategory::TAXIWAY_CLOSURE;
    if (s == "NAVAID_UNAVAILABLE") return NotamCategory::NAVAID_UNAVAILABLE;
    if (s == "AIRPORT_FACILITY") return NotamCategory::AIRPORT_FACILITY;
    if (s == "TEMPORARY_RESTRICTED_AREA") return NotamCategory::TEMPORARY_RESTRICTED_AREA;
    if (s == "RUNWAY_MAINTENANCE") return NotamCategory::RUNWAY_MAINTENANCE;
    if (s == "TIME_LIMITED_RESTRICTION") return NotamCategory::TIME_LIMITED_RESTRICTION;
    return NotamCategory::AIRSPACE_RESTRICTION;
}

string severityToString(ConflictSeverity sev) {
    switch (sev) {
        case ConflictSeverity::NONE:     return "NONE";
        case ConflictSeverity::ADVISORY: return "ADVISORY";
        case ConflictSeverity::WARNING:  return "WARNING";
        case ConflictSeverity::CRITICAL: return "CRITICAL";
    }
    return "NONE";
}

string runwayActivityToString(RunwayActivityType act) {
    switch (act) {
        case RunwayActivityType::AIRCRAFT_LANDING:       return "AIRCRAFT_LANDING";
        case RunwayActivityType::AIRCRAFT_TAKEOFF:       return "AIRCRAFT_TAKEOFF";
        case RunwayActivityType::AIRCRAFT_TAXI_CROSSING: return "AIRCRAFT_TAXI_CROSSING";
        case RunwayActivityType::GROUND_VEHICLE:         return "GROUND_VEHICLE";
        case RunwayActivityType::FIRE_BRIGADE:           return "FIRE_BRIGADE";
        case RunwayActivityType::EMERGENCY_VEHICLE:      return "EMERGENCY_VEHICLE";
        case RunwayActivityType::MAINTENANCE:            return "MAINTENANCE";
    }
    return "GROUND_VEHICLE";
}

string vehicleTypeToString(VehicleType type) {
    switch (type) {
        case VehicleType::FIRE_BRIGADE:     return "FIRE_BRIGADE";
        case VehicleType::AMBULANCE:        return "AMBULANCE";
        case VehicleType::FUEL_TRUCK:       return "FUEL_TRUCK";
        case VehicleType::FOLLOW_ME:        return "FOLLOW_ME";
        case VehicleType::MAINTENANCE_CREW: return "MAINTENANCE_CREW";
    }
    return "GROUND_VEHICLE";
}

bool Aircraft::isAirborne() const {
    return status == AircraftStatus::TAKEOFF ||
           status == AircraftStatus::CLIMBING ||
           status == AircraftStatus::EN_ROUTE ||
           status == AircraftStatus::DESCENDING ||
           status == AircraftStatus::APPROACH ||
           status == AircraftStatus::HOLDING ||
           status == AircraftStatus::LANDING ||
           status == AircraftStatus::EMERGENCY ||
           status == AircraftStatus::DIVERTED;
}

// Explicit state machine validating legal aircraft lifecycle transitions
bool Aircraft::canTransitionTo(AircraftStatus nextStatus) const {
    if (status == nextStatus) return true;
    if (nextStatus == AircraftStatus::EMERGENCY && isAirborne()) return true;
    if (nextStatus == AircraftStatus::DIVERTED && isAirborne()) return true;

    switch (status) {
        case AircraftStatus::SCHEDULED:
            return nextStatus == AircraftStatus::TAXIING || nextStatus == AircraftStatus::CANCELLED;
        case AircraftStatus::TAXIING:
            return nextStatus == AircraftStatus::TAKEOFF || nextStatus == AircraftStatus::CANCELLED;
        case AircraftStatus::TAKEOFF:
            return nextStatus == AircraftStatus::CLIMBING;
        case AircraftStatus::CLIMBING:
            return nextStatus == AircraftStatus::EN_ROUTE || nextStatus == AircraftStatus::HOLDING;
        case AircraftStatus::EN_ROUTE:
            return nextStatus == AircraftStatus::DESCENDING || nextStatus == AircraftStatus::HOLDING;
        case AircraftStatus::DESCENDING:
            return nextStatus == AircraftStatus::APPROACH || nextStatus == AircraftStatus::HOLDING;
        case AircraftStatus::HOLDING:
            return nextStatus == AircraftStatus::APPROACH || nextStatus == AircraftStatus::DESCENDING ||
                   nextStatus == AircraftStatus::EN_ROUTE;
        case AircraftStatus::APPROACH:
            return nextStatus == AircraftStatus::LANDING || nextStatus == AircraftStatus::HOLDING;
        case AircraftStatus::LANDING:
            return nextStatus == AircraftStatus::LANDED;
        case AircraftStatus::EMERGENCY:
            return nextStatus == AircraftStatus::DIVERTED || nextStatus == AircraftStatus::APPROACH ||
                   nextStatus == AircraftStatus::LANDING;
        case AircraftStatus::DIVERTED:
            return nextStatus == AircraftStatus::APPROACH || nextStatus == AircraftStatus::DESCENDING ||
                   nextStatus == AircraftStatus::EN_ROUTE;
        case AircraftStatus::LANDED:
        case AircraftStatus::CANCELLED:
            return false;
    }
    return false;
}

bool Aircraft::transitionTo(AircraftStatus nextStatus) {
    if (!canTransitionTo(nextStatus)) {
        return false;
    }
    status = nextStatus;
    return true;
}

void Aircraft::updateFlightLevel() {
    flightLevel = static_cast<int>(round(altitudeFt / 100.0));
}

void Aircraft::addTimelineEntry(double simTimeSec, const string& message) {
    int totalSec = static_cast<int>(simTimeSec);
    int mm = (totalSec / 60) % 60;
    int ss = totalSec % 60;
    string stamp = "T+" + to_string(mm) + "m" + (ss < 10 ? "0" : "") + to_string(ss) + "s";
    timeline.push_back(stamp + " — " + message);
    if (timeline.size() > 30) {
        timeline.erase(timeline.begin());
    }
}

// Simple explainable fuel formula: fuelRequired = (remainingDistanceKm / 100) * fuelBurnRatePer100Km
void Aircraft::updateFuelMetrics() {
    double remKm = 0.0;
    if (!routePoints.empty() && currentWaypointIndex < routePoints.size()) {
        remKm += distanceKm(position, routePoints[currentWaypointIndex]);
        for (size_t i = currentWaypointIndex; i + 1 < routePoints.size(); ++i) {
            remKm += distanceKm(routePoints[i], routePoints[i + 1]);
        }
    }
    activeRouteDistanceKm = remKm;
    estimatedFuelRequiredPct = (remKm / 100.0) * fuelBurnRatePer100Km;
    estimatedRemainingFuelPct = fuelPercent - estimatedFuelRequiredPct;
    routeFuelFeasible = (estimatedRemainingFuelPct >= safetyReservePercent);

    if (refuellingRemainingSec > 0.0) {
        fuelStatus = "Refuelling";
    } else if (fuelStatus == "Ready to Resume") {
        // Keep until takeoff clears it
    } else if (emergency == EmergencyType::LOW_FUEL) {
        fuelStatus = "Fuel Emergency";
    } else if (!routeFuelFeasible || fuelPercent <= safetyReservePercent) {
        fuelStatus = "Critical Fuel";
    } else if (estimatedRemainingFuelPct < safetyReservePercent + 10.0 || fuelPercent < 30.0) {
        fuelStatus = "Low Fuel";
    } else {
        fuelStatus = "Sufficient";
    }
}

} // namespace atc
