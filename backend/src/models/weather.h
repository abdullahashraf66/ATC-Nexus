#pragma once

#include "models/types.h"
#include <string>

namespace atc {

enum class WeatherLifecycleStatus {
    SCHEDULED,
    ACTIVE,
    EXPIRED,
    CANCELLED,
    UPDATED
};

inline std::string weatherLifecycleToString(WeatherLifecycleStatus s) {
    switch (s) {
        case WeatherLifecycleStatus::SCHEDULED: return "SCHEDULED";
        case WeatherLifecycleStatus::ACTIVE:    return "ACTIVE";
        case WeatherLifecycleStatus::EXPIRED:   return "EXPIRED";
        case WeatherLifecycleStatus::CANCELLED: return "CANCELLED";
        case WeatherLifecycleStatus::UPDATED:   return "UPDATED";
    }
    return "ACTIVE";
}

struct WeatherZone {
    std::string id;
    std::string name;
    WeatherType type = WeatherType::CLEAR;
    GeoPoint center;
    double radiusKm = 50.0;

    double severity = 0.5;       // 0.0 to 1.0 (0.85+ is prohibited for routing)
    double windSpeedKts = 15.0;
    double windDirectionDeg = 270.0;
    double visibilityKm = 10.0;
    double temperatureC = 22.0;

    std::string nearestAirportCode;
    bool active = true;

    // Time-based validity (canonical simulation seconds anchored to UTC session epoch)
    double issueTimeSec = 0.0;
    double startTimeSec = 0.0;
    double endTimeSec = 3600.0;     // Default 1 hour validity (never silently permanent)
    double lastUpdatedSec = 0.0;
    std::string classification = "FORECAST";          // OBSERVATION or FORECAST
    std::string dataSource = "SIMULATED_FORECAST";    // Explicit simulated label
    std::string operationalEffect;                    // e.g. "Avoid convective cell; crosswind advisory"
    bool cancelled = false;
    WeatherLifecycleStatus lifecycleStatus = WeatherLifecycleStatus::ACTIVE;

    // Strict time-range check: active iff not cancelled, valid range, and start <= t < end
    bool isValidAt(double currentSimTimeSec) const {
        if (cancelled || type == WeatherType::CLEAR) return false;
        if (endTimeSec <= startTimeSec) return false; // Reject invalid/missing ranges
        return currentSimTimeSec >= startTimeSec && currentSimTimeSec < endTimeSec;
    }

    // Updates lifecycleStatus and 'active' flag from canonical simulation time
    // Returns true if effective active state changed
    bool updateLifecycle(double currentSimTimeSec) {
        bool wasActive = active;
        if (cancelled) {
            lifecycleStatus = WeatherLifecycleStatus::CANCELLED;
            active = false;
        } else if (endTimeSec <= startTimeSec) {
            lifecycleStatus = WeatherLifecycleStatus::EXPIRED;
            active = false;
        } else if (currentSimTimeSec < startTimeSec) {
            lifecycleStatus = WeatherLifecycleStatus::SCHEDULED;
            active = false;
        } else if (currentSimTimeSec >= endTimeSec) {
            lifecycleStatus = WeatherLifecycleStatus::EXPIRED;
            active = false;
        } else {
            lifecycleStatus = (lastUpdatedSec > issueTimeSec && lastUpdatedSec > 0.0)
                ? WeatherLifecycleStatus::UPDATED
                : WeatherLifecycleStatus::ACTIVE;
            active = true;
        }
        return wasActive != active;
    }

    double timeRemainingSec(double currentSimTimeSec) const {
        if (!active || currentSimTimeSec >= endTimeSec) return 0.0;
        return endTimeSec - currentSimTimeSec;
    }

    // Clear weather restriction classification based on severity (separate from operationalEffect):
    // >= 0.85 -> PROHIBITED, >= 0.55 -> AVOID, < 0.55 -> CAUTION
    std::string enforcementCategory() const {
        if (!active || type == WeatherType::CLEAR) return "CLEAR";
        if (severity >= 0.85) return "PROHIBITED";
        if (severity >= 0.55 || type == WeatherType::THUNDERSTORM) return "AVOID";
        return "CAUTION";
    }
};

} // namespace atc
