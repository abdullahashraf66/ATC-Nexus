#include "managers/event_logger.h"

using namespace std;

namespace atc {

void EventLogger::log(
    double simTimeSec,
    const string& category,
    const string& severity,
    const string& entity,
    const string& message
) {
    EventEntry entry;
    entry.id = "EVT-" + to_string(nextEventId_++);
    entry.simTimeSec = simTimeSec;
    entry.category = category;
    entry.severity = severity;
    entry.entity = entity;
    entry.message = message;

    events_.push_back(entry);
    if (events_.size() > 500) {
        events_.erase(events_.begin());
    }
}

void EventLogger::recordSnapshot(
    double simTimeSec,
    const vector<Aircraft>& fleet,
    int conflictCount
) {
    ReplayFrame frame;
    frame.simTimeSec = simTimeSec;
    frame.conflictCount = conflictCount;

    int active = 0;
    for (const auto& ac : fleet) {
        if (ac.isAirborne()) {
            active++;
            AircraftSnapshot snap;
            snap.id = ac.id;
            snap.callsign = ac.callsign;
            snap.lat = ac.position.lat;
            snap.lon = ac.position.lon;
            snap.altitudeFt = ac.altitudeFt;
            snap.speedKts = ac.speedKts;
            snap.headingDeg = ac.headingDeg;
            snap.status = statusToString(ac.status);
            frame.aircraft.push_back(snap);
        }
    }
    frame.activeFlights = active;
    frames_.push_back(frame);

    // Keep most recent 60 snapshots for Black Box replay
    if (frames_.size() > 60) {
        frames_.erase(frames_.begin());
    }
}

void EventLogger::clear() {
    events_.clear();
    frames_.clear();
    nextEventId_ = 1;
}

} // namespace atc
