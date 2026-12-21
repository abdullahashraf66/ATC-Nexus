#pragma once

#include "models/types.h"
#include <cmath>
#include <string>

namespace atc {

// Configurable NOTAM enforcement categories (easy to inspect and modify in demos)
enum class NotamEnforcement {
    PROHIBITED, // Hard no-entry: blocks routes, runways, and airport operations
    AVOID,      // Severe hazard (e.g. thunderstorm): avoid on new routes & evacuate if inside
    CAUTION     // Advisory (e.g. heavy rain): entry permitted with configurable cost penalty
};

// ICAO Annex 15 inspired NOTAM lifecycle states
enum class NotamLifecycleStatus {
    DRAFT,
    PUBLISHED,
    SCHEDULED,
    ACTIVE,
    EXPIRED,
    CANCELLED,
    REPLACED
};

constexpr double NOTAM_CAUTION_COST_PENALTY = 0.60;
constexpr double NOTAM_AVOID_COST_PENALTY = 5.00;

inline std::string enforcementToString(NotamEnforcement e) {
    switch (e) {
        case NotamEnforcement::PROHIBITED: return "PROHIBITED";
        case NotamEnforcement::AVOID:      return "AVOID";
        case NotamEnforcement::CAUTION:    return "CAUTION";
    }
    return "CAUTION";
}

inline NotamEnforcement stringToEnforcement(const std::string& s) {
    if (s == "PROHIBITED") return NotamEnforcement::PROHIBITED;
    if (s == "AVOID") return NotamEnforcement::AVOID;
    return NotamEnforcement::CAUTION;
}

inline std::string notamLifecycleToString(NotamLifecycleStatus s) {
    switch (s) {
        case NotamLifecycleStatus::DRAFT:     return "DRAFT";
        case NotamLifecycleStatus::PUBLISHED: return "PUBLISHED";
        case NotamLifecycleStatus::SCHEDULED: return "SCHEDULED";
        case NotamLifecycleStatus::ACTIVE:    return "ACTIVE";
        case NotamLifecycleStatus::EXPIRED:   return "EXPIRED";
        case NotamLifecycleStatus::CANCELLED: return "CANCELLED";
        case NotamLifecycleStatus::REPLACED:  return "REPLACED";
    }
    return "ACTIVE";
}

struct Notam {
    std::string id;
    NotamCategory category = NotamCategory::AIRSPACE_RESTRICTION;
    NotamEnforcement enforcement = NotamEnforcement::PROHIBITED;
    std::string targetId;       // Airport code, Runway ID, Sector ID, or Waypoint ID
    std::string description;
    double startTimeSec = 0.0;  // Effective start time (sim seconds from UTC epoch)
    double endTimeSec = 3600.0; // Effective end time (never silently infinite)
    std::string severity = "HIGH"; // LOW, MEDIUM, HIGH, CRITICAL
    bool active = true;

    // Extended ICAO Annex 15 time-based & lifecycle fields
    std::string issuer = "PCAA-AIS (SIMULATED)";
    double issueTimeSec = 0.0;
    bool draft = false;
    bool cancelled = false;
    bool replaced = false;
    std::string replacesNotamId;
    std::string replacedByNotamId;

    // Optional scheduled intermittent activity period (e.g., active 300s every 600s cycle)
    double scheduleCycleSec = 0.0;          // 0 = continuous during [start, end)
    double scheduleActiveDurationSec = 0.0; // Active duration inside each cycle
    NotamLifecycleStatus lifecycleStatus = NotamLifecycleStatus::ACTIVE;

    // Evaluates whether NOTAM is currently in force at currentSimTimeSec
    bool isEffectiveAt(double currentSimTimeSec) const {
        if (draft || cancelled || replaced) return false;
        if (endTimeSec <= startTimeSec) return false;
        if (currentSimTimeSec < startTimeSec || currentSimTimeSec >= endTimeSec) return false;
        if (scheduleCycleSec > 0.0 && scheduleActiveDurationSec > 0.0) {
            double elapsed = currentSimTimeSec - startTimeSec;
            double phase = std::fmod(elapsed, scheduleCycleSec);
            if (phase >= scheduleActiveDurationSec) return false; // Temporarily inactive period
        }
        return true;
    }

    // Updates lifecycleStatus and 'active' flag; returns true if effective active state changed
    bool updateLifecycle(double currentSimTimeSec) {
        bool wasActive = active;
        if (draft) {
            lifecycleStatus = NotamLifecycleStatus::DRAFT;
            active = false;
        } else if (cancelled) {
            lifecycleStatus = NotamLifecycleStatus::CANCELLED;
            active = false;
        } else if (replaced) {
            lifecycleStatus = NotamLifecycleStatus::REPLACED;
            active = false;
        } else if (endTimeSec <= startTimeSec || currentSimTimeSec >= endTimeSec) {
            lifecycleStatus = NotamLifecycleStatus::EXPIRED;
            active = false;
        } else if (currentSimTimeSec < startTimeSec) {
            lifecycleStatus = (issueTimeSec <= currentSimTimeSec)
                ? NotamLifecycleStatus::SCHEDULED
                : NotamLifecycleStatus::PUBLISHED;
            active = false;
        } else {
            if (scheduleCycleSec > 0.0 && scheduleActiveDurationSec > 0.0) {
                double elapsed = currentSimTimeSec - startTimeSec;
                double phase = std::fmod(elapsed, scheduleCycleSec);
                if (phase >= scheduleActiveDurationSec) {
                    lifecycleStatus = NotamLifecycleStatus::SCHEDULED; // Temporarily inactive between windows
                    active = false;
                } else {
                    lifecycleStatus = NotamLifecycleStatus::ACTIVE;
                    active = true;
                }
            } else {
                lifecycleStatus = NotamLifecycleStatus::ACTIVE;
                active = true;
            }
        }
        return wasActive != active;
    }

    double timeRemainingSec(double currentSimTimeSec) const {
        if (cancelled || replaced || draft || currentSimTimeSec >= endTimeSec) return 0.0;
        if (currentSimTimeSec < startTimeSec) return endTimeSec - startTimeSec;
        return endTimeSec - currentSimTimeSec;
    }
};

} // namespace atc
