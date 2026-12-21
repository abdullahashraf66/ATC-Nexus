#pragma once

#include "models/aircraft.h"
#include "models/types.h"
#include <string>
#include <vector>

namespace atc {

struct SeparationThresholds {
    double minHorizontalSepKm = 9.26; // 5 nautical miles
    double minVerticalSepFt = 1000.0; // 1,000 feet
    double lookaheadSec = 300.0;      // 5-minute prediction horizon
};

struct ConflictInfo {
    std::string conflictId;
    std::string aircraftAId;
    std::string aircraftACallsign;
    std::string aircraftBId;
    std::string aircraftBCallsign;

    double currentHorizontalKm = 0.0;
    double currentVerticalFt = 0.0;
    double cpaHorizontalKm = 0.0;
    double cpaVerticalFt = 0.0;
    double tcpaSec = 0.0;

    ConflictSeverity severity = ConflictSeverity::NONE;
    std::string description;
};

class CollisionDetector {
public:
    static ConflictInfo checkPairConflict(
        const Aircraft& a,
        const Aircraft& b,
        const SeparationThresholds& thresholds = SeparationThresholds{}
    );

    static std::vector<ConflictInfo> detectConflicts(
        const std::vector<Aircraft>& fleet,
        const SeparationThresholds& thresholds = SeparationThresholds{}
    );

    static std::vector<GeoPoint> predictTrajectory(
        const Aircraft& ac,
        double durationSec,
        int steps = 5
    );
};

} // namespace atc
