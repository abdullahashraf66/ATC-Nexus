#include "models/airport.h"
#include <algorithm>

using namespace std;

namespace atc {

int Airport::availableRunwayCount() const {
    int count = 0;
    for (const auto& rwy : runways) {
        if (rwy.isOperational()) {
            count++;
        }
    }
    return count;
}

int Airport::maxAvailableRunwayLength() const {
    int maxLen = 0;
    for (const auto& rwy : runways) {
        if (rwy.isOperational() && rwy.lengthMeters > maxLen) {
            maxLen = rwy.lengthMeters;
        }
    }
    return maxLen;
}

// Airport operational = at least one usable runway AND not manually closed
bool Airport::isOperational() const {
    return !manuallyClosed && availableRunwayCount() > 0;
}

string Airport::operationalStatus() const {
    if (manuallyClosed) {
        return "CLOSED_MANUAL";
    }
    int usable = availableRunwayCount();
    if (usable <= 0) {
        // Distinguish weather-restricted runways from hard closed/maintenance runways
        bool anyOpenButWeatherRestricted = false;
        for (const auto& rwy : runways) {
            if (rwy.available && !rwy.underMaintenance && !rwy.closedByNotam && rwy.weatherRestricted) {
                anyOpenButWeatherRestricted = true;
                break;
            }
        }
        return anyOpenButWeatherRestricted ? "RESTRICTED" : "CLOSED_NO_RUNWAYS";
    }
    if (usable < static_cast<int>(runways.size())) {
        return "PARTIALLY_OPERATIONAL";
    }
    return "OPERATIONAL";
}

string Airport::unavailabilityReason() const {
    if (manuallyClosed) {
        return closureReason.empty() ? "Manually closed by ATC operator" : closureReason;
    }
    if (availableRunwayCount() <= 0) {
        for (const auto& rwy : runways) {
            if (rwy.weatherRestricted && !rwy.weatherRestrictionReason.empty()) {
                return "All runways weather-restricted (" + rwy.weatherRestrictionReason + ")";
            }
        }
        return "No operational runways (all runways under maintenance or closed by NOTAM)";
    }
    return "";
}

} // namespace atc
