#include "models/runway.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

using namespace std;

namespace atc {

double Runway::computeCrosswindKts(double windSpeedKts, double windDirDeg) const {
    double angleDiffRad = degreesToRadians(windDirDeg - headingDeg);
    return abs(windSpeedKts * sin(angleDiffRad));
}

void Runway::evaluateWeatherSuitability(double windSpeedKts, double windDirDeg, double visibilityKm) {
    currentCrosswindKts = computeCrosswindKts(windSpeedKts, windDirDeg);
    currentVisibilityKm = visibilityKm;
    weatherRestricted = false;
    weatherRestrictionReason.clear();

    if (currentCrosswindKts > maxCrosswindKts) {
        weatherRestricted = true;
        ostringstream oss;
        oss << fixed << setprecision(1)
            << "Crosswind " << currentCrosswindKts << " kts exceeds runway limit (" << maxCrosswindKts << " kts)";
        weatherRestrictionReason = oss.str();
    } else if (visibilityKm < minVisibilityKm) {
        weatherRestricted = true;
        ostringstream oss;
        oss << fixed << setprecision(1)
            << "Visibility " << visibilityKm << " km below runway minimum (" << minVisibilityKm << " km)";
        weatherRestrictionReason = oss.str();
    }
}

string Runway::runwayStatus() const {
    if (!available || closedByNotam) return "CLOSED";
    if (underMaintenance) return "UNDER_MAINTENANCE";
    if (weatherRestricted) return "RESTRICTED";
    return "AVAILABLE";
}

bool Runway::isOperational() const {
    return available && !underMaintenance && !closedByNotam && !weatherRestricted;
}

void Runway::pruneExpiredOccupancies(double currentSimTimeSec) {
    occupancies.erase(
        remove_if(occupancies.begin(), occupancies.end(),
            [currentSimTimeSec](const RunwayOccupancy& occ) {
                return !occ.active || occ.endTimeSec < currentSimTimeSec - 60.0;
            }),
        occupancies.end()
    );
}

} // namespace atc
