#include "core/database.h"
#include <sqlite3.h>
#include <filesystem>
#include <iostream>

using namespace std;

namespace atc {

namespace {

string columnText(sqlite3_stmt* stmt, int col) {
    const unsigned char* raw = sqlite3_column_text(stmt, col);
    return raw ? reinterpret_cast<const char*>(raw) : "";
}

} // namespace

Database::~Database() {
    close();
}

bool Database::open(const string& dbPath) {
    if (dbPath.empty()) return false;
    try {
        std::filesystem::path p(dbPath);
        if (p.has_parent_path()) {
            std::filesystem::create_directories(p.parent_path());
        }
    } catch (...) {
        // Continue and let sqlite3_open report any path issue
    }

    if (sqlite3_open(dbPath.c_str(), &db_) != SQLITE_OK) {
        cerr << "[Database] Could not open SQLite DB at " << dbPath << "\n";
        db_ = nullptr;
        return false;
    }
    dbPath_ = dbPath;
    sqlite3_exec(db_, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "PRAGMA journal_mode = WAL;", nullptr, nullptr, nullptr);
    initializeSchema();
    return true;
}

void Database::close() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

void Database::initializeSchema() {
    if (!db_) return;
    const char* sql =
        "CREATE TABLE IF NOT EXISTS sessions ("
        "  session_id TEXT PRIMARY KEY,"
        "  started_at TEXT,"
        "  ended_at TEXT,"
        "  status TEXT,"
        "  random_seed INTEGER,"
        "  initial_aircraft INTEGER,"
        "  sim_duration_sec REAL,"
        "  conflicts_resolved INTEGER,"
        "  incursions_prevented INTEGER,"
        "  total_events INTEGER"
        ");"
        "CREATE TABLE IF NOT EXISTS events ("
        "  id TEXT PRIMARY KEY,"
        "  session_id TEXT,"
        "  sim_time REAL,"
        "  category TEXT,"
        "  severity TEXT,"
        "  entity TEXT,"
        "  message TEXT,"
        "  FOREIGN KEY(session_id) REFERENCES sessions(session_id) ON DELETE CASCADE"
        ");"
        "CREATE TABLE IF NOT EXISTS decisions ("
        "  id TEXT PRIMARY KEY,"
        "  session_id TEXT,"
        "  sim_time REAL,"
        "  problem TEXT,"
        "  entity TEXT,"
        "  algorithm TEXT,"
        "  decision TEXT,"
        "  reason TEXT,"
        "  alternatives TEXT,"
        "  result TEXT,"
        "  FOREIGN KEY(session_id) REFERENCES sessions(session_id) ON DELETE CASCADE"
        ");"
        "CREATE TABLE IF NOT EXISTS replay_frames ("
        "  frame_id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  session_id TEXT,"
        "  sim_time REAL,"
        "  active_flights INTEGER,"
        "  conflict_count INTEGER,"
        "  aircraft_json TEXT,"
        "  FOREIGN KEY(session_id) REFERENCES sessions(session_id) ON DELETE CASCADE"
        ");"
        "CREATE TABLE IF NOT EXISTS weather_events ("
        "  id TEXT,"
        "  session_id TEXT,"
        "  name TEXT,"
        "  weather_type TEXT,"
        "  severity REAL,"
        "  start_time_sec REAL,"
        "  end_time_sec REAL,"
        "  lifecycle_status TEXT,"
        "  data_source TEXT,"
        "  PRIMARY KEY(id, session_id),"
        "  FOREIGN KEY(session_id) REFERENCES sessions(session_id) ON DELETE CASCADE"
        ");"
        "CREATE TABLE IF NOT EXISTS notam_records ("
        "  id TEXT,"
        "  session_id TEXT,"
        "  target_id TEXT,"
        "  enforcement TEXT,"
        "  description TEXT,"
        "  start_time_sec REAL,"
        "  end_time_sec REAL,"
        "  lifecycle_status TEXT,"
        "  issuer TEXT,"
        "  PRIMARY KEY(id, session_id),"
        "  FOREIGN KEY(session_id) REFERENCES sessions(session_id) ON DELETE CASCADE"
        ");";
    sqlite3_exec(db_, sql, nullptr, nullptr, nullptr);

    // Safe forward-migration for any pre-existing tables created before session_id existed
    sqlite3_exec(db_, "ALTER TABLE events ADD COLUMN session_id TEXT DEFAULT 'LEGACY';", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "ALTER TABLE decisions ADD COLUMN session_id TEXT DEFAULT 'LEGACY';", nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "ALTER TABLE decisions ADD COLUMN alternatives TEXT DEFAULT '';", nullptr, nullptr, nullptr);
}

bool Database::createSession(const SimulationSession& s) {
    if (!db_) return false;
    const char* sql =
        "INSERT OR REPLACE INTO sessions "
        "(session_id, started_at, ended_at, status, random_seed, initial_aircraft, "
        " sim_duration_sec, conflicts_resolved, incursions_prevented, total_events) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, s.sessionId.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, s.startedAt.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, s.endedAt.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, s.status.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 5, static_cast<int>(s.randomSeed));
    sqlite3_bind_int(stmt, 6, s.initialAircraft);
    sqlite3_bind_double(stmt, 7, s.simDurationSec);
    sqlite3_bind_int(stmt, 8, s.conflictsResolved);
    sqlite3_bind_int(stmt, 9, s.incursionsPrevented);
    sqlite3_bind_int(stmt, 10, s.totalEvents);
    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

bool Database::updateSessionSummary(
    const string& sessionId,
    double simDurationSec,
    int conflictsResolved,
    int incursionsPrevented,
    int totalEvents,
    const string& status,
    const string& endedAt
) {
    if (!db_ || sessionId.empty()) return false;
    const char* sql =
        "UPDATE sessions SET sim_duration_sec = ?, conflicts_resolved = ?, "
        "incursions_prevented = ?, total_events = ?, status = ?, ended_at = ? "
        "WHERE session_id = ?;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) return false;
    sqlite3_bind_double(stmt, 1, simDurationSec);
    sqlite3_bind_int(stmt, 2, conflictsResolved);
    sqlite3_bind_int(stmt, 3, incursionsPrevented);
    sqlite3_bind_int(stmt, 4, totalEvents);
    sqlite3_bind_text(stmt, 5, status.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, endedAt.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 7, sessionId.c_str(), -1, SQLITE_TRANSIENT);
    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
}

vector<SimulationSession> Database::listSessions() const {
    vector<SimulationSession> list;
    if (!db_) return list;
    const char* sql =
        "SELECT session_id, started_at, ended_at, status, random_seed, initial_aircraft, "
        "sim_duration_sec, conflicts_resolved, incursions_prevented, total_events "
        "FROM sessions ORDER BY started_at DESC LIMIT 50;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            SimulationSession s;
            s.sessionId = columnText(stmt, 0);
            s.startedAt = columnText(stmt, 1);
            s.endedAt = columnText(stmt, 2);
            s.status = columnText(stmt, 3);
            s.randomSeed = static_cast<unsigned int>(sqlite3_column_int(stmt, 4));
            s.initialAircraft = sqlite3_column_int(stmt, 5);
            s.simDurationSec = sqlite3_column_double(stmt, 6);
            s.conflictsResolved = sqlite3_column_int(stmt, 7);
            s.incursionsPrevented = sqlite3_column_int(stmt, 8);
            s.totalEvents = sqlite3_column_int(stmt, 9);
            list.push_back(s);
        }
        sqlite3_finalize(stmt);
    }
    return list;
}

bool Database::deleteSession(const string& sessionId) {
    if (!db_ || sessionId.empty()) return false;
    // Explicitly remove child rows too in case SQLite was opened without cascade on legacy rows
    const char* delEvents = "DELETE FROM events WHERE session_id = ?;";
    const char* delDecs = "DELETE FROM decisions WHERE session_id = ?;";
    const char* delFrames = "DELETE FROM replay_frames WHERE session_id = ?;";
    const char* delSession = "DELETE FROM sessions WHERE session_id = ?;";

    auto runDel = [&](const char* sql) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    };
    runDel(delEvents);
    runDel(delDecs);
    runDel(delFrames);
    runDel(delSession);
    return sqlite3_changes(db_) > 0;
}

void Database::saveEvent(const string& sessionId, const EventEntry& entry) {
    if (!db_) return;
    string uniqueId = sessionId + "-" + entry.id;
    const char* sql =
        "INSERT OR REPLACE INTO events (id, session_id, sim_time, category, severity, entity, message) "
        "VALUES (?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, uniqueId.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(stmt, 3, entry.simTimeSec);
        sqlite3_bind_text(stmt, 4, entry.category.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 5, entry.severity.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 6, entry.entity.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 7, entry.message.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
}

void Database::saveDecision(const string& sessionId, const DecisionRecord& rec) {
    if (!db_) return;
    string uniqueId = sessionId + "-" + rec.id;
    const char* sql =
        "INSERT OR REPLACE INTO decisions "
        "(id, session_id, sim_time, problem, entity, algorithm, decision, reason, alternatives, result) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, uniqueId.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(stmt, 3, rec.simTimeSec);
        sqlite3_bind_text(stmt, 4, rec.problemDetected.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 5, rec.affectedEntity.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 6, rec.algorithmUsed.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 7, rec.decisionTaken.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 8, rec.reason.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 9, rec.alternativesConsidered.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 10, rec.result.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
}

void Database::saveReplayFrame(const string& sessionId, const ReplayFrame& frame, const string& aircraftJson) {
    if (!db_) return;
    const char* sql =
        "INSERT INTO replay_frames (session_id, sim_time, active_flights, conflict_count, aircraft_json) "
        "VALUES (?, ?, ?, ?, ?);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(stmt, 2, frame.simTimeSec);
        sqlite3_bind_int(stmt, 3, frame.activeFlights);
        sqlite3_bind_int(stmt, 4, frame.conflictCount);
        sqlite3_bind_text(stmt, 5, aircraftJson.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
}

vector<EventEntry> Database::getSessionEvents(const string& sessionId) const {
    vector<EventEntry> list;
    if (!db_) return list;
    const char* sql =
        "SELECT id, sim_time, category, severity, entity, message "
        "FROM events WHERE session_id = ? ORDER BY sim_time ASC LIMIT 500;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            EventEntry e;
            e.id = columnText(stmt, 0);
            e.simTimeSec = sqlite3_column_double(stmt, 1);
            e.category = columnText(stmt, 2);
            e.severity = columnText(stmt, 3);
            e.entity = columnText(stmt, 4);
            e.message = columnText(stmt, 5);
            list.push_back(e);
        }
        sqlite3_finalize(stmt);
    }
    return list;
}

vector<DecisionRecord> Database::getSessionDecisions(const string& sessionId) const {
    vector<DecisionRecord> list;
    if (!db_) return list;
    const char* sql =
        "SELECT id, sim_time, problem, entity, algorithm, decision, reason, alternatives, result "
        "FROM decisions WHERE session_id = ? ORDER BY sim_time ASC LIMIT 250;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            DecisionRecord d;
            d.id = columnText(stmt, 0);
            d.simTimeSec = sqlite3_column_double(stmt, 1);
            d.problemDetected = columnText(stmt, 2);
            d.affectedEntity = columnText(stmt, 3);
            d.algorithmUsed = columnText(stmt, 4);
            d.decisionTaken = columnText(stmt, 5);
            d.reason = columnText(stmt, 6);
            d.alternativesConsidered = columnText(stmt, 7);
            d.result = columnText(stmt, 8);
            list.push_back(d);
        }
        sqlite3_finalize(stmt);
    }
    return list;
}

vector<StoredReplayFrame> Database::getSessionReplayFrames(const string& sessionId) const {
    vector<StoredReplayFrame> list;
    if (!db_) return list;
    const char* sql =
        "SELECT frame_id, session_id, sim_time, active_flights, conflict_count, aircraft_json "
        "FROM replay_frames WHERE session_id = ? ORDER BY sim_time ASC LIMIT 120;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(stmt, 1, sessionId.c_str(), -1, SQLITE_TRANSIENT);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            StoredReplayFrame f;
            f.frameId = sqlite3_column_int(stmt, 0);
            f.sessionId = columnText(stmt, 1);
            f.simTimeSec = sqlite3_column_double(stmt, 2);
            f.activeFlights = sqlite3_column_int(stmt, 3);
            f.conflictCount = sqlite3_column_int(stmt, 4);
            f.aircraftJson = columnText(stmt, 5);
            list.push_back(f);
        }
        sqlite3_finalize(stmt);
    }
    return list;
}

int Database::countPersistedEvents() const {
    if (!db_) return 0;
    const char* sql = "SELECT COUNT(*) FROM events;";
    sqlite3_stmt* stmt = nullptr;
    int count = 0;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }
    return count;
}

} // namespace atc
