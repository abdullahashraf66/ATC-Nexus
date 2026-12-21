#include "algorithms/collision_detection.h"
#include <algorithm>
#include <cmath>
#include <sstream>

using namespace std;

namespace atc {

namespace {

// Convert lat/lon offset relative to a reference point into flat local km (x = east, y = north)
void toLocalKm(const GeoPoint& origin, const GeoPoint& pt, double& outX, double& outY) {
    outY = (pt.lat - origin.lat) * 111.32;
    double cosLat = max(0.1, cos(degreesToRadians(origin.lat)));
    outX = (pt.lon - origin.lon) * 111.32 * cosLat;
}

// Velocity vector in km/sec from speed (knots) and compass heading (degrees)
void velocityKmPerSec(double speedKts, double headingDeg, double& vx, double& vy) {
    double speedKmSec = (speedKts * 1.852) / 3600.0;
    double rad = degreesToRadians(headingDeg);
    vx = speedKmSec * sin(rad);
    vy = speedKmSec * cos(rad);
}

} // namespace

// Computes Closest Point of Approach (CPA) and Time to CPA (TCPA) for two aircraft
ConflictInfo CollisionDetector::checkPairConflict(
    const Aircraft& a,
    const Aircraft& b,
    const SeparationThresholds& thresholds
) {
    ConflictInfo info;
    info.aircraftAId = a.id;
    info.aircraftACallsign = a.callsign;
    info.aircraftBId = b.id;
    info.aircraftBCallsign = b.callsign;

    if (!a.isAirborne() || !b.isAirborne()) {
        return info;
    }

    // Current separation
    double curHorizKm = distanceKm(a.position, b.position);
    double curVertFt = fabs(a.altitudeFt - b.altitudeFt);
    info.currentHorizontalKm = curHorizKm;
    info.currentVerticalFt = curVertFt;

    // Quick coarse filter: aircraft more than 250 km apart cannot conflict within 5 minutes
    if (curHorizKm > 250.0) {
        return info;
    }

    // Relative position and velocity in local Cartesian km
    double bx = 0.0, by = 0.0;
    toLocalKm(a.position, b.position, bx, by);

    double vax = 0.0, vay = 0.0;
    double vbx = 0.0, vby = 0.0;
    velocityKmPerSec(a.speedKts, a.headingDeg, vax, vay);
    velocityKmPerSec(b.speedKts, b.headingDeg, vbx, vby);

    double dvx = vbx - vax;
    double dvy = vby - vay;
    double dvSq = dvx * dvx + dvy * dvy;

    double tcpa = 0.0;
    if (dvSq > 1e-10) {
        tcpa = -(bx * dvx + by * dvy) / dvSq;
        tcpa = clamp(tcpa, 0.0, thresholds.lookaheadSec);
    }

    double cpaDx = bx + dvx * tcpa;
    double cpaDy = by + dvy * tcpa;
    double cpaHorizKm = sqrt(cpaDx * cpaDx + cpaDy * cpaDy);

    // Estimate vertical separation at CPA (assume smooth climb/descent at 1500 fpm toward target)
    auto predictAlt = [](const Aircraft& ac, double dtSec) {
        double diff = ac.targetAltitudeFt - ac.altitudeFt;
        double maxChange = (1500.0 / 60.0) * dtSec;
        if (fabs(diff) <= maxChange) return ac.targetAltitudeFt;
        return ac.altitudeFt + (diff > 0 ? maxChange : -maxChange);
    };
    double cpaVertFt = fabs(predictAlt(a, tcpa) - predictAlt(b, tcpa));

    info.tcpaSec = tcpa;
    info.cpaHorizontalKm = cpaHorizKm;
    info.cpaVerticalFt = cpaVertFt;

    bool currentViolation = (curHorizKm < thresholds.minHorizontalSepKm) &&
                            (curVertFt < thresholds.minVerticalSepFt);
    bool cpaViolation = (cpaHorizKm < thresholds.minHorizontalSepKm) &&
                        (cpaVertFt < thresholds.minVerticalSepFt);
    bool warningZone = (cpaHorizKm < thresholds.minHorizontalSepKm * 1.6) &&
                       (cpaVertFt < thresholds.minVerticalSepFt * 1.2);

    if (currentViolation || (cpaViolation && tcpa <= 120.0)) {
        info.severity = ConflictSeverity::CRITICAL;
    } else if (cpaViolation) {
        info.severity = ConflictSeverity::WARNING;
    } else if (warningZone && tcpa <= 180.0) {
        info.severity = ConflictSeverity::ADVISORY;
    }

    if (info.severity != ConflictSeverity::NONE) {
        info.conflictId = "CNF-" + a.callsign + "-" + b.callsign;
        ostringstream oss;
        oss << a.callsign << " & " << b.callsign
            << " - CPA " << static_cast<int>(round(cpaHorizKm * 10.0)) / 10.0
            << " km in " << static_cast<int>(round(tcpa)) << "s";
        info.description = oss.str();
    }

    return info;
}

vector<ConflictInfo> CollisionDetector::detectConflicts(
    const vector<Aircraft>& fleet,
    const SeparationThresholds& thresholds
) {
    vector<ConflictInfo> conflicts;
    for (size_t i = 0; i < fleet.size(); ++i) {
        if (!fleet[i].isAirborne()) continue;
        for (size_t j = i + 1; j < fleet.size(); ++j) {
            if (!fleet[j].isAirborne()) continue;
            ConflictInfo c = checkPairConflict(fleet[i], fleet[j], thresholds);
            if (c.severity == ConflictSeverity::CRITICAL ||
                c.severity == ConflictSeverity::WARNING) {
                conflicts.push_back(c);
            }
        }
    }
    return conflicts;
}

vector<GeoPoint> CollisionDetector::predictTrajectory(
    const Aircraft& ac,
    double durationSec,
    int steps
) {
    vector<GeoPoint> pts;
    pts.push_back(ac.position);
    double speedKmSec = (ac.speedKts * 1.852) / 3600.0;
    double stepSec = durationSec / max(1, steps);
    GeoPoint curr = ac.position;
    for (int i = 0; i < steps; ++i) {
        curr = movePointKm(curr, ac.headingDeg, speedKmSec * stepSec);
        pts.push_back(curr);
    }
    return pts;
}

} // namespace atc
