#pragma once

#include <cmath>
#include <string>

namespace atc {

constexpr double PI = 3.14159265358979323846;
constexpr double EARTH_RADIUS_KM = 6371.0;

struct GeoPoint {
    double lat = 0.0;
    double lon = 0.0;
};

enum class AircraftStatus {
    SCHEDULED,
    TAXIING,
    TAKEOFF,
    CLIMBING,
    EN_ROUTE,
    DESCENDING,
    APPROACH,
    HOLDING,
    LANDING,
    LANDED,
    EMERGENCY,
    DIVERTED,
    CANCELLED
};

enum class EmergencyType {
    NONE,
    ENGINE_FAILURE,
    LOW_FUEL,
    MEDICAL,
    FIRE_SMOKE,
    CABIN_PRESSURE,
    COMMUNICATION_FAILURE,
    ELECTRICAL_FAILURE,
    FORCED_LANDING,
    GENERAL_EMERGENCY,
    CABIN_EMERGENCY,
    HYDRAULIC_FAILURE
};

enum class WeatherType {
    CLEAR,
    THUNDERSTORM,
    HEAVY_RAIN,
    FOG,
    LOW_VISIBILITY,
    STRONG_WINDS,
    TURBULENCE
};

enum class NotamCategory {
    RUNWAY_CLOSURE,
    TAXIWAY_CLOSURE,
    AIRSPACE_RESTRICTION,
    NAVAID_UNAVAILABLE,
    AIRPORT_FACILITY,
    TEMPORARY_RESTRICTED_AREA,
    RUNWAY_MAINTENANCE,
    TIME_LIMITED_RESTRICTION
};

enum class ConflictSeverity {
    NONE,
    ADVISORY,
    WARNING,
    CRITICAL
};

enum class RunwayActivityType {
    AIRCRAFT_LANDING,
    AIRCRAFT_TAKEOFF,
    AIRCRAFT_TAXI_CROSSING,
    GROUND_VEHICLE,
    FIRE_BRIGADE,
    EMERGENCY_VEHICLE,
    MAINTENANCE
};

enum class VehicleType {
    FIRE_BRIGADE,
    AMBULANCE,
    FUEL_TRUCK,
    FOLLOW_ME,
    MAINTENANCE_CREW
};

// Geographic utility functions (implemented in src/models/aircraft.cpp)
double degreesToRadians(double deg);
double radiansToDegrees(double rad);
double distanceKm(const GeoPoint& a, const GeoPoint& b);
double bearingDegrees(const GeoPoint& from, const GeoPoint& to);
GeoPoint movePointKm(const GeoPoint& start, double bearingDeg, double distKm);

// Enum-to-string helpers
std::string statusToString(AircraftStatus status);
std::string emergencyToString(EmergencyType type);
EmergencyType stringToEmergency(const std::string& s);
std::string weatherToString(WeatherType type);
WeatherType stringToWeather(const std::string& s);
std::string notamCategoryToString(NotamCategory cat);
NotamCategory stringToNotamCategory(const std::string& s);
std::string severityToString(ConflictSeverity sev);
std::string runwayActivityToString(RunwayActivityType act);
std::string vehicleTypeToString(VehicleType type);

} // namespace atc
