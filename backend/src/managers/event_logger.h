#pragma once

#include "models/aircraft.h"
#include <string>
#include <vector>

namespace atc {

struct EventEntry {
    std::string id;
    double simTimeSec = 0.0;
    std::string category; // CONFLICT, RUNWAY, NOTAM, WEATHER, EMERGENCY, SECTOR, SCENARIO, SYSTEM
    std::string severity; // INFO, WARNING, CRITICAL
    std::string entity;
    std::string message;
};

struct AircraftSnapshot {
    std::string id;
    std::string callsign;
    double lat = 0.0;
    double lon = 0.0;
    double altitudeFt = 0.0;
    double speedKts = 0.0;
    double headingDeg = 0.0;
    std::string status;
};

struct ReplayFrame {
    double simTimeSec = 0.0;
    int activeFlights = 0;
    int conflictCount = 0;
    std::vector<AircraftSnapshot> aircraft;
};

class EventLogger {
public:
    void log(
        double simTimeSec,
        const std::string& category,
        const std::string& severity,
        const std::string& entity,
        const std::string& message
    );

    void recordSnapshot(
        double simTimeSec,
        const std::vector<Aircraft>& fleet,
        int conflictCount
    );

    const std::vector<EventEntry>& getEvents() const { return events_; }
    const std::vector<ReplayFrame>& getReplayFrames() const { return frames_; }
    void clear();

private:
    std::vector<EventEntry> events_;
    std::vector<ReplayFrame> frames_;
    int nextEventId_ = 1;
};

} // namespace atc
