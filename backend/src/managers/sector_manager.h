#pragma once

#include "models/aircraft.h"
#include "models/sector.h"
#include <string>
#include <vector>

namespace atc {

struct HandoffEvent {
    std::string aircraftId;
    std::string callsign;
    std::string fromSectorId;
    std::string toSectorId;
    double simTimeSec = 0.0;
};

class SectorManager {
public:
    static std::vector<HandoffEvent> updateAircraftSectors(
        std::vector<Sector>& sectors,
        std::vector<Aircraft>& fleet,
        double currentSimTimeSec
    );

    static std::vector<std::string> getOverloadedSectorIds(
        const std::vector<Sector>& sectors
    );
};

} // namespace atc
