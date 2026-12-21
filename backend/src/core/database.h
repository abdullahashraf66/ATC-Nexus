#pragma once

#include "managers/decision_explainer.h"
#include "managers/event_logger.h"
#include <string>
#include <vector>

struct sqlite3;

namespace atc {

struct SimulationSession {
    std::string sessionId;
    std::string startedAt;
    std::string endedAt;
    std::string status = "ACTIVE"; // ACTIVE or COMPLETED
    unsigned int randomSeed = 42;
    int initialAircraft = 120;
    double simDurationSec = 0.0;
    int conflictsResolved = 0;
    int incursionsPrevented = 0;
    int totalEvents = 0;
};

struct StoredReplayFrame {
    int frameId = 0;
    std::string sessionId;
    double simTimeSec = 0.0;
    int activeFlights = 0;
    int conflictCount = 0;
    std::string aircraftJson;
};

class Database {
public:
    Database() = default;
    ~Database();

    bool open(const std::string& dbPath);
    void close();
    bool isOpen() const { return db_ != nullptr; }
    const std::string& getDbPath() const { return dbPath_; }

    // Session lifecycle
    bool createSession(const SimulationSession& session);
    bool updateSessionSummary(
        const std::string& sessionId,
        double simDurationSec,
        int conflictsResolved,
        int incursionsPrevented,
        int totalEvents,
        const std::string& status,
        const std::string& endedAt = ""
    );
    std::vector<SimulationSession> listSessions() const;
    bool deleteSession(const std::string& sessionId);

    // Session-scoped persistence
    void saveEvent(const std::string& sessionId, const EventEntry& entry);
    void saveDecision(const std::string& sessionId, const DecisionRecord& rec);
    void saveReplayFrame(const std::string& sessionId, const ReplayFrame& frame, const std::string& aircraftJson);

    // Session-scoped queries
    std::vector<EventEntry> getSessionEvents(const std::string& sessionId) const;
    std::vector<DecisionRecord> getSessionDecisions(const std::string& sessionId) const;
    std::vector<StoredReplayFrame> getSessionReplayFrames(const std::string& sessionId) const;

    int countPersistedEvents() const;

private:
    sqlite3* db_ = nullptr;
    std::string dbPath_;
    void initializeSchema();
};

} // namespace atc
