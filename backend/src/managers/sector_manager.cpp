#include "managers/sector_manager.h"

using namespace std;

namespace atc {

// Assigns each airborne aircraft to its containing geographic sector and records handoffs
vector<HandoffEvent> SectorManager::updateAircraftSectors(
    vector<Sector>& sectors,
    vector<Aircraft>& fleet,
    double currentSimTimeSec
) {
    vector<HandoffEvent> handoffs;

    for (auto& sec : sectors) {
        sec.currentAircraftCount = 0;
        sec.incomingCount = 0;
        sec.outgoingCount = 0;
        sec.aircraftIds.clear();
    }

    for (auto& ac : fleet) {
        if (!ac.isAirborne()) continue;

        string matchedSectorId = ac.currentSectorId;
        for (auto& sec : sectors) {
            if (sec.containsPoint(ac.position)) {
                matchedSectorId = sec.id;
                sec.currentAircraftCount++;
                sec.aircraftIds.push_back(ac.id);
                break;
            }
        }

        if (!matchedSectorId.empty() && matchedSectorId != ac.currentSectorId) {
            HandoffEvent ev;
            ev.aircraftId = ac.id;
            ev.callsign = ac.callsign;
            ev.fromSectorId = ac.currentSectorId;
            ev.toSectorId = matchedSectorId;
            ev.simTimeSec = currentSimTimeSec;
            handoffs.push_back(ev);

            for (auto& sec : sectors) {
                if (sec.id == ev.fromSectorId) sec.outgoingCount++;
                if (sec.id == ev.toSectorId) sec.incomingCount++;
            }
            ac.currentSectorId = matchedSectorId;
        }
    }

    return handoffs;
}

vector<string> SectorManager::getOverloadedSectorIds(
    const vector<Sector>& sectors
) {
    vector<string> overloaded;
    for (const auto& sec : sectors) {
        if (sec.currentAircraftCount > sec.capacity) {
            overloaded.push_back(sec.id);
        }
    }
    return overloaded;
}

} // namespace atc
