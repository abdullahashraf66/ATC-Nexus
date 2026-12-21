#include "core/simulation_engine.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <unordered_set>

using namespace std;

namespace atc {

namespace {

string currentUtcIsoTimestamp() {
    auto now = std::chrono::system_clock::now();
    time_t tt = std::chrono::system_clock::to_time_t(now);
    tm utcTm{};
#ifdef _WIN32
    gmtime_s(&utcTm, &tt);
#else
    gmtime_r(&tt, &utcTm);
#endif
    ostringstream oss;
    oss << put_time(&utcTm, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

string serializeAircraftSnapshotsJson(const vector<AircraftSnapshot>& list) {
    ostringstream oss;
    oss << "[";
    size_t limit = min<size_t>(list.size(), 40);
    for (size_t i = 0; i < limit; ++i) {
        const auto& a = list[i];
        if (i > 0) oss << ",";
        oss << "{\"id\":\"" << a.id << "\",\"callsign\":\"" << a.callsign
            << "\",\"lat\":" << fixed << setprecision(4) << a.lat
            << ",\"lon\":" << a.lon
            << ",\"altitudeFt\":" << setprecision(0) << a.altitudeFt
            << ",\"speedKts\":" << a.speedKts
            << ",\"headingDeg\":" << a.headingDeg
            << ",\"status\":\"" << a.status << "\"}";
    }
    oss << "]";
    return oss.str();
}

} // namespace

SimulationEngine::SimulationEngine() : rng_(42) {}

SimulationEngine::~SimulationEngine() {
    completeCurrentSession();
}

void SimulationEngine::completeCurrentSession() {
    lock_guard<recursive_mutex> lock(mutex_);
    if (!currentSessionId_.empty() && database_.isOpen()) {
        database_.updateSessionSummary(
            currentSessionId_,
            simTimeSec_,
            conflictsResolvedTotal_,
            runwayIncursionsPrevented_,
            persistedEventCount_,
            "COMPLETED",
            currentUtcIsoTimestamp()
        );
    }
}

void SimulationEngine::startNewSessionRecord() {
    sessionCounter_++;
    persistedEventCount_ = 0;
    auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();
    ostringstream oss;
    oss << "SES-" << nowMs << "-" << sessionCounter_;
    currentSessionId_ = oss.str();

    if (database_.isOpen()) {
        SimulationSession s;
        s.sessionId = currentSessionId_;
        s.startedAt = currentUtcIsoTimestamp();
        s.status = "ACTIVE";
        s.randomSeed = config_.randomSeed;
        s.initialAircraft = config_.initialAircraftCount;
        database_.createSession(s);
    }
}

void SimulationEngine::persistSnapshotFrame() {
    eventLogger_.recordSnapshot(simTimeSec_, fleet_, static_cast<int>(activeConflicts_.size()));
    if (database_.isOpen() && !eventLogger_.getReplayFrames().empty()) {
        const auto& frame = eventLogger_.getReplayFrames().back();
        database_.saveReplayFrame(
            currentSessionId_,
            frame,
            serializeAircraftSnapshotsJson(frame.aircraft)
        );
        database_.updateSessionSummary(
            currentSessionId_,
            simTimeSec_,
            conflictsResolvedTotal_,
            runwayIncursionsPrevented_,
            persistedEventCount_,
            "ACTIVE",
            ""
        );
    }
}

void SimulationEngine::initialize(const SimulationConfig& config, const string& dbPath) {
    lock_guard<recursive_mutex> lock(mutex_);
    if (!currentSessionId_.empty()) {
        completeCurrentSession();
    }
    if (!dbPath.empty() && !database_.isOpen()) {
        database_.open(dbPath);
    }

    config_ = config;
    rng_.seed(config_.randomSeed);
    simTimeSec_ = 0.0;
    simEpochUtcSec_ = static_cast<long long>(std::time(nullptr));
    lastSnapshotSec_ = 0.0;
    running_ = true;
    nextAircraftNum_ = 1;
    nextNotamNum_ = 100;
    conflictsResolvedTotal_ = 0;
    runwayIncursionsPrevented_ = 0;

    airports_.clear();
    sectors_.clear();
    weatherZones_.clear();
    notams_.clear();
    fleet_.clear();
    aircraftIndex_.clear();
    groundVehicles_.clear();
    emergencyTeams_.clear();
    activeConflicts_.clear();
    alerts_.clear();
    emergencyPlans_.clear();
    runwayDecisions_.clear();
    eventLogger_.clear();
    decisionExplainer_.clear();

    setupAirports();
    setupSectors();
    setupAirspaceGraph();
    setupDefaultWeatherAndNotams();
    groundManager_.initializeDefaultTaxiwayNetwork();
    setupGroundVehicles();
    emergencyTeams_ = OperationalRuleEngine::buildDefaultEmergencyTeams(airports_);

    WeatherManager::updateWeatherLifecycles(weatherZones_, simTimeSec_);
    NotamManager::updateNotamLifecycles(notams_, simTimeSec_);
    WeatherManager::applyWeatherToGraph(graph_, weatherZones_);
    WeatherManager::applyWeatherToAirports(airports_, weatherZones_);
    spawnInitialFleet(config_.initialAircraftCount);

    // Run initial sector update and baseline cascading delay & runway schedule metrics
    SectorManager::updateAircraftSectors(sectors_, fleet_, simTimeSec_);
    lastDelayReport_ = DelayPredictor::propagateAndRecover(
        DelayPredictor::buildDefaultFlightNetwork(), "FL-1", 45.0
    );

    // Run initial multi-runway batch scheduling benchmark at ISB
    if (!airports_.empty()) {
        vector<RunwaySlotRequest> sampleBatch = {
            {"SCH-1", "PIA786", true,  false, 10, 100.0, 75.0, 2600},
            {"SCH-2", "UAE324", true,  false, 10, 120.0, 75.0, 2800},
            {"SCH-3", "QTR203", false, false,  8, 130.0, 70.0, 2600},
            {"SCH-4", "BAW118", true,  true, 100, 150.0, 80.0, 3000},
            {"SCH-5", "KLM672", true,  false, 10, 160.0, 75.0, 2600}
        };
        lastScheduleComp_ = RunwayScheduler::scheduleBatch(airports_[0], sampleBatch);
    }

    startNewSessionRecord();
    refreshNetworkStatistics();
    refreshAlerts();
    persistSnapshotFrame();
    logEventAndPersist("SYSTEM", "INFO", "ATC-NEXUS",
        "Session " + currentSessionId_ + " initialized with " + to_string(airports_.size()) +
        " airports, " + to_string(sectors_.size()) + " sectors, and " +
        to_string(fleet_.size()) + " simulated aircraft (seed=" +
        to_string(config_.randomSeed) + ").");
}

void SimulationEngine::reset(const SimulationConfig& config) {
    initialize(config, "");
}

void SimulationEngine::setupAirports() {
    auto makeAirport = [](const string& code, const string& name, const string& city,
                          double lat, double lon, int cap, int arff,
                          const vector<pair<string, int>>& rwySpecs) {
        Airport ap;
        ap.code = code;
        ap.name = name;
        ap.city = city;
        ap.position = {lat, lon};
        ap.capacity = cap;
        ap.emergencyServiceLevel = arff;
        for (const auto& spec : rwySpecs) {
            Runway rwy;
            rwy.id = code + "-" + spec.first;
            rwy.airportCode = code;
            rwy.name = spec.first;
            rwy.lengthMeters = spec.second;
            rwy.headingDeg = 280.0;
            ap.runways.push_back(rwy);
        }
        return ap;
    };

    airports_.push_back(makeAirport("ISB", "Islamabad International", "Islamabad", 33.5605, 72.8526, 30, 10, {{"28L", 3660}, {"28R", 3660}}));
    airports_.push_back(makeAirport("LHE", "Allama Iqbal International", "Lahore", 31.5216, 74.4036, 28, 9, {{"36L", 3360}, {"36R", 2900}}));
    airports_.push_back(makeAirport("KHI", "Jinnah International", "Karachi", 24.9065, 67.1608, 34, 10, {{"25L", 3400}, {"25R", 3200}}));
    airports_.push_back(makeAirport("PEW", "Bacha Khan International", "Peshawar", 33.9939, 71.5146, 16, 8, {{"35", 2743}, {"17", 2743}}));
    airports_.push_back(makeAirport("MUX", "Multan International", "Multan", 30.2032, 71.4191, 18, 8, {{"36", 3200}, {"18", 2700}}));
    airports_.push_back(makeAirport("SKT", "Sialkot International", "Sialkot", 32.5356, 74.3639, 16, 8, {{"22", 3600}, {"04", 3600}}));
    airports_.push_back(makeAirport("UET", "Quetta International", "Quetta", 30.2514, 66.9378, 15, 7, {{"31", 3658}, {"13", 3000}}));
    airports_.push_back(makeAirport("DXB", "Dubai International (Regional)", "Dubai", 25.2532, 55.3657, 45, 10, {{"30L", 4447}, {"30R", 4000}}));

    // Scheduled maintenance on ISB-28R initially to match operational realism
    airports_[0].runways[1].underMaintenance = true;
    airports_[0].runways[1].maintenanceEndSec = 1800.0;

    // Designate KHI (Jinnah International, ARFF 10, Capacity 34) as PROTECTED_EMERGENCY_HUB
    // retaining KHI-25L (3,400 m) as its protected fallback emergency runway.
    airports_[2].isProtectedEmergencyHub = true;
    airports_[2].protectedEmergencyRunwayId = "KHI-25L";
    airports_[2].runways[0].isProtectedEmergencyRunway = true;
}

void SimulationEngine::setupSectors() {
    sectors_ = {
        {"SEC-NORTH",   "Northern Corridor (ISB/PEW)", "Ctrl-A. Khan",   33.0, 36.0, 70.5, 75.5, 18},
        {"SEC-EAST",    "Punjab East (LHE/SKT)",       "Ctrl-S. Malik",  30.8, 33.0, 73.0, 76.0, 18},
        {"SEC-CENTRAL", "Central Indus (MUX)",         "Ctrl-R. Ahmed",  29.0, 33.0, 69.5, 73.0, 20},
        {"SEC-WEST",    "Balochistan West (UET)",      "Ctrl-Z. Tariq",  28.5, 33.0, 65.0, 69.5, 16},
        {"SEC-SOUTH",   "Sindh South (KHI)",           "Ctrl-M. Raza",   24.0, 29.0, 66.0, 71.0, 22},
        {"SEC-ARABIAN", "Arabian Sea Corridor",        "Ctrl-N. Iqbal",  23.5, 28.5, 59.5, 66.0, 18},
        {"SEC-GULF",    "Gulf Approach (DXB)",         "Ctrl-H. Al-Ali", 23.5, 28.5, 54.0, 59.5, 22},
        {"SEC-UPPER-N", "Upper Karakoram",             "Ctrl-F. Shah",   33.0, 36.0, 66.0, 70.5, 15},
        {"SEC-DESERT",  "Thar East Corridor",          "Ctrl-T. Javed",  24.0, 29.0, 71.0, 75.5, 15},
        {"SEC-COASTAL", "Makran Coastal",              "Ctrl-K. Baloch", 24.0, 28.5, 62.0, 66.0, 15}
    };
}

void SimulationEngine::setupAirspaceGraph() {
    graph_.clear();

    // Add all airport nodes
    auto findSector = [this](const GeoPoint& pt) {
        for (const auto& s : sectors_) {
            if (s.containsPoint(pt)) return s.id;
        }
        return string("SEC-CENTRAL");
    };

    for (const auto& ap : airports_) {
        graph_.addNode({ap.code, ap.name, ap.position, findSector(ap.position)});
    }

    // Add en-route airspace waypoints for rich multi-path Dijkstra / A* routing
    vector<WaypointNode> waypoints = {
        {"WP_NORTH", "Potohar Fix",      {33.10, 72.10}, "SEC-NORTH"},
        {"WP_CTR",   "Indus Central",    {31.40, 71.80}, "SEC-CENTRAL"},
        {"WP_EAST",  "Ravi Corridor",    {30.70, 73.60}, "SEC-EAST"},
        {"WP_WEST",  "Sulaiman Fix",     {31.20, 68.80}, "SEC-WEST"},
        {"WP_SOUTH", "Sukkur Junction",  {27.70, 68.85}, "SEC-SOUTH"},
        {"WP_THAR",  "Thar Bypass",      {27.60, 72.10}, "SEC-DESERT"},
        {"WP_MAKRAN","Makran Coast",     {25.40, 63.50}, "SEC-ARABIAN"},
        {"WP_GULF",  "Hormuz Gate",      {25.80, 58.60}, "SEC-GULF"}
    };
    for (const auto& wp : waypoints) {
        graph_.addNode(wp);
    }

    // Interconnected airway edges (multiple redundant routes between hubs)
    graph_.addUndirectedEdge("PEW", "ISB");
    graph_.addUndirectedEdge("PEW", "WP_NORTH");
    graph_.addUndirectedEdge("PEW", "UET");
    graph_.addUndirectedEdge("ISB", "SKT");
    graph_.addUndirectedEdge("ISB", "LHE");
    graph_.addUndirectedEdge("ISB", "WP_NORTH");
    graph_.addUndirectedEdge("SKT", "LHE");
    graph_.addUndirectedEdge("WP_NORTH", "WP_CTR");
    graph_.addUndirectedEdge("WP_NORTH", "WP_WEST");
    graph_.addUndirectedEdge("LHE", "WP_EAST");
    graph_.addUndirectedEdge("LHE", "WP_CTR");
    graph_.addUndirectedEdge("WP_EAST", "MUX");
    graph_.addUndirectedEdge("WP_EAST", "WP_THAR");
    graph_.addUndirectedEdge("WP_CTR", "MUX");
    graph_.addUndirectedEdge("WP_CTR", "WP_WEST");
    graph_.addUndirectedEdge("WP_WEST", "UET");
    graph_.addUndirectedEdge("WP_WEST", "MUX");
    graph_.addUndirectedEdge("MUX", "WP_SOUTH");
    graph_.addUndirectedEdge("MUX", "WP_THAR");
    graph_.addUndirectedEdge("UET", "WP_SOUTH");
    graph_.addUndirectedEdge("UET", "WP_MAKRAN");
    graph_.addUndirectedEdge("WP_THAR", "WP_SOUTH");
    graph_.addUndirectedEdge("WP_THAR", "KHI");
    graph_.addUndirectedEdge("WP_SOUTH", "KHI");
    graph_.addUndirectedEdge("KHI", "WP_MAKRAN");
    graph_.addUndirectedEdge("WP_MAKRAN", "WP_GULF");
    graph_.addUndirectedEdge("WP_GULF", "DXB");
    graph_.addUndirectedEdge("UET", "WP_GULF");
}

void SimulationEngine::setupDefaultWeatherAndNotams() {
    auto makeWx = [](const string& id, const string& name, WeatherType type,
                     GeoPoint center, double radiusKm, double severity, double windKts,
                     double windDir, double visKm, double tempC, const string& ap,
                     bool activeNow, double startSec, double endSec,
                     const string& cls, const string& effect) {
        WeatherZone z;
        z.id = id;
        z.name = name;
        z.type = type;
        z.center = center;
        z.radiusKm = radiusKm;
        z.severity = severity;
        z.windSpeedKts = windKts;
        z.windDirectionDeg = windDir;
        z.visibilityKm = visKm;
        z.temperatureC = tempC;
        z.nearestAirportCode = ap;
        z.issueTimeSec = 0.0;
        z.startTimeSec = startSec;
        z.endTimeSec = endSec;
        z.lastUpdatedSec = 0.0;
        z.classification = cls;
        z.dataSource = (cls == "OBSERVATION") ? "SIMULATED_OBSERVATION" : "SIMULATED_FORECAST";
        z.operationalEffect = effect;
        z.cancelled = !activeNow && startSec <= 0.0;
        z.updateLifecycle(0.0);
        return z;
    };

    weatherZones_ = {
        makeWx("WX-1", "Thunderstorm Cell near ISB", WeatherType::THUNDERSTORM, {33.35, 73.15}, 55.0, 0.72, 22.0, 245.0, 4.5, 18.0, "ISB", true,  0.0, 3600.0, "OBSERVATION", "AVOID convective cell; reroute or evacuate"),
        makeWx("WX-2", "Monsoon Heavy Rain (LHE)",   WeatherType::HEAVY_RAIN,   {31.20, 74.10}, 70.0, 0.55, 18.0, 190.0, 6.0, 24.0, "LHE", true,  0.0, 5400.0, "FORECAST",    "AVOID heavy precipitation band when feasible"),
        makeWx("WX-3", "Coastal Fog Advisory (KHI)", WeatherType::FOG,          {24.95, 67.20}, 40.0, 0.40, 10.0, 260.0, 3.2, 26.0, "KHI", false, 600.0, 4200.0, "FORECAST",  "CAUTION reduced coastal visibility advisory"),
        makeWx("WX-4", "Clear Air Turbulence (WEST)",WeatherType::TURBULENCE,   {30.90, 68.50}, 95.0, 0.45, 24.0, 285.0, 10.0, 14.0, "UET", true, 0.0, 7200.0, "FORECAST",    "CAUTION turbulence corridor (+0.60 routing cost)")
    };

    auto makeNotam = [](const string& id, NotamCategory cat, NotamEnforcement enf,
                        const string& target, const string& desc,
                        double startSec, double endSec, const string& sev, bool activeNow) {
        Notam n;
        n.id = id;
        n.category = cat;
        n.enforcement = enf;
        n.targetId = target;
        n.description = desc;
        n.issuer = "PCAA-AIS (SIMULATED)";
        n.issueTimeSec = 0.0;
        n.startTimeSec = startSec;
        n.endTimeSec = endSec;
        n.severity = sev;
        n.cancelled = !activeNow && startSec <= 0.0;
        n.updateLifecycle(0.0);
        return n;
    };

    notams_ = {
        makeNotam("NTM-001", NotamCategory::RUNWAY_MAINTENANCE, NotamEnforcement::PROHIBITED, "ISB-28R",
                  "RWY 28R scheduled surface maintenance (30 min)", 0.0, 1800.0, "MEDIUM", true),
        makeNotam("NTM-002", NotamCategory::TEMPORARY_RESTRICTED_AREA, NotamEnforcement::PROHIBITED, "WP_THAR",
                  "Temporary prohibited military zone over Thar Fix", 0.0, 14400.0, "HIGH", false),
        makeNotam("NTM-003", NotamCategory::NAVAID_UNAVAILABLE, NotamEnforcement::CAUTION, "WP_WEST",
                  "VOR/DME Sulaiman navigation aid advisory (Caution)", 0.0, 10800.0, "MEDIUM", false)
    };
}

void SimulationEngine::setupGroundVehicles() {
    groundVehicles_ = {
        {"VEH-FIRE-01", "FIRE-01",  VehicleType::FIRE_BRIGADE,     "ISB", "FIRE-STN",   "FIRE-STN",   "", "STANDBY", "ARFF Engine 01 standing by at Fire Station."},
        {"VEH-AMB-02",  "RESCUE-2", VehicleType::AMBULANCE,        "ISB", "FIRE-STN",   "STAND-A1",   "", "STANDBY", "Medical response unit ready."},
        {"VEH-FUEL-03", "FUEL-03",  VehicleType::FUEL_TRUCK,       "ISB", "FUEL-DEPOT", "STAND-A2",   "", "MOVING",  "Cleared via TWY-ALPHA to Stand A2."},
        {"VEH-FM-04",   "FOLLOW-4", VehicleType::FOLLOW_ME,        "LHE", "TWY-ALPHA",  "STAND-A1",   "", "STANDBY", "Escort unit ready on Taxiway Alpha."}
    };
}

void SimulationEngine::spawnInitialFleet(int count) {
    const vector<string> airlines = {"PIA", "UAE", "QTR", "BAW", "KLM", "SIA", "THY", "SVA", "ETD", "PAQ"};
    const vector<string> types = {"A320", "B777-300ER", "A350-900", "B737-800", "A330-200", "B787-9"};

    uniform_int_distribution<size_t> apDist(0, airports_.size() - 1);
    uniform_int_distribution<size_t> airDist(0, airlines.size() - 1);
    uniform_int_distribution<size_t> typeDist(0, types.size() - 1);
    uniform_real_distribution<double> progressDist(0.08, 0.90);
    uniform_real_distribution<double> altDist(24000.0, 38000.0);
    uniform_real_distribution<double> spdDist(410.0, 485.0);

    // Seed 5 signature radar flights near ISB so the dashboard matches realistic Pakistani ATC operations immediately
    struct SeedFlight {
        string callsign;
        string origin;
        string dest;
        double lat;
        double lon;
        double altFt;
        double spdKts;
        double hdg;
        AircraftStatus st;
    };
    const vector<SeedFlight> featured = {
        {"PIA786", "KHI", "ISB", 33.78, 72.10, 31000.0, 452.0, 112.0, AircraftStatus::EN_ROUTE},
        {"UAE324", "DXB", "ISB", 34.02, 73.45, 34000.0, 430.0, 232.0, AircraftStatus::APPROACH},
        {"QTR203", "DXB", "LHE", 33.42, 73.62, 36000.0, 460.0, 245.0, AircraftStatus::APPROACH},
        {"BAW118", "ISB", "DXB", 33.08, 73.12, 30000.0, 445.0, 215.0, AircraftStatus::EN_ROUTE},
        {"KLM672", "LHE", "PEW", 32.95, 72.25, 28000.0, 438.0,  38.0, AircraftStatus::EN_ROUTE}
    };

    for (const auto& sf : featured) {
        if (static_cast<int>(fleet_.size()) >= count) break;
        Aircraft ac;
        ac.id = "AC-" + to_string(nextAircraftNum_++);
        ac.callsign = sf.callsign;
        ac.aircraftType = "B777-300ER";
        ac.origin = sf.origin;
        ac.currentRoutingSource = sf.origin;
        ac.destination = sf.dest;
        ac.originalDestination = sf.dest;
        ac.position = {sf.lat, sf.lon};
        ac.altitudeFt = sf.altFt;
        ac.targetAltitudeFt = sf.altFt;
        ac.speedKts = sf.spdKts;
        ac.headingDeg = sf.hdg;
        ac.status = sf.st;
        ac.fuelPercent = 74.0;
        ac.updateFlightLevel();

        RouteResult r = RoutePlanner::findShortestPathAStar(graph_, sf.origin, sf.dest, sf.spdKts);
        if (r.found && r.points.size() >= 2) {
            ac.routeWaypoints = r.waypoints;
            ac.routePoints = r.points;

            // Advance currentWaypointIndex past all waypoints behind ac.position OR past the destination
            // (overshoot guard: a waypoint must be both closer to dest AND closer to ac than dest is)
            const GeoPoint& destPos = r.points.back();
            double distPosToDest = distanceKm(ac.position, destPos);
            size_t forwardIdx = r.points.size() - 1;
            for (size_t i = 1; i < r.points.size(); ++i) {
                double dWpToDest = distanceKm(r.points[i], destPos);
                double dPosToWp = distanceKm(ac.position, r.points[i]);
                if (dWpToDest < distPosToDest && dPosToWp < distPosToDest) {
                    forwardIdx = i;
                    break;
                }
            }
            ac.currentWaypointIndex = forwardIdx;
            ac.headingDeg = bearingDegrees(ac.position, r.points[forwardIdx]);

            // Build travelled history from origin through passed waypoints up to current position
            ac.travelledPath.clear();
            for (size_t k = 0; k < forwardIdx; ++k) {
                ac.travelledPath.push_back(r.points[k]);
            }
            ac.travelledPath.push_back(ac.position);
        } else {
            ac.travelledPath = {ac.position};
        }
        ac.updateFuelMetrics();
        ac.operationalExplanation = "Aircraft " + ac.callsign + " operating normally from " + ac.origin + " to " + ac.destination + ".";
        ac.addTimelineEntry(0.0, "Flight initialized (" + ac.origin + " -> " + ac.destination + ")");
        fleet_.push_back(ac);
    }

    // Generate remaining simulated fleet up to 'count' (e.g., 120 aircraft)
    while (static_cast<int>(fleet_.size()) < count) {
        size_t oIdx = apDist(rng_);
        size_t dIdx = apDist(rng_);
        if (oIdx == dIdx) dIdx = (dIdx + 1) % airports_.size();

        const Airport& orig = airports_[oIdx];
        const Airport& dest = airports_[dIdx];

        Aircraft ac;
        ac.id = "AC-" + to_string(nextAircraftNum_++);
        ac.callsign = airlines[airDist(rng_)] + to_string(100 + (nextAircraftNum_ * 7) % 890);
        ac.aircraftType = types[typeDist(rng_)];
        ac.origin = orig.code;
        ac.currentRoutingSource = orig.code;
        ac.destination = dest.code;
        ac.originalDestination = dest.code;
        ac.speedKts = round(spdDist(rng_));
        // Assign discrete 2000ft flight levels to avoid artificial spawn-time collisions
        ac.altitudeFt = 24000.0 + ((nextAircraftNum_ % 8) * 2000.0);
        ac.targetAltitudeFt = ac.altitudeFt;
        ac.fuelPercent = 72.0 + (nextAircraftNum_ % 26);

        RouteResult r = RoutePlanner::findShortestPathAStar(graph_, orig.code, dest.code, ac.speedKts);
        if (r.found && r.points.size() >= 2) {
            ac.routeWaypoints = r.waypoints;
            ac.routePoints = r.points;
            double frac = progressDist(rng_);
            size_t segCount = r.points.size() - 1;
            double scaled = frac * static_cast<double>(segCount);
            size_t segIdx = min(segCount - 1, static_cast<size_t>(scaled));
            double t = scaled - static_cast<double>(segIdx);

            const GeoPoint& p1 = r.points[segIdx];
            const GeoPoint& p2 = r.points[segIdx + 1];
            ac.position = {p1.lat + (p2.lat - p1.lat) * t, p1.lon + (p2.lon - p1.lon) * t};
            ac.currentWaypointIndex = segIdx + 1;
            ac.headingDeg = bearingDegrees(ac.position, p2);
            // Record actual travelled path from origin through passed waypoints up to current position
            ac.travelledPath.clear();
            for (size_t k = 0; k <= segIdx; ++k) {
                ac.travelledPath.push_back(r.points[k]);
            }
            ac.travelledPath.push_back(ac.position);

            // Distribute realistic lifecycle states across the fleet (NEVER assign arbitrary mid-route HOLDING!)
            if (frac < 0.14) {
                ac.status = AircraftStatus::CLIMBING;
                ac.altitudeFt = 12000.0 + (nextAircraftNum_ % 5) * 1500.0;
            } else if (frac > 0.80) {
                ac.status = AircraftStatus::APPROACH;
                ac.altitudeFt = 8000.0 + (nextAircraftNum_ % 4) * 1500.0;
                ac.speedKts = 240.0;
            } else if (nextAircraftNum_ % 23 == 0) {
                ac.status = AircraftStatus::TAXIING;
                ac.position = orig.position;
                ac.altitudeFt = 0.0;
                ac.speedKts = 18.0;
            } else {
                ac.status = AircraftStatus::EN_ROUTE;
            }
        } else {
            ac.position = orig.position;
            ac.status = AircraftStatus::SCHEDULED;
        }

        ac.updateFlightLevel();
        ac.updateFuelMetrics();
        ac.operationalExplanation = "Aircraft " + ac.callsign + " operating normally from " + ac.origin + " to " + ac.destination + ".";
        fleet_.push_back(ac);
    }

    rebuildAircraftIndex();
}

void SimulationEngine::rebuildAircraftIndex() {
    aircraftIndex_.clear();
    for (size_t i = 0; i < fleet_.size(); ++i) {
        aircraftIndex_[fleet_[i].id] = i;
    }
}

void SimulationEngine::start() {
    lock_guard<recursive_mutex> lock(mutex_);
    running_ = true;
}

void SimulationEngine::pause() {
    lock_guard<recursive_mutex> lock(mutex_);
    running_ = false;
}

void SimulationEngine::resume() {
    lock_guard<recursive_mutex> lock(mutex_);
    running_ = true;
}

void SimulationEngine::setSpeed(double multiplier) {
    lock_guard<recursive_mutex> lock(mutex_);
    config_.speedMultiplier = clamp(multiplier, 0.25, 10.0);
}

bool SimulationEngine::isRunning() const {
    lock_guard<recursive_mutex> lock(mutex_);
    return running_;
}

double SimulationEngine::getSimTimeSec() const {
    lock_guard<recursive_mutex> lock(mutex_);
    return simTimeSec_;
}

SimulationConfig SimulationEngine::getConfig() const {
    lock_guard<recursive_mutex> lock(mutex_);
    return config_;
}

void SimulationEngine::step(double dtSec) {
    lock_guard<recursive_mutex> lock(mutex_);
    auto nowMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now().time_since_epoch()
    ).count();
    if (lastTickWallMs_ > 0.0) {
        double elapsedSec = (nowMs - lastTickWallMs_) / 1000.0;
        if (elapsedSec > 0.01 && elapsedSec < 5.0) {
            actualTickHz_ = (actualTickHz_ * 0.8) + ((1.0 / elapsedSec) * 0.2);
        }
    }
    lastTickWallMs_ = nowMs;

    if (!running_) return;

    double effectiveDt = dtSec * config_.speedMultiplier;
    simTimeSec_ += effectiveDt;

    // 0. Time-based Weather & NOTAM lifecycle updates (canonical simTimeSec — speed-safe!)
    auto wxChanges = WeatherManager::updateWeatherLifecycles(weatherZones_, simTimeSec_);
    auto ntmChanges = NotamManager::updateNotamLifecycles(notams_, simTimeSec_);
    if (!wxChanges.activatedIds.empty() || !wxChanges.expiredIds.empty() ||
        !ntmChanges.activatedIds.empty() || !ntmChanges.expiredOrDeactivatedIds.empty()) {
        NotamManager::checkRestrictions(notams_, simTimeSec_, graph_, airports_, sectors_, fleet_);
        WeatherManager::applyWeatherToGraph(graph_, weatherZones_);
        WeatherManager::applyWeatherToAirports(airports_, weatherZones_);
        for (auto& ap : airports_) {
            evaluateAirportAvailability(ap, false);
        }
        for (const auto& wid : wxChanges.activatedIds) {
            logEventAndPersist("WEATHER", "WARNING", wid, "Weather zone " + wid + " became ACTIVE at effective start time.");
        }
        for (const auto& wid : wxChanges.expiredIds) {
            logEventAndPersist("WEATHER", "INFO", wid, "Weather zone " + wid + " EXPIRED — restrictions removed from routing graph.");
            for (auto& ac : fleet_) {
                if (ac.hazardDecisionLockedForId == wid) {
                    ac.hazardDecisionLockedForId.clear();
                    if (ac.hazardState == "EVACUATING_HAZARD" || ac.hazardState == "INSIDE_HAZARD") {
                        ac.hazardState = "HAZARD_CLEARED";
                        ac.activeHazardName.clear();
                        ac.activeHazardType = "NONE";
                        ac.hazardActionTaken = "Weather zone " + wid + " expired; airspace cleared.";
                    }
                }
            }
        }
        for (const auto& nid : ntmChanges.activatedIds) {
            logEventAndPersist("NOTAM", "WARNING", nid, "NOTAM " + nid + " became ACTIVE at effective start time.");
        }
        for (const auto& nid : ntmChanges.expiredOrDeactivatedIds) {
            logEventAndPersist("NOTAM", "INFO", nid, "NOTAM " + nid + " EXPIRED/DEACTIVATED — affected airspace and runways restored.");
        }
    }

    // 1. Update aircraft movement & lifecycle state transitions
    updateAircraftPhysics(effectiveDt);

    // 1b. Enforce weather/NOTAM hazard escape (no circling) & fuel-aware diversion/refuelling
    checkHazardsAndFuel(effectiveDt);

    // 2. Prune expired runway occupancies & update maintenance timers
    for (auto& ap : airports_) {
        bool maintEnded = false;
        for (auto& rwy : ap.runways) {
            rwy.pruneExpiredOccupancies(simTimeSec_);
            if (rwy.underMaintenance && rwy.maintenanceEndSec > 0.0 && simTimeSec_ >= rwy.maintenanceEndSec) {
                rwy.underMaintenance = false;
                maintEnded = true;
            }
        }
        if (maintEnded) {
            evaluateAirportAvailability(ap, false);
        }
    }
    // Single authoritative network & per-airport statistics refresh
    refreshNetworkStatistics();

    // 3. Sector entry/exit tracking and handoffs
    auto handoffs = SectorManager::updateAircraftSectors(sectors_, fleet_, simTimeSec_);
    for (const auto& h : handoffs) {
        if (handoffs.size() <= 4) {
            logEventAndPersist("SECTOR", "INFO", h.callsign,
                "Handoff " + h.callsign + ": " + h.fromSectorId + " -> " + h.toSectorId);
        }
    }

    // 4. Continuous collision detection (CPA/TCPA) & expire old conflict trajectories
    SeparationThresholds thresh{config_.minHorizontalSepKm, config_.minVerticalSepFt, 300.0};
    for (auto& ac : fleet_) {
        ac.hasConflict = false;
        ac.conflictWithId.clear();
        if (ac.conflictTrajectoryExpiresAtSec > 0.0 && simTimeSec_ >= ac.conflictTrajectoryExpiresAtSec) {
            ac.originalTrajectory.clear();
            ac.proposedTrajectory.clear();
            ac.conflictTrajectoryExpiresAtSec = -1.0;
        }
    }
    activeConflicts_ = CollisionDetector::detectConflicts(fleet_, thresh);

    for (const auto& c : activeConflicts_) {
        auto itA = aircraftIndex_.find(c.aircraftAId);
        auto itB = aircraftIndex_.find(c.aircraftBId);
        if (itA != aircraftIndex_.end()) {
            fleet_[itA->second].hasConflict = true;
            fleet_[itA->second].conflictWithId = c.aircraftBCallsign;
        }
        if (itB != aircraftIndex_.end()) {
            fleet_[itB->second].hasConflict = true;
            fleet_[itB->second].conflictWithId = c.aircraftACallsign;
        }

        if (config_.autoResolveConflicts && c.severity == ConflictSeverity::CRITICAL) {
            ResolutionPlan res = ConflictResolver::resolveConflict(c, fleet_, thresh);
            if (res.resolved) {
                if (itA != aircraftIndex_.end()) {
                    fleet_[itA->second].conflictTrajectoryExpiresAtSec = simTimeSec_ + 45.0;
                }
                conflictsResolvedTotal_++;
                logEventAndPersist("CONFLICT", "WARNING", res.targetCallsign, res.explanation);
                recordDecisionAndPersist(
                    "Loss of separation predicted (" + c.description + ")",
                    res.targetCallsign,
                    "CPA/TCPA + Secondary-Conflict-Free Resolution",
                    res.maneuverType,
                    res.explanation,
                    "Checked climb/descent +/-2000ft and heading +/-20/35 deg",
                    "Conflict resolved; verified zero secondary conflicts"
                );
            }
        }
    }

    // 5. Refresh live operational alerts & periodic Black Box replay snapshots
    refreshAlerts();
    if (simTimeSec_ - lastSnapshotSec_ >= 5.0) {
        persistSnapshotFrame();
        lastSnapshotSec_ = simTimeSec_;
    }
}

void SimulationEngine::updateAircraftPhysics(double dtSec) {
    for (auto& ac : fleet_) {
        if (ac.status == AircraftStatus::LANDED || ac.status == AircraftStatus::CANCELLED) {
            continue;
        }

        if (ac.status == AircraftStatus::SCHEDULED) {
            ac.transitionTo(AircraftStatus::TAXIING);
            ac.speedKts = 18.0;
            continue;
        }

        if (ac.status == AircraftStatus::TAXIING) {
            // MANDATORY PRE-DEPARTURE SAFETY GATE: Revalidate all 6 checks immediately before take-off!
            const Airport* origAp = nullptr;
            const Airport* destAp = nullptr;
            for (const auto& ap : airports_) {
                if (ap.code == ac.origin) origAp = &ap;
                if (ap.code == ac.destination) destAp = &ap;
            }
            if (!origAp || !destAp) {
                ac.speedKts = 0.0;
                continue;
            }
            DepartureValidationResult depVal = validateDepartureFeasibility(ac, *origAp, *destAp);
            ac.lastDepartureValidation = depVal;
            if (!depVal.approved) {
                ac.speedKts = 0.0;
                ac.altitudeFt = 0.0;
                ac.operationalExplanation = "DEPARTURE BLOCKED (" + depVal.decision + "): " + depVal.reason;
                continue;
            }
            ac.transitionTo(AircraftStatus::TAKEOFF);
            ac.speedKts = 160.0;
            ac.altitudeFt = 500.0;
            ac.updateFlightLevel();
            ac.operationalExplanation = depVal.reason;
            for (auto& ap : airports_) {
                if (ap.code == ac.origin) { ap.totalDepartures++; break; }
            }
            continue;
        }

        if (ac.status == AircraftStatus::TAKEOFF) {
            ac.transitionTo(AircraftStatus::CLIMBING);
            ac.speedKts = 280.0;
            ac.altitudeFt = 4000.0;
            ac.updateFlightLevel();
        }

        // Fuel consumption proportional to time
        ac.fuelPercent = max(5.0, ac.fuelPercent - (dtSec * 0.004));

        // Designated holding pattern: only circles for valid non-evacuating, non-emergency holding
        // Continuously enforces fuel reserve limit & EFC release condition via OperationalRuleEngine
        if (ac.status == AircraftStatus::HOLDING &&
            ac.hazardState != "EVACUATING_HAZARD" &&
            ac.emergency == EmergencyType::NONE) {
            const Airport* destAp = nullptr;
            for (const auto& ap : airports_) {
                if (ap.code == ac.destination) { destAp = &ap; break; }
            }
            string holdAction = OperationalRuleEngine::evaluateHoldingContinuation(ac, destAp, simTimeSec_);
            if (holdAction == "RELEASE_TO_APPROACH") {
                ac.holding.active = false;
                transitionAircraftStatus(
                    ac, AircraftStatus::APPROACH,
                    "SimulationEngine::updateAircraftPhysics",
                    "Released from holding at " + ac.holding.holdingFixId + " (EFC reached & runway available)"
                );
            } else if (holdAction == "DIVERT_LOW_FUEL" || holdAction == "DIVERT_DEST_UNAVAILABLE") {
                ac.holding.active = false;
                triggerFuelDiversion(ac, holdAction == "DIVERT_LOW_FUEL"
                    ? "Holding fuel limit reached — reserve protection diversion"
                    : "Destination unavailable during holding — diversion required");
            } else {
                double turnRate = (ac.holding.turnDirection == "LEFT") ? -6.0 : 6.0;
                ac.headingDeg = fmod(ac.headingDeg + (dtSec * turnRate) + 360.0, 360.0);
                double distKmStep = (ac.speedKts * 1.852 / 3600.0) * dtSec;
                ac.position = movePointKm(ac.position, ac.headingDeg, distKmStep);
                continue;
            }
        }

        // Move toward next waypoint on C++-calculated route
        if (!ac.routePoints.empty() && ac.currentWaypointIndex < ac.routePoints.size()) {
            const GeoPoint& targetWp = ac.routePoints[ac.currentWaypointIndex];
            double distToWp = distanceKm(ac.position, targetWp);
            double distStep = (ac.speedKts * 1.852 / 3600.0) * dtSec;

            ac.headingDeg = bearingDegrees(ac.position, targetWp);
            if (distStep >= distToWp || distToWp < 6.0) {
                ac.position = targetWp;
                ac.currentWaypointIndex++;
                if (ac.currentWaypointIndex >= ac.routePoints.size()) {
                    // NEVER mark LANDED blindly upon reaching airport coordinates!
                    // Validate airport operational status & exclusive runway reservation via RunwayConflictGuard.
                    Airport* destAp = nullptr;
                    for (auto& ap : airports_) {
                        if (ap.code == ac.destination) { destAp = &ap; break; }
                    }
                    if (!destAp || !tryApproveLandingOrHold(ac, *destAp)) {
                        ac.currentWaypointIndex = ac.routePoints.size() - 1;
                        continue;
                    }

                    // Exclusive runway reservation granted -> validated landing transition
                    ac.holding.active = false;
                    ac.transitionTo(AircraftStatus::LANDING);
                    ac.transitionTo(AircraftStatus::LANDED);
                    destAp->totalArrivals++;

                    // Preserve resolved emergency in history and release any dispatched emergency ground teams
                    if (ac.emergency != EmergencyType::NONE) {
                        string histEntry = "T+" + to_string(static_cast<int>(simTimeSec_)) + "s: " +
                            emergencyToString(ac.emergency) + " resolved by safe landing at " + ac.destination;
                        ac.emergencyHistory.push_back(histEntry);
                        int released = OperationalRuleEngine::releaseEmergencyTeams(emergencyTeams_, ac.id, simTimeSec_);
                        if (released > 0) {
                            logEventAndPersist("GROUND", "INFO", ac.callsign,
                                "Released " + to_string(released) + " emergency ground team(s) at " +
                                ac.destination + " back to AVAILABLE after safe landing.");
                        }
                        ac.emergency = EmergencyType::NONE;
                        ac.emergencyPriority = "NONE";
                    }

                    // If this was a fuel diversion, begin refuelling before resuming original destination!
                    if (ac.isFuelDiversion && !ac.originalDestination.empty() && ac.originalDestination != ac.destination) {
                        ac.refuellingRemainingSec = DEFAULT_REFUELLING_DURATION_SEC;
                        ac.fuelStatus = "Refuelling";
                        ac.speedKts = 0.0;
                        ac.altitudeFt = 0.0;
                        ac.updateFlightLevel();
                        ac.operationalExplanation = "Aircraft " + ac.callsign + " landed safely at diversion airport " +
                            ac.destination + ". Refuelling started before resuming original journey to " + ac.originalDestination + ".";
                        ac.addTimelineEntry(simTimeSec_, "Landed at diversion airport " + ac.destination + " — refuelling started");
                        logEventAndPersist("EMERGENCY", "INFO", ac.callsign, ac.operationalExplanation);
                        continue;
                    }

                    // Normal arrival: prepare return leg, then enforce MANDATORY PRE-DEPARTURE SAFETY GATE!
                    swap(ac.origin, ac.destination);
                    ac.originalDestination = ac.destination;
                    ac.currentRoutingSource = ac.origin;
                    ac.fuelPercent = 100.0;
                    ac.fuelStatus = "Sufficient";
                    ac.emergency = EmergencyType::NONE;
                    ac.emergencyPriority = "NONE";
                    ac.emergencyDescription.clear();
                    ac.emergencyDiversionReason.clear();
                    ac.diversionExplanation.clear();
                    ac.diversionCandidates.clear();
                    ac.isFuelDiversion = false;
                    ac.refuellingRemainingSec = 0.0;
                    ac.previousRouteWaypoints.clear();
                    ac.previousRoutePoints.clear();
                    ac.hazardState = "NONE";
                    ac.activeHazardName.clear();
                    ac.activeHazardType.clear();
                    ac.hazardActionTaken.clear();
                    ac.hazardDecisionLockedForId.clear();

                    const Airport* retOrig = nullptr;
                    const Airport* retDest = nullptr;
                    for (const auto& ap : airports_) {
                        if (ap.code == ac.origin) retOrig = &ap;
                        if (ap.code == ac.destination) retDest = &ap;
                    }
                    if (retOrig && retDest) {
                        DepartureValidationResult depVal = validateDepartureFeasibility(ac, *retOrig, *retDest);
                        ac.lastDepartureValidation = depVal;
                        RouteResult ret = RoutePlanner::findShortestPathAStar(graph_, ac.origin, ac.destination, 440.0);
                        if (ret.found && ret.points.size() >= 2) {
                            ac.routeWaypoints = ret.waypoints;
                            ac.routePoints = ret.points;
                            ac.currentWaypointIndex = 1;
                            ac.position = ret.points[0];
                            ac.travelledPath = {ac.position};
                        } else {
                            ac.position = retOrig->position;
                        }
                        if (!depVal.approved) {
                            // Keep safely grounded in TAXIING (never dispatch toward closed destination or when KHI is only open hub!)
                            ac.status = AircraftStatus::TAXIING;
                            ac.altitudeFt = 0.0;
                            ac.speedKts = 0.0;
                            ac.updateFlightLevel();
                            ac.operationalExplanation = "RETURN DEPARTURE BLOCKED (" + depVal.decision + "): " + depVal.reason;
                            ac.updateFuelMetrics();
                            continue;
                        }
                        ac.status = AircraftStatus::CLIMBING;
                        ac.altitudeFt = 8000.0;
                        ac.targetAltitudeFt = 32000.0;
                        ac.speedKts = 435.0;
                        ac.updateFlightLevel();
                        ac.updateFuelMetrics();
                        for (auto& ap : airports_) {
                            if (ap.code == ac.origin) ap.totalDepartures++;
                        }
                    }
                }
            } else {
                ac.position = movePointKm(ac.position, ac.headingDeg, distStep);
            }

            // Append actual movement history point whenever aircraft has moved >= 4 km
            if (ac.travelledPath.empty() || distanceKm(ac.travelledPath.back(), ac.position) >= 4.0) {
                ac.travelledPath.push_back(ac.position);
                if (ac.travelledPath.size() > 120) {
                    ac.travelledPath.erase(ac.travelledPath.begin());
                }
            }

            // Smooth altitude & flight-phase transitions
            double altDiff = ac.targetAltitudeFt - ac.altitudeFt;
            double maxAltStep = (1800.0 / 60.0) * dtSec;
            if (fabs(altDiff) <= maxAltStep) {
                ac.altitudeFt = ac.targetAltitudeFt;
            } else {
                ac.altitudeFt += (altDiff > 0 ? maxAltStep : -maxAltStep);
            }

            if (ac.status == AircraftStatus::CLIMBING && ac.altitudeFt >= 22000.0) {
                ac.transitionTo(AircraftStatus::EN_ROUTE);
                ac.speedKts = 445.0;
            } else if (ac.status == AircraftStatus::EN_ROUTE &&
                       ac.currentWaypointIndex == ac.routePoints.size() - 1 &&
                       distToWp < 90.0) {
                ac.transitionTo(AircraftStatus::DESCENDING);
                ac.targetAltitudeFt = 10000.0;
                ac.speedKts = 290.0;
            } else if (ac.status == AircraftStatus::DESCENDING && distToWp < 40.0) {
                ac.transitionTo(AircraftStatus::APPROACH);
                ac.targetAltitudeFt = 4000.0;
                ac.speedKts = 220.0;
            }

            ac.updateFlightLevel();
        }
    }
}

void SimulationEngine::refreshAlerts() {
    alerts_.clear();
    int alertIdx = 1;

    for (const auto& c : activeConflicts_) {
        alerts_.push_back({
            "ALT-" + to_string(alertIdx++),
            "CONFLICT",
            severityToString(c.severity),
            c.aircraftACallsign + " - Conflict detected (" +
                to_string(static_cast<int>(round(c.cpaHorizontalKm * 10.0)) / 10) + "." +
                to_string(static_cast<int>(round(c.cpaHorizontalKm * 10.0)) % 10) + " km)",
            c.description,
            simTimeSec_
        });
    }

    for (const auto& ac : fleet_) {
        if (ac.emergency != EmergencyType::NONE) {
            alerts_.push_back({
                "ALT-" + to_string(alertIdx++),
                "EMERGENCY",
                "CRITICAL",
                ac.callsign + " - " + emergencyToString(ac.emergency),
                "Priority diversion/approach active to " + ac.destination,
                simTimeSec_
            });
        }
    }

    for (const auto& dec : runwayDecisions_) {
        if (!dec.granted) {
            alerts_.push_back({
                "ALT-" + to_string(alertIdx++),
                "RUNWAY",
                "CRITICAL",
                "Runway Guard - " + dec.actorLabel + " blocked on " + dec.runwayId,
                dec.reason,
                simTimeSec_
            });
        }
    }

    for (const auto& wx : weatherZones_) {
        if (wx.active && wx.severity >= 0.6) {
            alerts_.push_back({
                "ALT-" + to_string(alertIdx++),
                "WEATHER",
                "WARNING",
                "Weather - " + wx.name,
                weatherToString(wx.type) + " near " + wx.nearestAirportCode +
                    " (wind " + to_string(static_cast<int>(wx.windSpeedKts)) + " kts)",
                simTimeSec_
            });
        }
    }

    for (const auto& n : notams_) {
        if (n.active) {
            alerts_.push_back({
                "ALT-" + to_string(alertIdx++),
                "NOTAM",
                (n.severity == "HIGH" || n.severity == "CRITICAL") ? "WARNING" : "INFO",
                n.targetId + " - " + n.description,
                notamCategoryToString(n.category) + " (" + n.id + ")",
                simTimeSec_
            });
        }
    }

    for (const auto& ap : airports_) {
        if (!ap.isOperational()) {
            alerts_.push_back({
                "ALT-" + to_string(alertIdx++),
                "RUNWAY",
                "CRITICAL",
                ap.code + " UNAVAILABLE (" + ap.operationalStatus() + ")",
                ap.unavailabilityReason(),
                simTimeSec_
            });
        }
    }

    for (const auto& sec : sectors_) {
        if (sec.currentAircraftCount > sec.capacity) {
            alerts_.push_back({
                "ALT-" + to_string(alertIdx++),
                "SECTOR",
                "WARNING",
                sec.id + " overloaded (" + to_string(sec.currentAircraftCount) + "/" +
                    to_string(sec.capacity) + ")",
                "Airspace load balancer recommended for " + sec.name,
                simTimeSec_
            });
        }
    }
}

int SimulationEngine::generateAdditionalTraffic(int count) {
    lock_guard<recursive_mutex> lock(mutex_);
    int clamped = clamp(count, 1, 100);
    int before = static_cast<int>(fleet_.size());
    spawnInitialFleet(before + clamped);
    SectorManager::updateAircraftSectors(sectors_, fleet_, simTimeSec_);
    refreshNetworkStatistics();
    refreshAlerts();
    logEventAndPersist("SYSTEM", "INFO", "TRAFFIC",
        "Generated " + to_string(clamped) + " additional simulated flights (total=" +
        to_string(fleet_.size()) + ").");
    return static_cast<int>(fleet_.size());
}

NetworkStatistics SimulationEngine::computeNetworkStatistics() {
    lock_guard<recursive_mutex> lock(mutex_);
    NetworkStatistics stats;
    for (auto& ap : airports_) {
        ap.activeInboundCount = 0;
        ap.activeOutboundCount = 0;
        ap.scheduledOutboundCount = 0;
    }

    unordered_set<string> seenIds;
    for (const auto& ac : fleet_) {
        if (!seenIds.insert(ac.id).second) continue; // Deduplicate by unique aircraft ID
        stats.totalAircraft++;

        if (ac.emergency != EmergencyType::NONE || ac.status == AircraftStatus::EMERGENCY) {
            stats.emergencies++;
        }
        if (ac.requiresAtcReview) {
            stats.requiresReview++;
        }

        if (ac.status == AircraftStatus::SCHEDULED || ac.status == AircraftStatus::TAXIING) {
            stats.scheduledFlights++;
            for (auto& ap : airports_) {
                if (ap.code == ac.origin) { ap.scheduledOutboundCount++; break; }
            }
            continue;
        }

        if (ac.status == AircraftStatus::LANDED) {
            stats.landedFlights++;
            continue;
        }

        if (ac.isAirborne()) {
            stats.activeFlights++;
            if (ac.status == AircraftStatus::APPROACH ||
                ac.status == AircraftStatus::DESCENDING ||
                ac.status == AircraftStatus::LANDING) {
                stats.arrivals++;
            }
            if (ac.status == AircraftStatus::TAKEOFF ||
                ac.status == AircraftStatus::CLIMBING) {
                stats.departures++;
            }
            if (ac.status == AircraftStatus::HOLDING) {
                stats.holding++;
            }
            if (ac.status == AircraftStatus::DIVERTED ||
                (!ac.originalDestination.empty() && ac.originalDestination != ac.destination)) {
                stats.diverted++;
            }
            for (auto& ap : airports_) {
                if (ap.code == ac.destination) {
                    ap.activeInboundCount++;
                    stats.totalInboundAirborne++;
                }
                if (ap.code == ac.origin) {
                    ap.activeOutboundCount++;
                    stats.totalOutboundAirborne++;
                }
            }
        }
    }

    for (const auto& ap : airports_) {
        stats.totalCompletedArrivals += ap.totalArrivals;
        stats.totalCompletedDepartures += ap.totalDepartures;
    }
    return stats;
}

void SimulationEngine::refreshNetworkStatistics() {
    (void)computeNetworkStatistics();
}

// Single authoritative destination feasibility validator used by BOTH automatic diversion AND manual admin reroute!
DestinationFeasibilityResult SimulationEngine::validateDestinationFeasibility(
    const Aircraft& ac,
    const Airport& destAp,
    int extraPlannedLoad
) const {
    DestinationFeasibilityResult res;
    res.airportCode = destAp.code;
    res.distanceKm = distanceKm(ac.position, destAp.position);
    res.requiredFuelPct = (res.distanceKm / 100.0) * ac.fuelBurnRatePer100Km;
    res.remainingFuelPct = ac.fuelPercent - res.requiredFuelPct;
    res.fuelWithReserve = (res.remainingFuelPct >= ac.safetyReservePercent);
    res.fuelEmergencyReachable = (res.remainingFuelPct >= DEFAULT_MIN_EMERGENCY_LANDING_FUEL_PCT);

    // 1. Airport operational status & manual closure
    if (destAp.manuallyClosed) {
        res.reason = "Airport " + destAp.code + " is manually closed (" + destAp.unavailabilityReason() + ")";
        return res;
    }

    // 2. Live NOTAM check (airport-level PROHIBITED or all runways closed by NOTAM)
    int notamBlockedRwys = 0;
    for (const auto& n : notams_) {
        if (!n.isEffectiveAt(simTimeSec_)) continue;
        if (n.targetId == destAp.code && n.enforcement == NotamEnforcement::PROHIBITED && !destAp.isProtectedEmergencyHub) {
            res.reason = "Active PROHIBITED NOTAM " + n.id + " closes " + destAp.code + " (" + n.description + ")";
            return res;
        }
    }
    for (const auto& rwy : destAp.runways) {
        bool blocked = rwy.closedByNotam;
        if (!blocked) {
            for (const auto& n : notams_) {
                if (!n.isEffectiveAt(simTimeSec_)) continue;
                if ((n.category == NotamCategory::RUNWAY_CLOSURE || n.category == NotamCategory::RUNWAY_MAINTENANCE) &&
                    n.targetId == rwy.id && !rwy.isProtectedEmergencyRunway) {
                    blocked = true;
                    break;
                }
            }
        }
        if (blocked) notamBlockedRwys++;
    }
    if (!destAp.runways.empty() && notamBlockedRwys >= static_cast<int>(destAp.runways.size())) {
        res.reason = "All runways at " + destAp.code + " are closed by active NOTAM";
        return res;
    }

    // 3. Genuine weather & runway crosswind/visibility safety check (applies even to PROTECTED_EMERGENCY_HUB!)
    double worstWindKts = 8.0, worstWindDir = 270.0, worstVisKm = 10.0;
    for (const auto& z : weatherZones_) {
        if (!z.isValidAt(simTimeSec_)) continue;
        if (distanceKm(destAp.position, z.center) <= z.radiusKm) {
            if (z.severity >= 0.85) {
                res.reason = "Severe PROHIBITED weather (" + z.name + ") active at " + destAp.code;
                return res;
            }
            if (z.windSpeedKts > worstWindKts) {
                worstWindKts = z.windSpeedKts;
                worstWindDir = z.windDirectionDeg;
            }
            if (z.visibilityKm < worstVisKm) {
                worstVisKm = z.visibilityKm;
            }
        }
    }

    int usableRunways = 0;
    string rwyFailReason;
    for (const auto& rwy : destAp.runways) {
        if (!rwy.available || rwy.underMaintenance || rwy.closedByNotam) continue;
        double xwind = rwy.computeCrosswindKts(worstWindKts, worstWindDir);
        if (xwind > rwy.maxCrosswindKts) {
            rwyFailReason = "Crosswind exceeds runway " + rwy.id + " limit";
            continue;
        }
        if (worstVisKm < rwy.minVisibilityKm) {
            rwyFailReason = "Visibility below runway " + rwy.id + " minimum";
            continue;
        }
        usableRunways++;
    }
    if (usableRunways <= 0) {
        res.reason = rwyFailReason.empty()
            ? ("No suitable operational runway available at " + destAp.code)
            : (destAp.code + " unsafe: " + rwyFailReason);
        return res;
    }

    // 4. Airport capacity check
    int projectedInbound = destAp.activeInboundCount + extraPlannedLoad;
    if (projectedInbound >= destAp.capacity * 2) {
        res.reason = "Airport " + destAp.code + " arrival capacity exhausted (" +
            to_string(projectedInbound) + "/" + to_string(destAp.capacity * 2) + ")";
        return res;
    }

    // 5. Fuel feasibility check
    bool emergencyMode = (ac.emergency != EmergencyType::NONE || ac.requiresAtcReview || ac.status == AircraftStatus::DIVERTED);
    if (!res.fuelWithReserve && !(emergencyMode && res.fuelEmergencyReachable)) {
        ostringstream oss;
        oss << fixed << setprecision(1)
            << "Insufficient fuel for " << destAp.code << " (" << res.distanceKm << " km needs "
            << res.requiredFuelPct << "%, leaving " << res.remainingFuelPct << "% < "
            << (emergencyMode ? DEFAULT_MIN_EMERGENCY_LANDING_FUEL_PCT : ac.safetyReservePercent) << "% minimum)";
        res.reason = oss.str();
        return res;
    }

    // All mandatory checks PASSED!
    res.feasible = true;
    double loadRatio = static_cast<double>(projectedInbound) / max(1, destAp.capacity);
    res.score = res.distanceKm + (loadRatio * 450.0) + (res.fuelWithReserve ? 0.0 : 300.0);
    res.reason = "Feasible (" + to_string(usableRunways) + " usable runway(s), " +
        to_string(static_cast<int>(res.distanceKm)) + " km, est. " +
        to_string(static_cast<int>(round(res.remainingFuelPct))) + "% fuel remaining)";
    return res;
}

RerouteResult SimulationEngine::rerouteAircraft(
    const string& aircraftId,
    const string& algorithm,
    const string& mode,
    const string& targetDestination,
    bool allowAutoFallback,
    const string& adminId
) {
    lock_guard<recursive_mutex> lock(mutex_);
    RerouteResult out;
    out.aircraftId = aircraftId;
    out.algorithm = (algorithm == "Dijkstra") ? "Dijkstra" : "A*";
    out.mode = (mode == "optimal") ? "optimal" : "alternative";
    out.requestedDestination = targetDestination;

    auto it = aircraftIndex_.find(aircraftId);
    if (it == aircraftIndex_.end()) {
        out.ok = false;
        out.rejected = true;
        out.httpStatus = 404;
        out.reason = "Aircraft ID '" + aircraftId + "' not found.";
        return out;
    }

    // Refresh authoritative live weather, runway, and airport load states before validating!
    WeatherManager::updateWeatherLifecycles(weatherZones_, simTimeSec_);
    NotamManager::updateNotamLifecycles(notams_, simTimeSec_);
    WeatherManager::applyWeatherToAirports(airports_, weatherZones_);
    WeatherManager::applyWeatherToGraph(graph_, weatherZones_);
    refreshNetworkStatistics();

    Aircraft& ac = fleet_[it->second];
    out.callsign = ac.callsign;
    out.activeDestination = ac.destination;

    // CRITICAL EMERGENCY PRIORITY RULE:
    // During an active emergency, manual destination changes MUST NEVER blindly overwrite
    // the active emergency diversion! Delegate directly to authorizeEmergencyDiversion(...).
    if ((ac.emergency != EmergencyType::NONE || ac.status == AircraftStatus::EMERGENCY) &&
        !targetDestination.empty()) {
        return authorizeEmergencyDiversion(aircraftId, targetDestination, out.algorithm, adminId);
    }

    string effectiveDest = targetDestination.empty() ? ac.destination : targetDestination;
    const Airport* requestedAp = nullptr;
    for (const auto& ap : airports_) {
        if (ap.code == effectiveDest) { requestedAp = &ap; break; }
    }
    if (!requestedAp) {
        out.ok = false;
        out.rejected = true;
        out.httpStatus = 422;
        out.rejectionReason = "Unknown destination airport '" + effectiveDest + "'.";
        out.reason = out.rejectionReason;
        return out;
    }

    // Validate the requested (or current) destination against ALL mandatory operational & fuel rules
    DestinationFeasibilityResult destCheck = validateDestinationFeasibility(ac, *requestedAp);

    if (!destCheck.feasible) {
        // Record exact failure reason in aircraft history (never reset history on admin click!)
        ac.failedCandidateReasons[effectiveDest] = destCheck.reason;
        if (find(ac.failedCandidateAirports.begin(), ac.failedCandidateAirports.end(), effectiveDest) ==
            ac.failedCandidateAirports.end()) {
            ac.failedCandidateAirports.push_back(effectiveDest);
        }
        out.rejectionReason = "Destination " + effectiveDest + " rejected: " + destCheck.reason;

        // If automatic feasible fallback is enabled, search for the best GENUINELY feasible open airport
        const Airport* bestFallback = nullptr;
        DestinationFeasibilityResult bestFallbackCheck;
        if (allowAutoFallback) {
            for (const auto& cand : airports_) {
                if (cand.code == effectiveDest) continue;
                auto check = validateDestinationFeasibility(ac, cand);
                if (!check.feasible) {
                    ac.failedCandidateReasons[cand.code] = check.reason;
                    continue;
                }
                if (!bestFallback || check.score < bestFallbackCheck.score) {
                    bestFallback = &cand;
                    bestFallbackCheck = check;
                }
            }
        }

        if (!bestFallback) {
            // NO feasible airport exists -> NEVER route to closed airport, NEVER invent a destination!
            ac.requiresAtcReview = true;
            ac.atcReviewReason = out.rejectionReason +
                (allowAutoFallback ? " No other feasible operational airport available." : "");
            ac.currentDiversionDecision = "REQUIRES_ATC_REVIEW";
            ac.operationalExplanation = ac.atcReviewReason;
            ac.addTimelineEntry(simTimeSec_, "ADMIN REROUTE REJECTED: " + ac.atcReviewReason);
            logEventAndPersist("ROUTING", "WARNING", ac.callsign, ac.atcReviewReason);

            out.ok = false;
            out.rejected = true;
            out.requiresAtcReview = true;
            out.httpStatus = 409;
            out.activeDestination = ac.destination;
            out.reason = ac.atcReviewReason;
            return out;
        }

        // Feasible open fallback airport found -> execute validated diversion cleanly!
        vector<GeoPoint> prevRem;
        vector<string> prevRemWps;
        double prevRemDist = 0.0;
        if (!ac.routePoints.empty()) {
            size_t fromIdx = min(ac.currentWaypointIndex, ac.routePoints.size() - 1);
            prevRem.push_back(ac.position);
            for (size_t k = fromIdx; k < ac.routePoints.size(); ++k) {
                prevRemDist += distanceKm(prevRem.back(), ac.routePoints[k]);
                prevRem.push_back(ac.routePoints[k]);
            }
        }
        if (!ac.routeWaypoints.empty()) {
            size_t fromWp = min(ac.currentWaypointIndex, ac.routeWaypoints.size() - 1);
            prevRemWps.assign(ac.routeWaypoints.begin() + fromWp, ac.routeWaypoints.end());
        }
        ac.previousRoutePoints = prevRem;
        ac.previousRouteWaypoints = prevRemWps;
        ac.previousRemainingDistanceKm = prevRemDist;
        if (ac.originalDestination.empty()) ac.originalDestination = ac.destination;

        // Compute graph route (or direct weather-clear route) from current position to bestFallback
        string startWp = ac.origin;
        double bestWpDist = 1e18;
        for (const auto& kv : graph_.getNodes()) {
            if (kv.second.restricted) continue;
            double d = distanceKm(ac.position, kv.second.position);
            if (d < bestWpDist) { bestWpDist = d; startWp = kv.first; }
        }
        RouteResult gr = (out.algorithm == "Dijkstra")
            ? RoutePlanner::findShortestPathDijkstra(graph_, startWp, bestFallback->code, ac.speedKts)
            : RoutePlanner::findShortestPathAStar(graph_, startWp, bestFallback->code, ac.speedKts);

        vector<string> newWps = {"POS", bestFallback->code};
        vector<GeoPoint> newPts = {ac.position, bestFallback->position};
        if (gr.found && !gr.points.empty()) {
            vector<GeoPoint> candPts = gr.points;
            vector<string> candWps = gr.waypoints;
            while (candPts.size() >= 2 &&
                   (distanceKm(ac.position, candPts[0]) < 4.0 ||
                    distanceKm(ac.position, candPts[1]) < distanceKm(candPts[0], candPts[1]))) {
                candPts.erase(candPts.begin());
                if (candWps.size() >= 2) candWps.erase(candWps.begin());
            }
            candPts.insert(candPts.begin(), ac.position);
            newPts = candPts;
            newWps = candWps;
        }

        ac.destination = bestFallback->code;
        ac.currentRoutingSource = startWp;
        ac.routeWaypoints = newWps;
        ac.routePoints = newPts;
        ac.currentWaypointIndex = min<size_t>(1, newPts.size() - 1);
        ac.headingDeg = bearingDegrees(ac.position, newPts[ac.currentWaypointIndex]);
        ac.holding.active = false;
        ac.requiresAtcReview = false;
        ac.atcReviewReason.clear();
        ac.failedCandidateReasons.erase(bestFallback->code);
        ac.adminRerouteCount++;
        ac.lastRouteDecisionTimeSec = simTimeSec_;
        ac.currentDiversionDecision = "DIVERT_TO_" + bestFallback->code;
        ac.transitionTo(AircraftStatus::DIVERTED);
        ac.updateFuelMetrics();
        refreshNetworkStatistics();

        out.ok = true;
        out.changed = true;
        out.fallbackApplied = true;
        out.httpStatus = 200;
        out.routingSource = startWp;
        out.activeDestination = bestFallback->code;
        out.divertedAirportCode = bestFallback->code;
        out.previousRoute = prevRemWps;
        out.previousDistanceKm = prevRemDist;
        out.newRoute = newWps;
        out.newRoutePoints = newPts;
        out.distanceKm = bestFallbackCheck.distanceKm;
        out.fuelFeasible = bestFallbackCheck.fuelWithReserve;
        out.estimatedFuelRequiredPct = bestFallbackCheck.requiredFuelPct;
        out.estimatedRemainingFuelPct = bestFallbackCheck.remainingFuelPct;
        out.nodesExpanded = gr.nodesExpanded;
        out.calculationTimeMs = gr.executionTimeMs;
        out.reason = out.rejectionReason + " Automatically selected feasible open airport " +
            bestFallback->code + " (" + bestFallbackCheck.reason + ").";
        ac.lastRerouteReason = out.reason;
        ac.diversionExplanation = out.reason;
        ac.operationalExplanation = out.reason;
        ac.addTimelineEntry(simTimeSec_, "Admin reroute fallback -> " + bestFallback->code);
        logEventAndPersist("ROUTING", "INFO", ac.callsign, out.reason);
        return out;
    }

    // Requested destination IS VALID & FEASIBLE!
    // Edge Case L & N: Prevent duplicate/redundant reroute when aircraft already has a valid route to targetDestination
    if (!targetDestination.empty() && targetDestination == ac.destination &&
        !ac.requiresAtcReview && ac.routePoints.size() >= 2 && out.mode == "optimal") {
        out.ok = true;
        out.changed = false;
        out.httpStatus = 200;
        out.activeDestination = ac.destination;
        out.newRoute = ac.routeWaypoints;
        out.newRoutePoints = ac.routePoints;
        out.distanceKm = ac.activeRouteDistanceKm;
        out.fuelFeasible = ac.routeFuelFeasible;
        out.estimatedFuelRequiredPct = ac.estimatedFuelRequiredPct;
        out.estimatedRemainingFuelPct = ac.estimatedRemainingFuelPct;
        out.reason = "Aircraft " + ac.callsign + " already has a valid active route to " +
            ac.destination + "; duplicate reroute skipped.";
        return out;
    }

    // If admin explicitly requested switching to a DIFFERENT valid open airport (including a genuinely reopened airport!)
    bool switchingDestination = (!targetDestination.empty() && targetDestination != ac.destination);
    if (switchingDestination) {
        if (ac.originalDestination.empty()) ac.originalDestination = ac.destination;
        ac.destination = targetDestination;
        ac.requiresAtcReview = false;
        ac.atcReviewReason.clear();
        ac.failedCandidateReasons.erase(targetDestination);
        ac.adminRerouteCount++;
        ac.lastRouteDecisionTimeSec = simTimeSec_;
        ac.currentDiversionDecision = "ADMIN_DIVERT_" + targetDestination;
        ac.holding.active = false;
        out.activeDestination = targetDestination;
    }

    // Preserve ONLY the previous remaining route starting from current aircraft position
    vector<string> prevRemainingWps;
    vector<GeoPoint> prevRemainingPts;
    double prevRemDist = 0.0;
    if (!ac.routePoints.empty()) {
        size_t fromIdx = min(ac.currentWaypointIndex, ac.routePoints.size() - 1);
        prevRemainingPts.push_back(ac.position);
        for (size_t k = fromIdx; k < ac.routePoints.size(); ++k) {
            prevRemDist += distanceKm(prevRemainingPts.back(), ac.routePoints[k]);
            prevRemainingPts.push_back(ac.routePoints[k]);
        }
    }
    if (!ac.routeWaypoints.empty()) {
        size_t fromWp = min(ac.currentWaypointIndex, ac.routeWaypoints.size() - 1);
        prevRemainingWps.assign(ac.routeWaypoints.begin() + fromWp, ac.routeWaypoints.end());
    }
    out.previousRoute = prevRemainingWps.empty() ? ac.routeWaypoints : prevRemainingWps;
    out.previousDistanceKm = prevRemDist;

    WeatherManager::applyWeatherToGraph(graph_, weatherZones_);

    // Choose current routing source from aircraft's CURRENT position,
    // preferring a forward waypoint toward destination so the aircraft NEVER backtracks!
    string startWp = ac.origin;
    if (ac.isAirborne()) {
        GeoPoint destPos = graph_.hasNode(ac.destination) ? graph_.getNode(ac.destination).position : ac.position;
        double distPosToDest = distanceKm(ac.position, destPos);

        double bestForwardDist = 1e18;
        string bestForwardNode;
        double bestAnyDist = 1e18;
        string bestAnyNode = ac.origin;

        for (const auto& kv : graph_.getNodes()) {
            if (kv.second.restricted || kv.first == ac.destination) continue;
            double dFromPos = distanceKm(ac.position, kv.second.position);
            double dToDest = distanceKm(kv.second.position, destPos);
            if (dFromPos < bestAnyDist) {
                bestAnyDist = dFromPos;
                bestAnyNode = kv.first;
            }
            // Prefer waypoints strictly closer to destination than aircraft's current position (no backtracking)
            if (dToDest < distPosToDest && dFromPos < bestForwardDist) {
                bestForwardDist = dFromPos;
                bestForwardNode = kv.first;
            }
        }
        startWp = !bestForwardNode.empty() ? bestForwardNode : bestAnyNode;
    }
    out.routingSource = startWp;

    // Build current remaining waypoint sequence starting at startWp for alternative comparison
    vector<string> refPath = prevRemainingWps;
    if (refPath.empty() || refPath.front() != startWp) {
        refPath.insert(refPath.begin(), startWp);
    }

    RouteResult res = (out.mode == "alternative")
        ? RoutePlanner::findAlternativePath(graph_, startWp, ac.destination, refPath, out.algorithm, ac.speedKts)
        : (out.algorithm == "Dijkstra"
            ? RoutePlanner::findShortestPathDijkstra(graph_, startWp, ac.destination, ac.speedKts)
            : RoutePlanner::findShortestPathAStar(graph_, startWp, ac.destination, ac.speedKts));

    if (!res.found) {
        out.ok = false;
        out.reason = "No unrestricted feasible route found from " + startWp + " to " + ac.destination + ".";
        return out;
    }

    vector<string> newWps = res.waypoints;
    vector<GeoPoint> newPts = res.points;
    if (ac.isAirborne() && !newPts.empty()) {
        // Anti-backtracking & deduplication: if newPts[0] is behind ac.position relative to newPts[1]
        // (or within 4 km of ac.position), skip newPts[0] so the aircraft moves continuously forward!
        while (newPts.size() >= 2 &&
               (distanceKm(ac.position, newPts[0]) < 4.0 ||
                distanceKm(ac.position, newPts[1]) < distanceKm(newPts[0], newPts[1]))) {
            newPts.erase(newPts.begin());
            if (newWps.size() >= 2) newWps.erase(newWps.begin());
        }
        newPts.insert(newPts.begin(), ac.position);
    }

    // Calculate fuel feasibility BEFORE accepting the new route
    double totalNewDistKm = 0.0;
    for (size_t i = 0; i + 1 < newPts.size(); ++i) {
        totalNewDistKm += distanceKm(newPts[i], newPts[i + 1]);
    }
    double reqFuelPct = (totalNewDistKm / 100.0) * ac.fuelBurnRatePer100Km;
    double remFuelPct = ac.fuelPercent - reqFuelPct;
    bool fuelOk = (remFuelPct >= ac.safetyReservePercent);

    out.ok = true;
    out.nodesExpanded = res.nodesExpanded;
    out.calculationTimeMs = res.executionTimeMs;
    out.distanceKm = totalNewDistKm;
    out.fuelFeasible = fuelOk;
    out.estimatedFuelRequiredPct = reqFuelPct;
    out.estimatedRemainingFuelPct = remFuelPct;

    if (!fuelOk) {
        // Do NOT silently accept an infeasible route: trigger fuel-aware diversion!
        bool diverted = triggerFuelDiversion(
            ac,
            "Proposed " + out.algorithm + " route (" + to_string(static_cast<int>(totalNewDistKm)) +
            " km) requires " + to_string(static_cast<int>(reqFuelPct)) + "% fuel, leaving below " +
            to_string(static_cast<int>(ac.safetyReservePercent)) + "% reserve."
        );
        out.changed = diverted;
        out.fuelDiverted = diverted;
        out.divertedAirportCode = diverted ? ac.destination : "";
        out.newRoute = ac.routeWaypoints;
        out.newRoutePoints = ac.routePoints;
        out.reason = ac.operationalExplanation;
        return out;
    }

    bool changed = (newWps != prevRemainingWps) && (newWps != ac.routeWaypoints);
    out.changed = changed;
    out.newRoute = newWps;
    out.newRoutePoints = newPts;

    ac.currentRoutingSource = startWp;
    ac.lastRoutingAlgorithm = out.algorithm;
    ac.lastNodesExpanded = res.nodesExpanded;
    ac.lastCalcTimeMs = res.executionTimeMs;

    if (changed) {
        // Preserve ONLY the previous remaining route starting from current position
        ac.previousRouteWaypoints = prevRemainingWps;
        ac.previousRoutePoints = prevRemainingPts;
        ac.previousRemainingDistanceKm = prevRemDist;

        ac.routeWaypoints = newWps;
        ac.routePoints = newPts;
        ac.currentWaypointIndex = min<size_t>(1, newPts.size() - 1);
        ac.updateFuelMetrics();
        refreshNetworkStatistics();

        out.reason = "Activated " + out.mode + " " + out.algorithm + " route from " + startWp + " to " +
                     ac.destination + " (" + to_string(static_cast<int>(totalNewDistKm)) + " km, " +
                     to_string(res.nodesExpanded) + " nodes expanded). Fuel feasible (est. " +
                     to_string(static_cast<int>(remFuelPct)) + "% remaining).";
        ac.lastRerouteReason = out.reason;
        ac.operationalExplanation = "Aircraft " + ac.callsign + " (original origin " + ac.origin +
            ", destination " + ac.destination + ") was rerouted from current source " + startWp +
            " using " + out.algorithm + " (" + out.mode + " mode). Fuel check passed with " +
            to_string(static_cast<int>(remFuelPct)) + "% estimated remaining fuel above the " +
            to_string(static_cast<int>(ac.safetyReservePercent)) + "% reserve.";
        ac.addTimelineEntry(simTimeSec_, "Rerouted via " + out.algorithm + " from " + startWp + " -> " + ac.destination);

        logEventAndPersist("ROUTING", "INFO", ac.callsign, out.reason);
        recordDecisionAndPersist(
            "Reroute requested (" + out.mode + " mode)",
            ac.callsign,
            out.algorithm,
            "Activated new route from " + startWp + " to " + ac.destination,
            out.reason,
            "Evaluated alternative graph edges & checked fuel reserve feasibility",
            "New route active; previous remaining route preserved for comparison"
        );
    } else {
        out.reason = res.note.empty()
            ? "No alternative unrestricted corridor exists from " + startWp + " to " + ac.destination + "."
            : res.note;
        ac.lastRerouteReason = out.reason;
    }
    return out;
}

bool SimulationEngine::setAircraftFuel(const string& aircraftId, double fuelPercent) {
    lock_guard<recursive_mutex> lock(mutex_);
    auto it = aircraftIndex_.find(aircraftId);
    if (it == aircraftIndex_.end()) return false;
    Aircraft& ac = fleet_[it->second];
    ac.fuelPercent = clamp(fuelPercent, 5.0, 100.0);
    ac.updateFuelMetrics();
    ac.addTimelineEntry(simTimeSec_, "Fuel level set to " + to_string(static_cast<int>(ac.fuelPercent)) + "%");
    if (!ac.routeFuelFeasible && ac.isAirborne() && !ac.isFuelDiversion) {
        triggerFuelDiversion(ac, "Fuel dropped below required reserve for remaining route to " + ac.destination + ".");
    }
    refreshNetworkStatistics();
    refreshAlerts();
    return true;
}

vector<FuelDiversionCandidate> SimulationEngine::computeFuelCandidatesForAircraft(const Aircraft& ac) const {
    vector<FuelDiversionCandidate> candidates;
    string origDest = ac.originalDestination.empty() ? ac.destination : ac.originalDestination;

    for (const auto& ap : airports_) {
        FuelDiversionCandidate c;
        c.airportCode = ap.code;
        c.airportName = ap.name;
        c.distanceKm = distanceKm(ac.position, ap.position);
        c.estimatedFuelRequiredPct = (c.distanceKm / 100.0) * ac.fuelBurnRatePer100Km;
        c.estimatedRemainingFuelPct = ac.fuelPercent - c.estimatedFuelRequiredPct;
        c.safetyReservePct = ac.safetyReservePercent;
        c.airportOperational = ap.isOperational();
        c.availableRunways = ap.availableRunwayCount();
        c.notamRestricted = graph_.hasNode(ap.code) && graph_.getNode(ap.code).restricted;
        c.weatherSeverity = WeatherManager::getAirportWeatherSeverity(ap.position, weatherZones_);
        c.isOriginalDestination = (ap.code == origDest);

        bool usable = c.airportOperational && c.availableRunways > 0 && !c.notamRestricted;
        c.feasibleWithReserve = usable && (c.estimatedRemainingFuelPct >= c.safetyReservePct);
        c.reachableEmergency = usable && (c.estimatedRemainingFuelPct >= DEFAULT_MIN_EMERGENCY_LANDING_FUEL_PCT);

        ostringstream rs;
        rs << fixed << setprecision(1);
        if (!c.airportOperational || c.availableRunways <= 0) {
            rs << "Rejected: Airport unavailable (" << ap.unavailabilityReason() << ")";
        } else if (c.notamRestricted) {
            rs << "Rejected: Prohibited by active NOTAM";
        } else if (c.feasibleWithReserve) {
            rs << "Feasible with reserve (" << c.estimatedRemainingFuelPct << "% remaining >= " << c.safetyReservePct << "% reserve)";
        } else if (c.reachableEmergency) {
            rs << "Below " << c.safetyReservePct << "% reserve (" << c.estimatedRemainingFuelPct
               << "% remaining), reachable under fuel emergency (min " << DEFAULT_MIN_EMERGENCY_LANDING_FUEL_PCT << "%)";
        } else {
            rs << "Rejected: Insufficient fuel (" << c.estimatedRemainingFuelPct << "% remaining < "
               << DEFAULT_MIN_EMERGENCY_LANDING_FUEL_PCT << "% minimum landing fuel)";
        }
        c.statusReason = rs.str();
        candidates.push_back(c);
    }

    // Sort: 1) feasibleWithReserve first, 2) reachableEmergency next, 3) nearest distance first
    sort(candidates.begin(), candidates.end(),
        [](const FuelDiversionCandidate& a, const FuelDiversionCandidate& b) {
            if (a.feasibleWithReserve != b.feasibleWithReserve) return a.feasibleWithReserve;
            if (a.reachableEmergency != b.reachableEmergency) return a.reachableEmergency;
            return a.distanceKm < b.distanceKm;
        });

    return candidates;
}

vector<FuelDiversionCandidate> SimulationEngine::evaluateDiversionCandidates(const string& aircraftId) const {
    lock_guard<recursive_mutex> lock(mutex_);
    auto it = aircraftIndex_.find(aircraftId);
    if (it == aircraftIndex_.end()) return {};
    return computeFuelCandidatesForAircraft(fleet_[it->second]);
}

// Evaluates ALL candidate airports with exact fuel math, never diverts unnecessarily
// if the original destination is already feasible/nearest, and records full decision explanation.
bool SimulationEngine::triggerFuelDiversion(Aircraft& ac, const string& triggerReason) {
    if (ac.originalDestination.empty()) {
        ac.originalDestination = ac.destination;
    }
    string origDest = ac.originalDestination;

    auto candidates = computeFuelCandidatesForAircraft(ac);
    ac.diversionCandidates = candidates;

    // Locate original destination in evaluated candidates
    const FuelDiversionCandidate* origCand = nullptr;
    for (const auto& c : candidates) {
        if (c.airportCode == origDest) {
            origCand = &c;
            break;
        }
    }

    // Rule 1: If original destination itself is operational, NOTAM-clear, and feasible with reserve -> DO NOT DIVERT!
    if (origCand && origCand->feasibleWithReserve) {
        for (auto& c : ac.diversionCandidates) {
            if (c.airportCode == origDest) {
                c.selected = true;
                c.statusReason = "Kept original destination: operational and fuel-feasible with reserve.";
            }
        }
        ac.diversionExplanation = ac.callsign + " was evaluated for fuel diversion, but its original destination " +
            origDest + " is operational and fuel-feasible (" + to_string(static_cast<int>(round(origCand->estimatedRemainingFuelPct))) +
            "% remaining >= " + to_string(static_cast<int>(ac.safetyReservePercent)) + "% reserve). No diversion required.";
        return false;
    }

    // Find best feasible candidate (nearest feasibleWithReserve, or nearest reachableEmergency)
    int bestIdx = -1;
    for (size_t i = 0; i < ac.diversionCandidates.size(); ++i) {
        if (ac.diversionCandidates[i].feasibleWithReserve || ac.diversionCandidates[i].reachableEmergency) {
            bestIdx = static_cast<int>(i);
            break;
        }
    }

    if (bestIdx < 0) {
        ac.fuelStatus = "Fuel Emergency";
        ac.emergency = EmergencyType::LOW_FUEL;
        ac.emergencyPriority = "CRITICAL";
        ac.diversionExplanation = "UNRESOLVED FUEL EMERGENCY: " + ac.callsign + " (" +
            to_string(static_cast<int>(round(ac.fuelPercent))) +
            "% fuel) has no operational, NOTAM-clear airport reachable with at least " +
            to_string(static_cast<int>(DEFAULT_MIN_EMERGENCY_LANDING_FUEL_PCT)) + "% landing fuel.";
        ac.operationalExplanation = ac.diversionExplanation;
        ac.addTimelineEntry(simTimeSec_, "WARNING: No reachable operational diversion airport found");
        return false;
    }

    auto& chosen = ac.diversionCandidates[bestIdx];
    chosen.selected = true;

    // Rule 2: If the original destination itself IS already the nearest reachable safe airport -> do NOT divert away from it!
    if (chosen.airportCode == origDest) {
        ostringstream oss;
        oss << fixed << setprecision(1);
        oss << ac.callsign << " has low fuel (" << ac.fuelPercent << "%), leaving "
            << chosen.estimatedRemainingFuelPct << "% at " << origDest << " (below " << ac.safetyReservePercent
            << "% reserve). Evaluated all " << ac.diversionCandidates.size() << " airports: "
            << origDest << " (" << static_cast<int>(chosen.distanceKm) << " km, needs "
            << chosen.estimatedFuelRequiredPct << "% fuel) is ALREADY the nearest operational reachable airport. "
            << "Priority fuel-emergency landing assigned directly to " << origDest << " (no diversion needed).";
        ac.emergency = EmergencyType::LOW_FUEL;
        ac.emergencyPriority = "CRITICAL";
        ac.fuelStatus = "Fuel Emergency";
        ac.status = AircraftStatus::EMERGENCY;
        ac.diversionExplanation = oss.str();
        ac.operationalExplanation = oss.str();
        chosen.statusReason = "Selected (Original Destination): nearest operational reachable airport.";
        ac.addTimelineEntry(simTimeSec_, "Low fuel priority landing at original destination " + origDest + " (already nearest reachable airport)");
        return true;
    }

    // Rule 3: A genuinely closer/feasible airport exists -> preserve previous remaining route & divert to chosen airport!
    ac.addTimelineEntry(simTimeSec_, "Fuel shortage detected: " + triggerReason);
    if (!ac.routePoints.empty()) {
        vector<GeoPoint> prevRem;
        prevRem.push_back(ac.position);
        for (size_t k = ac.currentWaypointIndex; k < ac.routePoints.size(); ++k) {
            prevRem.push_back(ac.routePoints[k]);
        }
        ac.previousRoutePoints = prevRem;
        ac.previousRouteWaypoints.assign(
            ac.routeWaypoints.begin() + min(ac.currentWaypointIndex, ac.routeWaypoints.size() - 1),
            ac.routeWaypoints.end()
        );
    }

    // Assign priority landing slot at the EXACT chosen airport (not overriding with a different scoring function!)
    string assignedRwy = "N/A";
    for (auto& ap : airports_) {
        if (ap.code == chosen.airportCode) {
            RunwaySlotRequest req;
            req.aircraftId = ac.id;
            req.callsign = ac.callsign;
            req.isArrival = true;
            req.isEmergency = true;
            req.priorityScore = 120;
            double etaMin = (chosen.distanceKm / max(260.0, ac.speedKts * 1.852)) * 60.0;
            req.requestedTimeSec = simTimeSec_ + etaMin * 60.0;
            req.occupancyDurationSec = 90.0;
            auto slot = RunwayScheduler::assignRunway(ap, req);
            assignedRwy = slot.runwayId;

            ac.assignedRunwayId = slot.runwayId;
            ac.scheduledSlotTimeSec = slot.assignedStartSec;
            ac.currentRoutingSource = "POS";
            ac.destination = ap.code;
            ac.routeWaypoints = {"POS", ap.code};
            ac.routePoints = {ac.position, ap.position};
            ac.currentWaypointIndex = 1;
            ac.headingDeg = bearingDegrees(ac.position, ap.position);
            break;
        }
    }

    ac.emergency = EmergencyType::LOW_FUEL;
    ac.emergencyPriority = "CRITICAL";
    ac.status = AircraftStatus::EMERGENCY;
    ac.isFuelDiversion = true;
    ac.fuelStatus = "Fuel Emergency";
    ac.hazardState = "DIVERTING";
    ac.updateFuelMetrics();

    ostringstream exp;
    exp << fixed << setprecision(1);
    exp << ac.callsign << " was originally travelling to " << origDest << ". "
        << "Evaluated " << ac.diversionCandidates.size() << " airports at " << ac.fuelPercent << "% fuel (reserve "
        << ac.safetyReservePercent << "%). ";
    if (origCand) {
        exp << origDest << " (" << static_cast<int>(origCand->distanceKm) << " km, needs "
            << origCand->estimatedFuelRequiredPct << "% fuel, leaves " << origCand->estimatedRemainingFuelPct
            << "%) was rejected: " << origCand->statusReason << ". ";
    }
    exp << chosen.airportCode << " (" << chosen.airportName << ", " << static_cast<int>(chosen.distanceKm)
        << " km, RWY " << assignedRwy << ") was selected because it is the nearest operational, NOTAM-clear airport: "
        << "requires " << chosen.estimatedFuelRequiredPct << "% fuel and leaves "
        << chosen.estimatedRemainingFuelPct << "% remaining.";

    chosen.statusReason = "SELECTED: Nearest operational reachable airport (" +
                          to_string(static_cast<int>(chosen.distanceKm)) + " km).";
    ac.diversionExplanation = exp.str();
    ac.operationalExplanation = exp.str();
    ac.emergencyDiversionReason = exp.str();
    ac.addTimelineEntry(simTimeSec_, "Diverted to nearest feasible airport " + chosen.airportCode + " (RWY " + assignedRwy + ")");

    logEventAndPersist("EMERGENCY", "CRITICAL", ac.callsign, ac.diversionExplanation);
    recordDecisionAndPersist(
        "Fuel shortage on route to " + origDest,
        ac.callsign,
        "Fuel Feasibility Evaluator (Nearest Safe Operational Airport)",
        "Divert to " + chosen.airportCode + " (RWY " + assignedRwy + ") for refuelling",
        ac.diversionExplanation,
        "Compared all " + to_string(ac.diversionCandidates.size()) + " airports by distance, fuel required, reserve, runways, and NOTAMs",
        "Diversion route activated; original destination " + origDest + " retained"
    );
    return true;
}

// Centralized diagnostic state-transition logger: prevents conflicting HOLDING overwrites
// and records previous status, new status, triggering function, route, hazard state, and fuel state.
bool SimulationEngine::transitionAircraftStatus(
    Aircraft& ac,
    AircraftStatus nextStatus,
    const string& functionName,
    const string& triggerReason
) {
    if (ac.status == nextStatus) return true;

    // Never allow HOLDING to overwrite active hazard evacuation or emergency response
    if (nextStatus == AircraftStatus::HOLDING &&
        (ac.hazardState == "EVACUATING_HAZARD" || ac.emergency != EmergencyType::NONE)) {
        return false;
    }

    string prevStr = statusToString(ac.status);
    if (!ac.transitionTo(nextStatus)) {
        return false;
    }

    string routeSummary;
    for (size_t i = 0; i < ac.routeWaypoints.size(); ++i) {
        if (i > 0) routeSummary += "->";
        routeSummary += ac.routeWaypoints[i];
    }

    ostringstream msg;
    msg << prevStr << " -> " << statusToString(nextStatus)
        << " | fn=" << functionName
        << " | reason=" << triggerReason
        << " | route=[" << routeSummary << "]"
        << " | hazard=" << ac.hazardState
        << " | fuel=" << ac.fuelStatus << " (" << static_cast<int>(round(ac.fuelPercent)) << "%)";
    ac.addTimelineEntry(simTimeSec_, "STATE: " + msg.str());
    logEventAndPersist("STATE", "INFO", ac.callsign, msg.str());
    return true;
}

// Mathematical Hazard-Destination Decision Engine:
// Compares Option A (D_original to destination inside hazard) vs
// Option B (D_diversion = D_exit + D_airport to best operational airport outside hazard)
// using Distance Advantage (%) = ((D_original - D_diversion) / D_original) * 100 >= MIN_DIVERSION_ADVANTAGE_PCT (15%).
void SimulationEngine::evaluateDestinationInHazard(Aircraft& ac, const WeatherZone& wx, const Airport& destAp) {
    // Lock decision for this hazard so the aircraft never oscillates or zigzags
    ac.hazardDecisionLockedForId = wx.id;
    ac.activeHazardName = wx.name;
    ac.activeHazardType = (wx.severity >= 0.85) ? "PROHIBITED" : "AVOID";

    // --- OPTION A: Continue to original destination airport ---
    double dOriginal = distanceKm(ac.position, destAp.position);
    bool destNotamBlocked = graph_.hasNode(destAp.code) && graph_.getNode(destAp.code).restricted;
    bool landingPermitted = (wx.severity < 0.85) && !destNotamBlocked;
    double origFuelReq = (dOriginal / 100.0) * ac.fuelBurnRatePer100Km;
    double origFuelRem = ac.fuelPercent - origFuelReq;
    bool origFuelOk = (origFuelRem >= ac.safetyReservePercent) ||
                      (ac.emergency != EmergencyType::NONE && origFuelRem >= DEFAULT_MIN_EMERGENCY_LANDING_FUEL_PCT);
    bool optionAFeasible = destAp.isOperational() && destAp.availableRunwayCount() > 0 && landingPermitted && origFuelOk;

    // --- OPTION B: Exit hazard boundary + route to best operational airport outside hazard ---
    double distToCenter = distanceKm(ac.position, wx.center);
    double exitBearing = (distToCenter < 2.0) ? ac.headingDeg : bearingDegrees(wx.center, ac.position);
    GeoPoint exitPt = movePointKm(wx.center, exitBearing, wx.radiusKm + 20.0);
    double dExit = distanceKm(ac.position, exitPt);

    // Find nearest unrestricted graph waypoint to exitPt for graph-based D_airport
    string exitNearestWp;
    double bestExitWpDist = 1e18;
    for (const auto& kv : graph_.getNodes()) {
        if (kv.second.restricted) continue;
        if (distanceKm(kv.second.position, wx.center) <= wx.radiusKm) continue;
        double d = distanceKm(exitPt, kv.second.position);
        if (d < bestExitWpDist) {
            bestExitWpDist = d;
            exitNearestWp = kv.first;
        }
    }

    const Airport* bestOutsideAp = nullptr;
    double bestDDiversion = 1e18;
    double bestDAirport = 0.0;
    vector<string> bestWps;
    vector<GeoPoint> bestPts;

    for (const auto& ap : airports_) {
        if (ap.code == destAp.code) continue;
        if (!ap.isOperational() || ap.availableRunwayCount() <= 0) continue;
        if (distanceKm(ap.position, wx.center) <= wx.radiusKm) continue; // Must be strictly outside hazard
        if (graph_.hasNode(ap.code) && graph_.getNode(ap.code).restricted) continue;

        double dAirport = distanceKm(exitPt, ap.position);
        vector<string> candWps = {"EXIT-" + wx.id, ap.code};
        vector<GeoPoint> candPts = {ac.position, exitPt, ap.position};

        if (!exitNearestWp.empty() && graph_.hasNode(ap.code)) {
            RouteResult gr = RoutePlanner::findShortestPathAStar(graph_, exitNearestWp, ap.code, ac.speedKts);
            if (gr.found && !gr.points.empty()) {
                double graphTotal = distanceKm(exitPt, gr.points.front()) + gr.totalDistanceKm;
                if (graphTotal < dAirport * 1.35) {
                    dAirport = graphTotal;
                    candWps = gr.waypoints;
                    candPts = {ac.position, exitPt};
                    for (const auto& p : gr.points) candPts.push_back(p);
                }
            }
        }

        double dDiv = dExit + dAirport;
        double divFuelReq = (dDiv / 100.0) * ac.fuelBurnRatePer100Km;
        double divFuelRem = ac.fuelPercent - divFuelReq;
        bool divFuelOk = (divFuelRem >= ac.safetyReservePercent) ||
                         (ac.emergency != EmergencyType::NONE && divFuelRem >= DEFAULT_MIN_EMERGENCY_LANDING_FUEL_PCT);
        if (!divFuelOk) continue;

        if (dDiv < bestDDiversion) {
            bestDDiversion = dDiv;
            bestDAirport = dAirport;
            bestOutsideAp = &ap;
            bestWps = candWps;
            bestPts = candPts;
        }
    }

    bool optionBFeasible = (bestOutsideAp != nullptr);
    double advantagePct = (optionBFeasible && dOriginal > 1e-3)
        ? ((dOriginal - bestDDiversion) / dOriginal) * 100.0
        : -100.0;

    bool chooseDiversion = (!optionAFeasible && optionBFeasible) ||
                           (optionAFeasible && optionBFeasible && advantagePct >= MIN_DIVERSION_ADVANTAGE_PCT);

    ostringstream exp;
    exp << fixed << setprecision(1);

    if (chooseDiversion && bestOutsideAp) {
        // Preserve previous remaining route before diverting
        if (!ac.routePoints.empty()) {
            vector<GeoPoint> prevRem = {ac.position};
            for (size_t k = ac.currentWaypointIndex; k < ac.routePoints.size(); ++k) {
                prevRem.push_back(ac.routePoints[k]);
            }
            ac.previousRoutePoints = prevRem;
            ac.previousRouteWaypoints = ac.routeWaypoints;
        }
        if (ac.originalDestination.empty()) ac.originalDestination = ac.destination;

        ac.destination = bestOutsideAp->code;
        ac.routeWaypoints = bestWps;
        ac.routePoints = bestPts;
        ac.currentWaypointIndex = 1;
        ac.headingDeg = bearingDegrees(ac.position, exitPt);
        ac.hazardState = "DIVERTING";
        ac.transitionTo(AircraftStatus::DIVERTED);

        exp << "Destination-in-Hazard Decision for " << ac.callsign << ": both aircraft and " << destAp.code
            << " are inside " << wx.name << ". Option A (" << destAp.code << ", D_orig=" << dOriginal << " km) is "
            << (optionAFeasible ? "feasible" : "INFEASIBLE")
            << "; Option B (exit " << dExit << " km + route " << bestDAirport << " km = D_div=" << bestDDiversion
            << " km to " << bestOutsideAp->code << ", Advantage=" << advantagePct << "% vs "
            << MIN_DIVERSION_ADVANTAGE_PCT << "% threshold). Selected Option B: exiting hazard and diverting to "
            << bestOutsideAp->code << ".";

        ac.hazardActionTaken = "Exiting hazard and diverting to " + bestOutsideAp->code + " (Option B).";
        ac.operationalExplanation = exp.str();
        ac.addTimelineEntry(simTimeSec_, "Destination " + destAp.code + " inside hazard -> Diverting to " + bestOutsideAp->code + " (D_div=" + to_string(static_cast<int>(bestDDiversion)) + " km)");
        logEventAndPersist("WEATHER", "WARNING", ac.callsign, exp.str());
        recordDecisionAndPersist(
            "Aircraft and destination " + destAp.code + " inside " + wx.name,
            ac.callsign,
            "Mathematical Hazard-Destination Decision (15% Distance Advantage)",
            "Divert outside hazard to " + bestOutsideAp->code,
            exp.str(),
            "Compared Option A (D_orig=" + to_string(static_cast<int>(dOriginal)) + " km) vs Option B (D_div=" + to_string(static_cast<int>(bestDDiversion)) + " km)",
            "Committed to outside diversion; zigzag loop prevented"
        );
    } else if (optionAFeasible) {
        // Commit smoothly to original destination without zigzagging
        ac.routePoints = {ac.position, destAp.position};
        ac.routeWaypoints = {"POS", destAp.code};
        ac.currentWaypointIndex = 1;
        ac.headingDeg = bearingDegrees(ac.position, destAp.position);
        ac.hazardState = "COMMITTED_TO_DESTINATION";

        exp << "Destination-in-Hazard Decision for " << ac.callsign << ": both aircraft and " << destAp.code
            << " are inside " << wx.name << ". Option A (" << destAp.code << ", D_orig=" << dOriginal
            << " km, fuel rem=" << origFuelRem << "%) is operational and feasible. ";
        if (optionBFeasible) {
            exp << "Best outside Option B (" << bestOutsideAp->code << ", D_div=" << bestDDiversion
                << " km) gives Distance Advantage " << advantagePct << "% (< "
                << MIN_DIVERSION_ADVANTAGE_PCT << "% threshold). ";
        }
        exp << "Committed to Option A: continuing direct approach to " << destAp.code << " without zigzagging.";

        ac.hazardActionTaken = "Committed to " + destAp.code + " (Option A; Advantage " +
                               to_string(static_cast<int>(round(advantagePct))) + "% < 15%).";
        ac.operationalExplanation = exp.str();
        ac.addTimelineEntry(simTimeSec_, "Committed to " + destAp.code + " inside hazard (D_orig=" + to_string(static_cast<int>(dOriginal)) + " km, no zigzag)");
        logEventAndPersist("WEATHER", "INFO", ac.callsign, exp.str());
    } else {
        ac.hazardState = "INSIDE_HAZARD";
        ac.hazardActionTaken = "WARNING: Neither original destination nor outside diversion is currently feasible.";
        ac.operationalExplanation = "UNRESOLVED HAZARD CONFLICT for " + ac.callsign + ": destination " + destAp.code +
            " is infeasible inside " + wx.name + " and no feasible outside diversion airport is reachable.";
        ac.addTimelineEntry(simTimeSec_, "WARNING: No feasible destination-in-hazard option found");
    }
}

// Detects aircraft inside severe weather hazards, runs mathematical destination-in-hazard
// comparison when destination is also inside the hazard (eliminating star/zigzag loops!),
// and manages landing -> refuelling -> resuming journey for fuel-diverted flights.
void SimulationEngine::checkHazardsAndFuel(double dtSec) {
    for (auto& ac : fleet_) {
        // 1. Refuelling progression & automatic resumption to original destination
        if (ac.refuellingRemainingSec > 0.0) {
            ac.refuellingRemainingSec = max(0.0, ac.refuellingRemainingSec - dtSec);
            double progress = 1.0 - (ac.refuellingRemainingSec / DEFAULT_REFUELLING_DURATION_SEC);
            ac.fuelPercent = min(100.0, max(ac.fuelPercent, 20.0 + progress * 80.0));
            ac.fuelStatus = "Refuelling";

            if (ac.refuellingRemainingSec <= 0.0) {
                ac.fuelPercent = 100.0;
                ac.emergency = EmergencyType::NONE;
                ac.emergencyPriority = "NONE";
                ac.emergencyDescription.clear();
                ac.emergencyDiversionReason.clear();
                ac.diversionExplanation.clear();
                ac.diversionCandidates.clear();
                ac.isFuelDiversion = false;
                ac.hazardState = "NONE";
                ac.hazardDecisionLockedForId.clear();
                ac.fuelStatus = "Ready to Resume";

                string divAirport = ac.destination;
                string resumeDest = (ac.originalDestination.empty() || ac.originalDestination == divAirport)
                    ? ac.origin
                    : ac.originalDestination;
                ac.addTimelineEntry(simTimeSec_, "Refuelling completed at " + divAirport + " (100% fuel)");

                // Enforce MANDATORY PRE-DEPARTURE SAFETY GATE before resuming journey after refuelling
                const Airport* resOrig = nullptr;
                const Airport* resDest = nullptr;
                for (const auto& ap : airports_) {
                    if (ap.code == divAirport) resOrig = &ap;
                    if (ap.code == resumeDest) resDest = &ap;
                }
                if (resOrig && resDest) {
                    DepartureValidationResult depVal = validateDepartureFeasibility(ac, *resOrig, *resDest);
                    ac.lastDepartureValidation = depVal;
                    if (!depVal.approved) {
                        ac.origin = divAirport;
                        ac.destination = resumeDest;
                        ac.status = AircraftStatus::TAXIING;
                        ac.speedKts = 0.0;
                        ac.altitudeFt = 0.0;
                        ac.updateFlightLevel();
                        ac.operationalExplanation = "POST-REFUEL DEPARTURE BLOCKED (" + depVal.decision + "): " + depVal.reason;
                        ac.addTimelineEntry(simTimeSec_, "Departure held at " + divAirport + ": " + depVal.decision);
                        ac.updateFuelMetrics();
                        continue;
                    }
                }

                RouteResult onward = RoutePlanner::findShortestPathAStar(graph_, divAirport, resumeDest, 440.0);
                if (onward.found && onward.points.size() >= 2) {
                    ac.currentRoutingSource = divAirport;
                    ac.destination = resumeDest;
                    ac.routeWaypoints = onward.waypoints;
                    ac.routePoints = onward.points;
                    ac.currentWaypointIndex = 1;
                    ac.status = AircraftStatus::CLIMBING;
                    ac.altitudeFt = 6000.0;
                    ac.targetAltitudeFt = 32000.0;
                    ac.speedKts = 435.0;
                    ac.previousRoutePoints.clear();
                    ac.previousRouteWaypoints.clear();
                    ac.fuelStatus = "Sufficient";
                    ac.operationalExplanation = "Aircraft " + ac.callsign + " completed refuelling at " +
                        divAirport + " (100% fuel) and resumed its journey (" + ac.origin + " -> " + resumeDest + ").";
                    ac.addTimelineEntry(simTimeSec_, "Resumed journey from " + divAirport + " to " + resumeDest + " with 100% fuel");
                    logEventAndPersist("ROUTING", "INFO", ac.callsign, ac.operationalExplanation);
                }
            }
            ac.updateFuelMetrics();
            continue;
        }

        if (!ac.isAirborne()) continue;

        // 2. Fuel feasibility check
        ac.updateFuelMetrics();
        if (!ac.routeFuelFeasible && !ac.isFuelDiversion && ac.emergency == EmergencyType::NONE) {
            triggerFuelDiversion(ac, "Insufficient fuel remaining to reach " + ac.destination + " with reserve.");
        }

        // 3. Weather hazard check (handles ALL AVOID and PROHIBITED weather cells, including Heavy Rain & Thunderstorms)
        bool insideAnyAvoidOrProhibited = false;
        for (const auto& wx : weatherZones_) {
            if (!wx.active) continue;
            string enf = wx.enforcementCategory();
            if (enf != "AVOID" && enf != "PROHIBITED") continue;
            double distToCenter = distanceKm(ac.position, wx.center);
            if (distToCenter < wx.radiusKm) {
                insideAnyAvoidOrProhibited = true;

                // If we already committed a mathematical decision for this hazard, DO NOT re-trigger or zigzag!
                if (ac.hazardDecisionLockedForId == wx.id) {
                    break;
                }

                // Check if the aircraft's destination airport is ALSO inside this same hazard zone
                const Airport* destAp = nullptr;
                for (const auto& ap : airports_) {
                    if (ap.code == ac.destination) {
                        destAp = &ap;
                        break;
                    }
                }
                if (destAp && distanceKm(destAp->position, wx.center) <= wx.radiusKm) {
                    evaluateDestinationInHazard(ac, wx, *destAp);
                    break;
                }

                // Complete-journey-cost weather exit when destination is OUTSIDE the hazard:
                // Evaluates 8 symmetric compass boundary exits using ACTUAL A* graph routes,
                // FULL-SEGMENT weather validation (zero re-entry!), and FUEL FEASIBILITY before activation!
                if (ac.hazardState != "EVACUATING_HAZARD") {
                    ac.hazardDecisionLockedForId = wx.id;
                    ac.activeHazardName = wx.name;
                    ac.activeHazardType = enf;

                    // Never remain in HOLDING while evacuating a hazard!
                    if (ac.status == AircraftStatus::HOLDING) {
                        transitionAircraftStatus(
                            ac,
                            AircraftStatus::EN_ROUTE,
                            "SimulationEngine::checkHazardsAndFuel",
                            "Released from HOLDING to execute weather-avoidance route"
                        );
                    }

                    const vector<pair<string, double>> compassExits = {
                        {"North (0°)",   0.0},
                        {"NE (45°)",    45.0},
                        {"East (90°)",  90.0},
                        {"SE (135°)",  135.0},
                        {"South (180°)",180.0},
                        {"SW (225°)",  225.0},
                        {"West (270°)",270.0},
                        {"NW (315°)",  315.0}
                    };

                    WeatherManager::applyWeatherToGraph(graph_, weatherZones_);

                    struct EvalCandidate {
                        ExitRouteCandidate meta;
                        vector<GeoPoint> pts;
                        GeoPoint exitPt;
                    };

                    vector<EvalCandidate> allEvals;
                    const auto& allNodes = graph_.getNodes();

                    for (const auto& ce : compassExits) {
                        GeoPoint candExit = movePointKm(wx.center, ce.second, wx.radiusKm + 15.0);
                        EvalCandidate bestForExit;
                        bestForExit.exitPt = candExit;
                        bestForExit.meta.label = ce.first;
                        bestForExit.meta.dToExitKm = distanceKm(ac.position, candExit);
                        bestForExit.meta.dTotalKm = 1e18;
                        bestForExit.meta.weatherValid = false;
                        bestForExit.meta.fuelFeasible = false;
                        bestForExit.meta.reason = "Rejected: No hazard-free onward graph path from this exit.";

                        // Evaluate EVERY safe graph waypoint outside wx whose segment (candExit -> wp) is hazard-free!
                        for (const auto& kv : allNodes) {
                            if (kv.second.restricted) continue;
                            if (distanceKm(kv.second.position, wx.center) <= wx.radiusKm) continue;
                            if (WeatherManager::segmentIntersectsZone(candExit, kv.second.position, wx)) continue;
                            if (!graph_.hasNode(ac.destination)) continue;

                            RouteResult onward = RoutePlanner::findShortestPathAStar(
                                graph_, kv.first, ac.destination, ac.speedKts
                            );
                            if (!onward.found || onward.points.empty()) continue;

                            // Build clean onward polyline starting from candExit, pruning any backward/redundant first node
                            vector<GeoPoint> onwardPts = onward.points;
                            vector<string> onwardWps = onward.waypoints;
                            while (onwardPts.size() >= 2 &&
                                   distanceKm(candExit, onwardPts[1]) < distanceKm(onwardPts[0], onwardPts[1]) &&
                                   !WeatherManager::segmentIntersectsZone(candExit, onwardPts[1], wx)) {
                                onwardPts.erase(onwardPts.begin());
                                if (onwardWps.size() >= 2) onwardWps.erase(onwardWps.begin());
                            }

                            vector<GeoPoint> fullPts = {ac.position, candExit};
                            for (const auto& p : onwardPts) fullPts.push_back(p);

                            // Strict full-segment validation: every segment from candExit -> destination must clear AVOID/PROHIBITED zones!
                            bool weatherClean = !WeatherManager::routeIntersectsHazard(fullPts, weatherZones_, 1);
                            if (!weatherClean) continue;

                            double dOnward = 0.0;
                            for (size_t i = 1; i + 1 < fullPts.size(); ++i) {
                                dOnward += distanceKm(fullPts[i], fullPts[i + 1]);
                            }
                            double dTotal = bestForExit.meta.dToExitKm + dOnward;

                            if (dTotal < bestForExit.meta.dTotalKm) {
                                bestForExit.pts = fullPts;
                                bestForExit.meta.exitWpId = onwardWps.front();
                                bestForExit.meta.dOnwardKm = dOnward;
                                bestForExit.meta.dTotalKm = dTotal;
                                bestForExit.meta.fuelRequiredPct = (dTotal / 100.0) * ac.fuelBurnRatePer100Km;
                                bestForExit.meta.fuelRemainingPct = ac.fuelPercent - bestForExit.meta.fuelRequiredPct;
                                bestForExit.meta.weatherValid = true;
                                bestForExit.meta.fuelFeasible = (bestForExit.meta.fuelRemainingPct >= ac.safetyReservePercent);
                                bestForExit.meta.waypoints = {"EXIT-" + ce.first.substr(0, ce.first.find(' '))};
                                for (const auto& w : onwardWps) bestForExit.meta.waypoints.push_back(w);
                                bestForExit.meta.reason = bestForExit.meta.fuelFeasible
                                    ? "Valid hazard-free complete route"
                                    : "Rejected: Fuel remaining below safety reserve";
                            }
                        }

                        allEvals.push_back(bestForExit);
                    }

                    // Sort all 8 evaluated exits: valid & fuel-feasible first, then lowest complete distance D_total
                    sort(allEvals.begin(), allEvals.end(),
                        [](const EvalCandidate& a, const EvalCandidate& b) {
                            bool aOk = a.meta.weatherValid && a.meta.fuelFeasible;
                            bool bOk = b.meta.weatherValid && b.meta.fuelFeasible;
                            if (aOk != bOk) return aOk;
                            if (a.meta.weatherValid != b.meta.weatherValid) return a.meta.weatherValid;
                            return a.meta.dTotalKm < b.meta.dTotalKm;
                        });

                    // Identify nearest exit by first-segment distance for transparent comparison
                    const EvalCandidate* nearestExit = nullptr;
                    for (const auto& e : allEvals) {
                        if (e.meta.weatherValid && (!nearestExit || e.meta.dToExitKm < nearestExit->meta.dToExitKm)) {
                            nearestExit = &e;
                        }
                    }

                    // Preserve previous remaining route and check whether it intersected weather
                    vector<GeoPoint> prevRem = {ac.position};
                    double prevRemDist = 0.0;
                    for (size_t k = ac.currentWaypointIndex; k < ac.routePoints.size(); ++k) {
                        prevRemDist += distanceKm(prevRem.back(), ac.routePoints[k]);
                        prevRem.push_back(ac.routePoints[k]);
                    }
                    ac.previousRouteIntersectsWeather = WeatherManager::routeIntersectsHazard(prevRem, weatherZones_, 0);
                    ac.previousRemainingDistanceKm = prevRemDist;

                    bool foundValidFeasible = !allEvals.empty() &&
                                              allEvals.front().meta.weatherValid &&
                                              allEvals.front().meta.fuelFeasible;

                    if (foundValidFeasible) {
                        allEvals.front().meta.selected = true;
                        allEvals.front().meta.reason = "SELECTED: Lowest complete hazard-free & fuel-feasible distance.";

                        ac.exitCandidates.clear();
                        for (const auto& e : allEvals) {
                            if (e.meta.dTotalKm < 1e17) ac.exitCandidates.push_back(e.meta);
                        }

                        const auto& winner = allEvals.front();
                        ac.previousRoutePoints = prevRem;
                        ac.previousRouteWaypoints.assign(
                            ac.routeWaypoints.begin() + min(ac.currentWaypointIndex, ac.routeWaypoints.size() - 1),
                            ac.routeWaypoints.end()
                        );

                        ac.hazardState = "EVACUATING_HAZARD";
                        ac.routeWaypoints = winner.meta.waypoints;
                        ac.routePoints = winner.pts;
                        ac.currentWaypointIndex = 1;
                        ac.headingDeg = bearingDegrees(ac.position, winner.exitPt);
                        ac.activeRouteIntersectsWeather = WeatherManager::routeIntersectsHazard(winner.pts, weatherZones_, 1);
                        ac.updateFuelMetrics();

                        ostringstream oss;
                        oss << fixed << setprecision(1);
                        oss << winner.meta.label << " exit selected for " << ac.callsign << " (" << ac.origin
                            << " -> " << ac.destination << ") to clear " << wx.name << " (" << enf << "). "
                            << "D_exit=" << winner.meta.dToExitKm << " km + D_onward=" << winner.meta.dOnwardKm
                            << " km = D_total=" << winner.meta.dTotalKm << " km (fuel req "
                            << winner.meta.fuelRequiredPct << "%, rem " << winner.meta.fuelRemainingPct << "%).";
                        if (nearestExit && nearestExit->meta.label != winner.meta.label) {
                            oss << " Although " << nearestExit->meta.label << " was closer to the aircraft ("
                                << nearestExit->meta.dToExitKm << " km), its complete journey ("
                                << nearestExit->meta.dTotalKm << " km) was longer.";
                        }
                        ac.hazardActionTaken = "Evacuating via " + winner.meta.label + " (" +
                                               to_string(static_cast<int>(winner.meta.dTotalKm)) + " km total, weather-clear).";
                        ac.operationalExplanation = oss.str();
                        ac.addTimelineEntry(simTimeSec_, "Selected " + winner.meta.label + " exit -> " + winner.meta.exitWpId + " (" + to_string(static_cast<int>(winner.meta.dTotalKm)) + " km, 0 weather intersections)");
                        logEventAndPersist("WEATHER", "WARNING", ac.callsign, oss.str());
                    } else {
                        ac.exitCandidates.clear();
                        for (const auto& e : allEvals) {
                            if (e.meta.dTotalKm < 1e17) ac.exitCandidates.push_back(e.meta);
                        }
                        double bestD = (!allEvals.empty() && allEvals.front().meta.dTotalKm < 1e17) ? allEvals.front().meta.dTotalKm : 0.0;
                        double bestReq = (!allEvals.empty()) ? allEvals.front().meta.fuelRequiredPct : 0.0;
                        ostringstream reason;
                        reason << fixed << setprecision(1);
                        reason << "Best weather-clear route to " << ac.destination << " (" << static_cast<int>(bestD)
                               << " km, needs " << bestReq << "% fuel) violates the " << ac.safetyReservePercent
                               << "% safety reserve.";
                        triggerFuelDiversion(ac, reason.str());
                    }
                }
                break;
            }
        }

        // Transition from EVACUATING_HAZARD -> HAZARD_CLEARED once strictly outside all AVOID/PROHIBITED zones
        if (!insideAnyAvoidOrProhibited && ac.hazardState == "EVACUATING_HAZARD") {
            ac.hazardState = "HAZARD_CLEARED";
            ac.hazardActionTaken = "Exited weather hazard; continuing onward route clear of hazard.";
            ac.addTimelineEntry(simTimeSec_, "Hazard cleared — continuing onward to " + ac.destination);
        }
    }
}

EmergencyResponsePlan SimulationEngine::declareEmergency(
    const string& aircraftId,
    EmergencyType type,
    const string& description
) {
    lock_guard<recursive_mutex> lock(mutex_);
    EmergencyResponsePlan plan;
    auto it = aircraftIndex_.find(aircraftId);
    if (it == aircraftIndex_.end()) {
        plan.summary = "Aircraft not found.";
        return plan;
    }

    Aircraft& ac = fleet_[it->second];
    ac.holding.active = false;
    plan = EmergencyManager::handleEmergency(ac, type, airports_, weatherZones_, simTimeSec_, description);
    emergencyPlans_.push_back(plan);
    if (emergencyPlans_.size() > 30) emergencyPlans_.erase(emergencyPlans_.begin());

    // Dispatch Airport Emergency Ground Staff (ARFF / Medical / Ops) without double-booking
    string targetAp = !plan.selectedAirportCode.empty() ? plan.selectedAirportCode : ac.destination;
    auto teamDispatch = OperationalRuleEngine::dispatchEmergencyTeams(emergencyTeams_, targetAp, ac, simTimeSec_);
    ac.addTimelineEntry(simTimeSec_, "GROUND STAFF: " + teamDispatch.summary);
    logEventAndPersist("GROUND", "WARNING", targetAp, teamDispatch.summary);

    logEventAndPersist("EMERGENCY", "CRITICAL", ac.callsign, plan.summary);
    recordDecisionAndPersist(
        "In-flight emergency: " + emergencyToString(type),
        ac.callsign,
        "Multi-Factor Airport Suitability Ranking + Priority Runway Scheduling",
        "Divert to " + plan.selectedAirportCode + " RWY " + plan.assignedRunwayId,
        plan.summary,
        "Evaluated " + to_string(plan.rankedAirports.size()) + " open airports by distance, runway length, weather, ARFF",
        plan.diverted ? "Diversion & priority landing slot confirmed" : "Diversion failed"
    );
    refreshNetworkStatistics();
    refreshAlerts();
    return plan;
}

// Evaluates a proposed emergency destination against the currently active emergency diversion
// across all 15 operational, fuel, route-weather, airport-weather, NOTAM, runway, capacity, and ARFF factors.
EmergencyDiversionProposal SimulationEngine::proposeEmergencyDiversion(
    const string& aircraftId,
    const string& proposedDestination,
    const string& adminId
) {
    lock_guard<recursive_mutex> lock(mutex_);
    EmergencyDiversionProposal prop;
    prop.aircraftId = aircraftId;
    prop.adminId = adminId.empty() ? "ATC-ADMIN" : adminId;
    prop.simTimeSec = simTimeSec_;

    auto it = aircraftIndex_.find(aircraftId);
    if (it == aircraftIndex_.end()) {
        prop.decision = "REJECTED";
        prop.reason = "MANUAL REROUTE REJECTED: Aircraft '" + aircraftId + "' not found.";
        return prop;
    }

    // Always refresh live weather, NOTAMs, runway suitability, and load before comparing!
    WeatherManager::updateWeatherLifecycles(weatherZones_, simTimeSec_);
    NotamManager::updateNotamLifecycles(notams_, simTimeSec_);
    WeatherManager::applyWeatherToAirports(airports_, weatherZones_);
    WeatherManager::applyWeatherToGraph(graph_, weatherZones_);
    refreshNetworkStatistics();

    Aircraft& ac = fleet_[it->second];
    prop.validRequest = true;
    prop.callsign = ac.callsign;
    prop.emergencyType = emergencyToString(ac.emergency);
    ac.proposedAdminDestination = proposedDestination;

    string curDestCode = !ac.emergencyDiversionDestination.empty()
        ? ac.emergencyDiversionDestination
        : ac.destination;

    // Build weather- and NOTAM-validated evaluation graph for route checks
    AirspaceGraph evalGraph = graph_;
    evalGraph.resetDynamicPenalties();
    for (const auto& kv : evalGraph.getNodes()) {
        evalGraph.setNodeRestricted(kv.first, false, "");
    }
    for (const auto& n : notams_) {
        if (!n.isEffectiveAt(simTimeSec_)) continue;
        if (n.enforcement == NotamEnforcement::PROHIBITED && evalGraph.hasNode(n.targetId)) {
            evalGraph.setNodeRestricted(n.targetId, true, n.description);
        }
    }
    vector<WeatherZone> activeWx;
    for (const auto& z : weatherZones_) {
        if (z.isValidAt(simTimeSec_)) activeWx.push_back(z);
    }
    WeatherManager::applyWeatherToGraph(evalGraph, activeWx);

    auto segmentHitsProhibitedWx = [&](const GeoPoint& a, const GeoPoint& b) {
        for (const auto& z : activeWx) {
            if (z.severity >= 0.85 && WeatherManager::segmentIntersectsZone(a, b, z)) return true;
        }
        return false;
    };

    auto evalAirportForEmergency = [&](const Airport& ap) -> EmergencyCandidateEval {
        EmergencyCandidateEval ev;
        ev.airportCode = ap.code;
        ev.airportName = ap.name;
        ev.arffLevel = ap.emergencyServiceLevel;
        ev.activeInbound = ap.activeInboundCount;
        ev.capacity = ap.capacity;
        ev.airportOpen = !ap.manuallyClosed;

        // 1. Airport manual closure
        if (ap.manuallyClosed) {
            ev.reason = "Airport " + ap.code + " is manually closed (" + ap.unavailabilityReason() + ")";
            return ev;
        }

        // 2. Active NOTAM restrictions on airport or all runways
        int notamBlockedRwys = 0;
        for (const auto& n : notams_) {
            if (!n.isEffectiveAt(simTimeSec_)) continue;
            if (n.targetId == ap.code && n.enforcement == NotamEnforcement::PROHIBITED && !ap.isProtectedEmergencyHub) {
                ev.notamOk = false;
                ev.reason = "Active PROHIBITED NOTAM " + n.id + " closes " + ap.code;
                return ev;
            }
        }
        for (const auto& rwy : ap.runways) {
            bool blocked = rwy.closedByNotam;
            if (!blocked) {
                for (const auto& n : notams_) {
                    if (!n.isEffectiveAt(simTimeSec_)) continue;
                    if ((n.category == NotamCategory::RUNWAY_CLOSURE || n.category == NotamCategory::RUNWAY_MAINTENANCE) &&
                        n.targetId == rwy.id && !rwy.isProtectedEmergencyRunway) {
                        blocked = true;
                        break;
                    }
                }
            }
            if (blocked) notamBlockedRwys++;
        }
        if (!ap.runways.empty() && notamBlockedRwys >= static_cast<int>(ap.runways.size())) {
            ev.notamOk = false;
            ev.reason = "All runways at " + ap.code + " are closed by active NOTAM";
            return ev;
        }

        // 3. Airport weather suitability (prohibited weather, crosswind, visibility)
        double worstWindKts = 8.0, worstWindDir = 270.0, worstVisKm = 10.0;
        double airportWxSev = 0.0;
        for (const auto& z : activeWx) {
            if (distanceKm(ap.position, z.center) <= z.radiusKm) {
                airportWxSev = max(airportWxSev, z.severity);
                if (z.severity >= 0.85) {
                    ev.airportWeatherOk = false;
                    ev.reason = "PROHIBITED weather (" + z.name + ") active at " + ap.code;
                    return ev;
                }
                if (z.windSpeedKts > worstWindKts) {
                    worstWindKts = z.windSpeedKts;
                    worstWindDir = z.windDirectionDeg;
                }
                if (z.visibilityKm < worstVisKm) worstVisKm = z.visibilityKm;
            }
        }

        // 4. Suitable runway availability & length
        int minReqRunwayM = (ac.aircraftType.find("777") != string::npos || ac.aircraftType.find("350") != string::npos)
            ? 2600 : 2000;
        string rwyFail;
        for (const auto& rwy : ap.runways) {
            if (!rwy.available || rwy.underMaintenance || rwy.closedByNotam) continue;
            if (rwy.computeCrosswindKts(worstWindKts, worstWindDir) > rwy.maxCrosswindKts) {
                rwyFail = "Crosswind exceeds runway " + rwy.id + " limit";
                continue;
            }
            if (worstVisKm < rwy.minVisibilityKm) {
                rwyFail = "Visibility below runway " + rwy.id + " minimum";
                continue;
            }
            if (rwy.lengthMeters < minReqRunwayM) {
                rwyFail = "Runway " + rwy.id + " too short (" + to_string(rwy.lengthMeters) + "m < " + to_string(minReqRunwayM) + "m)";
                continue;
            }
            ev.usableRunways++;
            ev.maxRunwayLengthM = max(ev.maxRunwayLengthM, rwy.lengthMeters);
        }
        if (ev.usableRunways <= 0) {
            ev.airportWeatherOk = rwyFail.find("Crosswind") == string::npos && rwyFail.find("Visibility") == string::npos;
            ev.reason = rwyFail.empty() ? ("No suitable operational runway at " + ap.code) : rwyFail;
            return ev;
        }

        // 5. Airport capacity check
        if (ap.activeInboundCount >= ap.capacity * 2) {
            ev.reason = "Airport " + ap.code + " arrival capacity exhausted";
            return ev;
        }

        // 6. Route & en-route PROHIBITED weather check (always starts from ac.position!)
        double speedKts = max(340.0, ac.speedKts);
        double directDist = distanceKm(ac.position, ap.position);
        bool directHitsProhib = segmentHitsProhibitedWx(ac.position, ap.position);

        if (!directHitsProhib) {
            ev.routeWaypoints = {"POS", ap.code};
            ev.routePoints = {ac.position, ap.position};
            ev.distanceKm = directDist;
            ev.routeWeatherClear = true;
        } else {
            // Direct path crosses PROHIBITED weather -> must find a genuinely clear graph path!
            string startWp;
            double bestStartDist = 1e18;
            for (const auto& kv : evalGraph.getNodes()) {
                if (kv.second.restricted) continue;
                if (segmentHitsProhibitedWx(ac.position, kv.second.position)) continue;
                double d = distanceKm(ac.position, kv.second.position);
                if (d < bestStartDist) { bestStartDist = d; startWp = kv.first; }
            }
            bool foundClear = false;
            if (!startWp.empty() && evalGraph.hasNode(ap.code)) {
                RouteResult gr = RoutePlanner::findShortestPathAStar(evalGraph, startWp, ap.code, speedKts);
                if (gr.found && !gr.points.empty()) {
                    vector<GeoPoint> pts = {ac.position};
                    for (const auto& p : gr.points) pts.push_back(p);
                    bool anyProhib = false;
                    for (size_t i = 0; i + 1 < pts.size(); ++i) {
                        if (segmentHitsProhibitedWx(pts[i], pts[i + 1])) { anyProhib = true; break; }
                    }
                    if (!anyProhib) {
                        foundClear = true;
                        ev.routeWaypoints = gr.waypoints;
                        ev.routePoints = pts;
                        double dSum = 0.0;
                        for (size_t i = 0; i + 1 < pts.size(); ++i) dSum += distanceKm(pts[i], pts[i + 1]);
                        ev.distanceKm = dSum;
                    }
                }
            }
            if (!foundClear) {
                ev.routeWeatherClear = false;
                ev.distanceKm = directDist;
                ev.reason = "Route to " + ap.code + " intersects PROHIBITED weather with no clear alternative";
                return ev;
            }
        }

        // 7. ETA & Fuel feasibility check
        ev.etaMin = (ev.distanceKm / (speedKts * 1.852)) * 60.0;
        ev.requiredFuelPct = (ev.distanceKm / 100.0) * ac.fuelBurnRatePer100Km;
        ev.remainingFuelPct = ac.fuelPercent - ev.requiredFuelPct;
        ev.fuelWithReserve = (ev.remainingFuelPct >= ac.safetyReservePercent);
        ev.fuelReachable = (ev.remainingFuelPct >= DEFAULT_MIN_EMERGENCY_LANDING_FUEL_PCT);

        if (!ev.fuelReachable) {
            ostringstream oss;
            oss << fixed << setprecision(1)
                << "Insufficient fuel for " << ap.code << " (" << ev.distanceKm << " km needs "
                << ev.requiredFuelPct << "%, leaving " << ev.remainingFuelPct << "% < "
                << DEFAULT_MIN_EMERGENCY_LANDING_FUEL_PCT << "% minimum landing fuel)";
            ev.reason = oss.str();
            return ev;
        }

        // 8. Multi-factor Emergency Suitability Score (higher = better)
        // Weights ETA/distance, fuel margin, ARFF/emergency match, runway availability, weather, and congestion!
        double etaWeight = (ac.emergency == EmergencyType::FIRE_SMOKE ||
                            ac.emergency == EmergencyType::ENGINE_FAILURE ||
                            ac.emergency == EmergencyType::FORCED_LANDING) ? 2.2 : 1.5;
        double fuelWeight = (ac.emergency == EmergencyType::LOW_FUEL) ? 2.5 : 1.0;
        double arffWeight = (ac.emergency == EmergencyType::FIRE_SMOKE ||
                             ac.emergency == EmergencyType::MEDICAL) ? 4.0 : 2.0;

        double loadRatio = static_cast<double>(ap.activeInboundCount) / max(1, ap.capacity);
        double score = 100.0
            - (ev.etaMin * etaWeight)
            + (min(ev.remainingFuelPct, 50.0) * 0.6 * fuelWeight)
            + (ev.fuelWithReserve ? 15.0 : -20.0)
            + (ev.arffLevel * arffWeight)
            + (ev.usableRunways * 6.0)
            + (ev.maxRunwayLengthM >= 3200 ? 5.0 : 0.0)
            - (airportWxSev * 35.0)
            - (loadRatio * 25.0);

        ev.feasible = true;
        ev.suitabilityScore = score;
        ostringstream ok;
        ok << fixed << setprecision(1)
           << "Feasible: " << ev.distanceKm << " km (ETA " << ev.etaMin << " min), "
           << ev.remainingFuelPct << "% fuel rem, " << ev.usableRunways << " rwy(s), ARFF "
           << ev.arffLevel << ", score " << ev.suitabilityScore;
        ev.reason = ok.str();
        return ev;
    };

    const Airport* curAp = nullptr;
    const Airport* propAp = nullptr;
    for (const auto& ap : airports_) {
        if (ap.code == curDestCode) curAp = &ap;
        if (ap.code == proposedDestination) propAp = &ap;
    }

    if (curAp) prop.currentEval = evalAirportForEmergency(*curAp);
    if (!propAp) {
        prop.decision = "REJECTED";
        prop.reason = "MANUAL REROUTE REJECTED: Proposed destination '" + proposedDestination + "' does not exist.";
        return prop;
    }
    prop.proposedEval = evalAirportForEmergency(*propAp);

    // CASE F: Administrator proposes the currently active emergency destination -> idempotent no-op!
    if (proposedDestination == curDestCode && prop.currentEval.feasible) {
        prop.decision = "NO_OP_ALREADY_ACTIVE";
        prop.reason = "Aircraft " + ac.callsign + " is already on an active feasible emergency diversion to " +
            curDestCode + "; no duplicate reroute created.";
        return prop;
    }

    // CASE C: Proposed destination is closed, has no suitable runway, prohibited weather, or NOTAM blocked
    if (!prop.proposedEval.feasible) {
        prop.decision = "REJECTED";
        prop.reason = "MANUAL REROUTE REJECTED (" + proposedDestination + " unsuitable): " + prop.proposedEval.reason + ".";
        // If current emergency destination ALSO became unsuitable (Case D), find best alternative fallback!
        if (!prop.currentEval.feasible) {
            double bestAltScore = -1e18;
            for (const auto& cand : airports_) {
                if (cand.code == curDestCode || cand.code == proposedDestination) continue;
                auto cev = evalAirportForEmergency(cand);
                if (cev.feasible && cev.suitabilityScore > bestAltScore) {
                    bestAltScore = cev.suitabilityScore;
                    prop.recommendedFallbackCode = cand.code;
                }
            }
            if (!prop.recommendedFallbackCode.empty()) {
                prop.reason += " Current diversion " + curDestCode + " is also unsuitable; recommended feasible hub: " +
                    prop.recommendedFallbackCode + ".";
            }
        } else {
            prop.reason += " Keeping active emergency diversion to " + curDestCode + ".";
        }
        return prop;
    }

    // CASE D: Current emergency destination has become unsuitable while proposed destination IS feasible -> ACCEPT!
    if (!prop.currentEval.feasible) {
        prop.decision = "ACCEPTED";
        prop.reason = "EMERGENCY DIVERSION REPLACED: Previous emergency destination " + curDestCode +
            " became unsuitable (" + prop.currentEval.reason + "). Accepted feasible diversion to " +
            proposedDestination + " (" + prop.proposedEval.reason + ").";
        return prop;
    }

    // CASE E: Critically low fuel -> never allow abandoning a safe closer emergency airport for a worse fuel margin!
    bool criticallyLowFuel = (ac.emergency == EmergencyType::LOW_FUEL) ||
                             (ac.fuelPercent < ac.safetyReservePercent + 10.0) ||
                             (!prop.proposedEval.fuelWithReserve && prop.currentEval.fuelWithReserve);
    if (criticallyLowFuel && prop.proposedEval.remainingFuelPct < prop.currentEval.remainingFuelPct - 2.0) {
        prop.decision = "REJECTED";
        ostringstream oss;
        oss << fixed << setprecision(1)
            << "MANUAL REROUTE REJECTED (Fuel Priority): Critically low fuel (" << ac.fuelPercent
            << "%). Existing emergency diversion to " << curDestCode << " leaves "
            << prop.currentEval.remainingFuelPct << "% fuel vs only " << prop.proposedEval.remainingFuelPct
            << "% for " << proposedDestination << ". Keeping " << curDestCode << ".";
        prop.reason = oss.str();
        return prop;
    }

    // CASE B vs CASE A: Compare composite multi-factor suitability score!
    if (prop.proposedEval.suitabilityScore > prop.currentEval.suitabilityScore + 2.0) {
        prop.decision = "ACCEPTED";
        ostringstream oss;
        oss << fixed << setprecision(1)
            << "EMERGENCY DIVERSION AUTHORIZED: " << proposedDestination << " (score "
            << prop.proposedEval.suitabilityScore << ", " << prop.proposedEval.distanceKm << " km, ETA "
            << prop.proposedEval.etaMin << " min, " << prop.proposedEval.remainingFuelPct
            << "% fuel rem) is demonstrably more suitable than " << curDestCode << " (score "
            << prop.currentEval.suitabilityScore << ", " << prop.currentEval.distanceKm << " km).";
        prop.reason = oss.str();
    } else {
        prop.decision = "REJECTED";
        ostringstream oss;
        oss << fixed << setprecision(1)
            << "MANUAL REROUTE REJECTED: Existing emergency diversion to " << curDestCode
            << " (score " << prop.currentEval.suitabilityScore << ", " << prop.currentEval.distanceKm
            << " km, ETA " << prop.currentEval.etaMin << " min, " << prop.currentEval.remainingFuelPct
            << "% fuel rem) is the more suitable feasible option compared to " << proposedDestination
            << " (score " << prop.proposedEval.suitabilityScore << ", " << prop.proposedEval.distanceKm
            << " km, ETA " << prop.proposedEval.etaMin << " min, " << prop.proposedEval.remainingFuelPct
            << "% fuel rem).";
        prop.reason = oss.str();
    }
    return prop;
}

// Authorizes a proposed emergency destination change after live revalidation under mutex lock.
// Always records a full EmergencyDiversionAudit entry; never alters active route on rejection.
RerouteResult SimulationEngine::authorizeEmergencyDiversion(
    const string& aircraftId,
    const string& proposedDestination,
    const string& algorithm,
    const string& adminId
) {
    lock_guard<recursive_mutex> lock(mutex_);
    RerouteResult out;
    out.aircraftId = aircraftId;
    out.algorithm = (algorithm == "Dijkstra") ? "Dijkstra" : "A*";
    out.mode = "emergency_diversion";
    out.requestedDestination = proposedDestination;

    // Live revalidation inside lock (catches airport/weather changes between proposal and authorization!)
    EmergencyDiversionProposal prop = proposeEmergencyDiversion(aircraftId, proposedDestination, adminId);

    auto it = aircraftIndex_.find(aircraftId);
    if (it == aircraftIndex_.end()) {
        out.ok = false;
        out.rejected = true;
        out.httpStatus = 404;
        out.reason = prop.reason;
        return out;
    }

    Aircraft& ac = fleet_[it->second];
    out.callsign = ac.callsign;
    string prevDest = !ac.emergencyDiversionDestination.empty() ? ac.emergencyDiversionDestination : ac.destination;

    EmergencyDiversionAudit audit;
    audit.aircraftId = ac.id;
    audit.emergencyType = emergencyToString(ac.emergency);
    audit.previousDestination = prevDest;
    audit.proposedDestination = proposedDestination;
    audit.position = ac.position;
    audit.remainingFuelPct = ac.fuelPercent;
    audit.previousFeasible = prop.currentEval.feasible;
    audit.proposedFeasible = prop.proposedEval.feasible;
    audit.previousSuitabilityScore = prop.currentEval.suitabilityScore;
    audit.proposedSuitabilityScore = prop.proposedEval.suitabilityScore;
    audit.decision = prop.decision;
    audit.reason = prop.reason;
    audit.adminId = prop.adminId;
    audit.simTimeSec = simTimeSec_;
    audit.newActiveDestination = (prop.decision == "ACCEPTED") ? proposedDestination : prevDest;

    ac.emergencyRerouteAuditLog.push_back(audit);
    if (ac.emergencyRerouteAuditLog.size() > 25) {
        ac.emergencyRerouteAuditLog.erase(ac.emergencyRerouteAuditLog.begin());
    }

    if (prop.decision == "NO_OP_ALREADY_ACTIVE") {
        out.ok = true;
        out.changed = false;
        out.httpStatus = 200;
        out.activeDestination = prevDest;
        out.newRoute = ac.routeWaypoints;
        out.newRoutePoints = ac.routePoints;
        out.distanceKm = ac.activeRouteDistanceKm;
        out.fuelFeasible = prop.currentEval.fuelWithReserve;
        out.estimatedFuelRequiredPct = prop.currentEval.requiredFuelPct;
        out.estimatedRemainingFuelPct = prop.currentEval.remainingFuelPct;
        out.reason = prop.reason;
        logEventAndPersist("EMERGENCY", "INFO", ac.callsign,
            "[ADMIN AUDIT " + prop.adminId + "] NO_OP: " + prop.reason);
        return out;
    }

    if (prop.decision == "REJECTED") {
        // STRICT INVARIANT: Rejected proposal MUST NOT alter ac.destination, ac.routePoints, or heading!
        ac.failedCandidateReasons[proposedDestination] = prop.reason;
        ac.addTimelineEntry(simTimeSec_, "MANUAL REROUTE REJECTED (" + proposedDestination + "): kept " + prevDest);
        logEventAndPersist("EMERGENCY", "WARNING", ac.callsign,
            "[ADMIN AUDIT " + prop.adminId + "] " + prop.reason);
        recordDecisionAndPersist(
            "Manual emergency reroute proposed (" + prevDest + " -> " + proposedDestination + ")",
            ac.callsign,
            "15-Factor Emergency Diversion Priority Assessment",
            "REJECTED (kept " + prevDest + ")",
            prop.reason,
            "Compared " + prevDest + " vs " + proposedDestination + " on fuel, ETA, weather, NOTAMs, runways, ARFF",
            "Active emergency diversion to " + prevDest + " preserved unchanged"
        );

        out.ok = false;
        out.changed = false;
        out.rejected = true;
        out.httpStatus = 409;
        out.activeDestination = prevDest;
        out.rejectionReason = prop.reason;
        out.reason = prop.reason;
        out.newRoute = ac.routeWaypoints;
        out.newRoutePoints = ac.routePoints;
        out.distanceKm = ac.activeRouteDistanceKm;
        return out;
    }

    // ACCEPTED: Preserve previous remaining emergency route, start new route strictly from ac.position!
    vector<GeoPoint> prevRem = {ac.position};
    vector<string> prevRemWps;
    double prevRemDist = 0.0;
    if (!ac.routePoints.empty()) {
        size_t fromIdx = min(ac.currentWaypointIndex, ac.routePoints.size() - 1);
        for (size_t k = fromIdx; k < ac.routePoints.size(); ++k) {
            prevRemDist += distanceKm(prevRem.back(), ac.routePoints[k]);
            prevRem.push_back(ac.routePoints[k]);
        }
    }
    if (!ac.routeWaypoints.empty()) {
        size_t fromWp = min(ac.currentWaypointIndex, ac.routeWaypoints.size() - 1);
        prevRemWps.assign(ac.routeWaypoints.begin() + fromWp, ac.routeWaypoints.end());
    }
    ac.previousRoutePoints = prevRem;
    ac.previousRouteWaypoints = prevRemWps;
    ac.previousRemainingDistanceKm = prevRemDist;

    // Release old airport's emergency teams and dispatch teams at the newly authorized emergency destination
    OperationalRuleEngine::releaseEmergencyTeams(emergencyTeams_, ac.id, simTimeSec_);
    auto teamRes = OperationalRuleEngine::dispatchEmergencyTeams(emergencyTeams_, proposedDestination, ac, simTimeSec_);

    if (ac.originalDestination.empty()) ac.originalDestination = prevDest;
    ac.destination = proposedDestination;
    ac.emergencyDiversionDestination = proposedDestination;
    ac.currentDiversionDecision = "EMERGENCY_DIVERT_" + proposedDestination;
    ac.routeWaypoints = prop.proposedEval.routeWaypoints;
    ac.routePoints = prop.proposedEval.routePoints;
    ac.currentWaypointIndex = min<size_t>(1, ac.routePoints.size() - 1);
    if (ac.routePoints.size() >= 2) {
        ac.headingDeg = bearingDegrees(ac.position, ac.routePoints[ac.currentWaypointIndex]);
    }
    ac.holding.active = false;
    ac.requiresAtcReview = false;
    ac.atcReviewReason.clear();
    ac.adminRerouteCount++;
    ac.lastRouteDecisionTimeSec = simTimeSec_;
    ac.diversionExplanation = prop.reason;
    ac.operationalExplanation = prop.reason + " " + teamRes.summary;
    ac.addTimelineEntry(simTimeSec_, "EMERGENCY DIVERSION AUTHORIZED: " + prevDest + " -> " + proposedDestination);
    ac.updateFuelMetrics();
    refreshNetworkStatistics();
    refreshAlerts();

    logEventAndPersist("EMERGENCY", "INFO", ac.callsign,
        "[ADMIN AUDIT " + prop.adminId + "] ACCEPTED: " + prop.reason);
    recordDecisionAndPersist(
        "Manual emergency reroute authorized (" + prevDest + " -> " + proposedDestination + ")",
        ac.callsign,
        "15-Factor Emergency Diversion Priority Assessment",
        "ACCEPTED -> " + proposedDestination,
        prop.reason,
        "Compared " + prevDest + " vs " + proposedDestination + " on fuel, ETA, weather, NOTAMs, runways, ARFF",
        "Route updated from current position; previous " + prevDest + " route preserved; " + teamRes.summary
    );

    out.ok = true;
    out.changed = true;
    out.httpStatus = 200;
    out.activeDestination = proposedDestination;
    out.divertedAirportCode = proposedDestination;
    out.previousRoute = prevRemWps;
    out.previousDistanceKm = prevRemDist;
    out.newRoute = ac.routeWaypoints;
    out.newRoutePoints = ac.routePoints;
    out.distanceKm = prop.proposedEval.distanceKm;
    out.fuelFeasible = prop.proposedEval.fuelWithReserve;
    out.estimatedFuelRequiredPct = prop.proposedEval.requiredFuelPct;
    out.estimatedRemainingFuelPct = prop.proposedEval.remainingFuelPct;
    out.reason = prop.reason;
    return out;
}

string SimulationEngine::getProtectedHubCode() const {
    lock_guard<recursive_mutex> lock(mutex_);
    for (const auto& ap : airports_) {
        if (ap.isProtectedEmergencyHub) return ap.code;
    }
    return "KHI";
}

int SimulationEngine::computeArrivalPriority(const Aircraft& ac) const {
    if (ac.emergency == EmergencyType::FIRE_SMOKE ||
        ac.emergency == EmergencyType::ENGINE_FAILURE ||
        ac.emergency == EmergencyType::FORCED_LANDING ||
        ac.emergency == EmergencyType::CABIN_PRESSURE) {
        return 100; // 1. Immediate critical emergency
    }
    if (ac.emergency == EmergencyType::LOW_FUEL ||
        ac.estimatedRemainingFuelPct < ac.safetyReservePercent) {
        return 90;  // 2. Fuel emergency with insufficient holding margin
    }
    if (ac.emergency != EmergencyType::NONE) {
        return 75;  // 3. Other declared emergencies
    }
    return 10;      // 4. Normal arrivals
}

int SimulationEngine::countHoldingAtAirport(const string& airportCode) const {
    int cnt = 0;
    string holdFix = airportCode + "-HOLD";
    for (const auto& other : fleet_) {
        if (other.status == AircraftStatus::HOLDING &&
            (other.destination == airportCode || other.holding.holdingFixId == holdFix)) {
            cnt++;
        }
    }
    return cnt;
}

// Priority 3, 4 & 5: Validates airport & exclusive runway reservation via RunwayConflictGuard.
// Returns true ONLY when an exclusive non-overlapping runway slot is granted.
// Otherwise assigns separated holding (or diverts if holding capacity/fuel is exceeded).
bool SimulationEngine::tryApproveLandingOrHold(Aircraft& ac, Airport& destAp) {
    if (!destAp.isOperational() || destAp.availableRunwayCount() <= 0) {
        ac.operationalExplanation = "Landing rejected at " + destAp.code + ": " + destAp.unavailabilityReason();
        if (!ac.requiresAtcReview) {
            executeCoordinatedMassDiversion(destAp);
        }
        return false;
    }

    // Attempt exclusive runway reservation across all operational runways at destAp
    double earliestSafeSlot = 1e18;
    string earliestRunwayId;
    for (auto& rwy : destAp.runways) {
        rwy.pruneExpiredOccupancies(simTimeSec_);
        if (!rwy.isOperational()) continue;

        ClearanceRequest req;
        req.actorId = ac.id;
        req.actorLabel = ac.callsign;
        req.activity = RunwayActivityType::AIRCRAFT_LANDING;
        req.requestedStartSec = simTimeSec_;
        req.durationSec = 45.0;

        ClearanceDecision dec = RunwayConflictGuard::requestRunwayClearance(rwy, req, 30.0);
        if (dec.granted) {
            ac.assignedRunwayId = dec.runwayId;
            ac.scheduledSlotTimeSec = dec.grantedStartSec;
            runwayDecisions_.push_back(dec);
            if (runwayDecisions_.size() > 60) runwayDecisions_.erase(runwayDecisions_.begin());
            return true;
        }
        if (dec.suggestedSafeStartSec < earliestSafeSlot) {
            earliestSafeSlot = dec.suggestedSafeStartSec;
            earliestRunwayId = rwy.id;
        }
    }

    // All operational runways are currently occupied -> NEVER land on top of another aircraft!
    int stackIdx = countHoldingAtAirport(destAp.code);
    double waitSec = max(60.0, (earliestSafeSlot < 1e17 ? earliestSafeSlot - simTimeSec_ : 90.0));

    // If holding stack capacity is exceeded, evaluate diversion to another operational airport
    if (stackIdx >= MAX_HOLDING_STACK_PER_AIRPORT) {
        logEventAndPersist("HOLDING", "WARNING", ac.callsign,
            "Holding stack capacity (" + to_string(MAX_HOLDING_STACK_PER_AIRPORT) + ") exceeded at " +
            destAp.code + " — evaluating diversion.");
        triggerFuelDiversion(ac, "Holding capacity exceeded at " + destAp.code);
        return false;
    }

    // Assign separated holding fix & vertical RVSM holding level (1,000 ft stack separation)
    GeoPoint fixPos = movePointKm(destAp.position, 280.0 + (stackIdx * 25.0), 18.0 + (stackIdx * 3.0));
    string holdReason = "Runway " + (earliestRunwayId.empty() ? destAp.code : earliestRunwayId) +
        " occupied; awaiting next safe landing slot at T+" + to_string(static_cast<int>(simTimeSec_ + waitSec)) + "s";

    // For normal flights, run full OperationalRuleEngine holding + fuel check
    if (ac.emergency == EmergencyType::NONE) {
        auto hRes = OperationalRuleEngine::evaluateHoldingRequest(
            ac, destAp.code + "-HOLD", fixPos, holdReason, simTimeSec_, waitSec
        );
        if (hRes.approved) {
            hRes.assignment.assignedAltitudeFt = 8000.0 + (stackIdx * 1000.0);
            ac.holding = hRes.assignment;
            ac.altitudeFt = hRes.assignment.assignedAltitudeFt;
            ac.targetAltitudeFt = hRes.assignment.assignedAltitudeFt;
            ac.updateFlightLevel();
            ac.scheduledSlotTimeSec = simTimeSec_ + waitSec;
            transitionAircraftStatus(ac, AircraftStatus::HOLDING, "SimulationEngine::tryApproveLandingOrHold", holdReason);
            ac.operationalExplanation = hRes.audit.reason;
        } else if (hRes.recommendDiversion) {
            triggerFuelDiversion(ac, hRes.audit.reason);
        }
    } else {
        // Emergency aircraft still cannot land on an occupied runway (priority never permits unsafe runway overlap)
        ac.scheduledSlotTimeSec = simTimeSec_ + waitSec;
        ac.operationalExplanation = "Emergency flight " + ac.callsign + " sequenced for priority landing on " +
            earliestRunwayId + " at T+" + to_string(static_cast<int>(simTimeSec_ + waitSec)) + "s (runway currently occupied).";
    }
    return false;
}

// Coordinated batch mass diversion with capacity balancing and infinite-loop protection
MassDiversionReport SimulationEngine::executeCoordinatedMassDiversion(const Airport& closedAp) {
    MassDiversionReport rep;
    rep.closedAirportCode = closedAp.code;
    rep.closureReason = closedAp.unavailabilityReason();

    vector<size_t> airborneIndices;
    for (size_t i = 0; i < fleet_.size(); ++i) {
        Aircraft& ac = fleet_[i];
        // Grounded aircraft at closed airport remain safely parked (never teleported!)
        if ((ac.status == AircraftStatus::LANDED || ac.status == AircraftStatus::SCHEDULED) &&
            (ac.origin == closedAp.code || ac.destination == closedAp.code)) {
            rep.groundedPreservedCount++;
            continue;
        }
        // Departing / taxiing aircraft at closed airport are held/delayed safely on ground
        if (ac.status == AircraftStatus::TAXIING && ac.origin == closedAp.code) {
            ac.speedKts = 0.0;
            ac.operationalExplanation = "Departure delayed: origin airport " + closedAp.code + " is closed (" + rep.closureReason + ").";
            rep.departingDelayedCount++;
            continue;
        }
        // Airborne inbound aircraft headed to the closed airport
        if (ac.isAirborne() && ac.destination == closedAp.code) {
            airborneIndices.push_back(i);
        }
    }

    rep.airborneAffectedCount = static_cast<int>(airborneIndices.size());

    // Priority-order affected airborne flights (Critical Emergency > Low Fuel > Other Emergency > Normal)
    sort(airborneIndices.begin(), airborneIndices.end(),
        [this](size_t a, size_t b) {
            int pa = computeArrivalPriority(fleet_[a]);
            int pb = computeArrivalPriority(fleet_[b]);
            if (pa != pb) return pa > pb;
            return fleet_[a].fuelPercent < fleet_[b].fuelPercent;
        });

    // Track coordinated inbound load across all candidate airports so traffic is distributed
    unordered_map<string, int> plannedLoad;
    for (const auto& ap : airports_) {
        plannedLoad[ap.code] = ap.activeInboundCount;
    }

    int slotOffsetIdx = 0;
    for (size_t idx : airborneIndices) {
        Aircraft& ac = fleet_[idx];

    // Record failed destination + reason to prevent A -> B -> A oscillation
        ac.failedCandidateReasons[closedAp.code] = rep.closureReason;
        if (find(ac.previousDiversionDestinations.begin(), ac.previousDiversionDestinations.end(), closedAp.code) ==
            ac.previousDiversionDestinations.end()) {
            ac.previousDiversionDestinations.push_back(closedAp.code);
        }
        if (find(ac.failedCandidateAirports.begin(), ac.failedCandidateAirports.end(), closedAp.code) ==
            ac.failedCandidateAirports.end()) {
            ac.failedCandidateAirports.push_back(closedAp.code);
        }

        // Bounded reroute count -> REQUIRES_ATC_REVIEW
        if (ac.rerouteCount >= MAX_AUTO_REROUTES) {
            ac.requiresAtcReview = true;
            ac.atcReviewReason = "Maximum automatic reroutes (" + to_string(MAX_AUTO_REROUTES) +
                ") reached during disruption — REQUIRES_ATC_REVIEW.";
            ac.currentDiversionDecision = "REQUIRES_ATC_REVIEW";
            ac.operationalExplanation = ac.atcReviewReason;
            ac.addTimelineEntry(simTimeSec_, "REQUIRES_ATC_REVIEW: max automatic reroute limit reached");
            logEventAndPersist("ALERT", "CRITICAL", ac.callsign, ac.atcReviewReason);
            rep.requiresReviewCount++;
            continue;
        }

        // Evaluate all operational candidate airports via shared validateDestinationFeasibility
        const Airport* bestAp = nullptr;
        double bestScore = 1e18;
        const Airport* protectedFallback = nullptr;

        for (const auto& cand : airports_) {
            if (cand.code == closedAp.code) continue;
            int deltaLoad = max(0, plannedLoad[cand.code] - cand.activeInboundCount);
            auto check = validateDestinationFeasibility(ac, cand, deltaLoad);
            if (!check.feasible) {
                ac.failedCandidateReasons[cand.code] = check.reason;
                continue;
            }

            if (cand.isProtectedEmergencyHub) {
                protectedFallback = &cand;
            }

            // Anti-oscillation: never re-select a previously rejected airport unless it's the protected fallback
            bool previouslyRejected = (find(ac.previousDiversionDestinations.begin(),
                ac.previousDiversionDestinations.end(), cand.code) != ac.previousDiversionDestinations.end());
            if (previouslyRejected) continue;

            if (check.score < bestScore) {
                bestScore = check.score;
                bestAp = &cand;
            }
        }

        // Fallback to PROTECTED_EMERGENCY_HUB if no other fresh operational airport is feasible
        if (!bestAp && protectedFallback) {
            bestAp = protectedFallback;
        }

        if (!bestAp) {
            ac.requiresAtcReview = true;
            ac.atcReviewReason = "CRITICAL: No operational reachable airport available for " + ac.callsign +
                " — REQUIRES_ATC_REVIEW (all airports unavailable or out of fuel range).";
            ac.operationalExplanation = ac.atcReviewReason;
            ac.addTimelineEntry(simTimeSec_, "REQUIRES_ATC_REVIEW: no operational diversion airport available");
            logEventAndPersist("ALERT", "CRITICAL", ac.callsign, ac.atcReviewReason);
            rep.requiresReviewCount++;
            continue;
        }

        // Preserve previous remaining route before diverting
        if (!ac.routePoints.empty()) {
            vector<GeoPoint> prevRem = {ac.position};
            for (size_t k = ac.currentWaypointIndex; k < ac.routePoints.size(); ++k) {
                prevRem.push_back(ac.routePoints[k]);
            }
            ac.previousRoutePoints = prevRem;
            ac.previousRouteWaypoints = ac.routeWaypoints;
        }
        if (ac.originalDestination.empty()) ac.originalDestination = ac.destination;

        ac.destination = bestAp->code;
        ac.routeWaypoints = {"POS", bestAp->code};
        ac.routePoints = {ac.position, bestAp->position};
        ac.currentWaypointIndex = 1;
        ac.headingDeg = bearingDegrees(ac.position, bestAp->position);
        ac.holding.active = false;
        ac.rerouteCount++;
        ac.lastRouteDecisionTimeSec = simTimeSec_;
        ac.scheduledSlotTimeSec = simTimeSec_ + (slotOffsetIdx++ * 75.0);
        ac.transitionTo(AircraftStatus::DIVERTED);
        ac.updateFuelMetrics();

        plannedLoad[bestAp->code]++;
        rep.assignedPerAirport[bestAp->code]++;
        rep.divertedCount++;

        ac.diversionExplanation = "Coordinated mass diversion from closed " + closedAp.code + " to " + bestAp->code +
            (bestAp->isProtectedEmergencyHub ? " [PROTECTED_EMERGENCY_HUB]" : "") +
            " (reroute #" + to_string(ac.rerouteCount) + ", staggered slot T+" +
            to_string(static_cast<int>(ac.scheduledSlotTimeSec)) + "s).";
        ac.operationalExplanation = ac.diversionExplanation;
        ac.addTimelineEntry(simTimeSec_, "Mass diversion: " + closedAp.code + " -> " + bestAp->code);
    }

    ostringstream sum;
    sum << "Airport " << closedAp.code << " closed (" << rep.closureReason << "): "
        << rep.airborneAffectedCount << " airborne affected, " << rep.divertedCount << " diverted across "
        << rep.assignedPerAirport.size() << " airport(s), " << rep.groundedPreservedCount
        << " grounded preserved, " << rep.departingDelayedCount << " departures delayed, "
        << rep.requiresReviewCount << " require ATC review.";
    rep.summary = sum.str();
    lastMassDiversion_ = rep;
    refreshNetworkStatistics();
    return rep;
}

// Evaluates Airport availability from runway states and manual closure flag.
// Rule: operational = (at least one usable runway) AND (not manually closed).
int SimulationEngine::evaluateAirportAvailability(Airport& ap, bool divertInboundIfUnavailable) {
    bool wasOperational = ap.open;
    bool nowOperational = ap.isOperational();
    ap.open = nowOperational;

    if (!nowOperational) {
        if (!ap.manuallyClosed) {
            ap.closureReason = "No operational runways (all runways under maintenance or closed by NOTAM)";
        }
        int divertedCount = 0;
        if (divertInboundIfUnavailable && wasOperational) {
            MassDiversionReport rep = executeCoordinatedMassDiversion(ap);
            divertedCount = rep.divertedCount;
            logEventAndPersist("AIRPORT", "CRITICAL", ap.code, rep.summary);
            recordDecisionAndPersist(
                "Airport unavailable at " + ap.code + " (" + ap.operationalStatus() + ")",
                ap.code,
                "Coordinated Batch Mass Diversion + Capacity Balancing + Loop Guard",
                "Diverted " + to_string(rep.divertedCount) + " airborne flights; preserved " +
                to_string(rep.groundedPreservedCount) + " grounded",
                ap.unavailabilityReason(),
                "Distributed arrivals across operational airports & protected emergency hub " + getProtectedHubCode(),
                rep.summary
            );
        }
        return divertedCount;
    }

    // Transitioned from unavailable back to operational
    ap.closureReason.clear();
    if (!wasOperational) {
        logEventAndPersist("AIRPORT", "INFO", ap.code,
            "Airport " + ap.code + " automatically returned to " + ap.operationalStatus() +
            " (" + to_string(ap.availableRunwayCount()) + "/" +
            to_string(ap.runways.size()) + " runways usable).");
    }
    return 0;
}

bool SimulationEngine::setAirportOpen(const string& airportCode, bool open, const string& reason, bool forceOverrideProtected) {
    lock_guard<recursive_mutex> lock(mutex_);
    for (auto& ap : airports_) {
        if (ap.code == airportCode) {
            // Protect PROTECTED_EMERGENCY_HUB from ordinary closure commands
            if (!open && ap.isProtectedEmergencyHub && !forceOverrideProtected) {
                string msg = "CLOSURE REFUSED: Airport " + ap.code +
                    " is designated PROTECTED_EMERGENCY_HUB (retaining emergency runway " +
                    ap.protectedEmergencyRunwayId + ") and cannot be closed by ordinary closure commands.";
                logEventAndPersist("AIRPORT", "WARNING", ap.code, msg);
                return false;
            }
            ap.manuallyClosed = !open;
            if (!open) {
                ap.closureReason = reason.empty() ? "Manually closed by ATC operator" : reason;
                if (ap.isProtectedEmergencyHub && forceOverrideProtected) {
                    logEventAndPersist("SYSTEM", "CRITICAL", ap.code,
                        "CRITICAL SYSTEM FAILURE: Protected emergency hub " + ap.code +
                        " manually disabled for testing — safe fallback landing capacity unavailable!");
                }
            } else {
                ap.closureReason.clear();
            }
            evaluateAirportAvailability(ap, !open);
            refreshAlerts();
            return true;
        }
    }
    return false;
}

bool SimulationEngine::setRunwayMaintenance(const string& runwayId, bool underMaintenance, double durationSec) {
    lock_guard<recursive_mutex> lock(mutex_);
    for (auto& ap : airports_) {
        for (auto& rwy : ap.runways) {
            if (rwy.id == runwayId) {
                if (underMaintenance && rwy.isProtectedEmergencyRunway) {
                    logEventAndPersist("RUNWAY", "WARNING", runwayId,
                        "MAINTENANCE REFUSED: Runway " + runwayId +
                        " is the designated emergency runway on PROTECTED_EMERGENCY_HUB (" + ap.code + ").");
                    return false;
                }
                rwy.underMaintenance = underMaintenance;
                rwy.maintenanceEndSec = underMaintenance ? (simTimeSec_ + durationSec) : 0.0;
                logEventAndPersist("RUNWAY", underMaintenance ? "WARNING" : "INFO", runwayId,
                    string("Runway ") + runwayId +
                    (underMaintenance ? " placed under maintenance." : " returned to service."));
                evaluateAirportAvailability(ap, underMaintenance);
                refreshAlerts();
                return true;
            }
        }
    }
    return false;
}

double SimulationEngine::getActualTickHz() const {
    lock_guard<recursive_mutex> lock(mutex_);
    return actualTickHz_;
}

bool SimulationEngine::toggleWeatherZone(const string& zoneId, bool active) {
    lock_guard<recursive_mutex> lock(mutex_);
    for (auto& z : weatherZones_) {
        if (z.id == zoneId) {
            z.cancelled = !active;
            if (active) {
                if (simTimeSec_ < z.startTimeSec || simTimeSec_ >= z.endTimeSec) {
                    z.startTimeSec = simTimeSec_;
                    z.endTimeSec = simTimeSec_ + 3600.0;
                }
                z.lastUpdatedSec = simTimeSec_;
            }
            z.updateLifecycle(simTimeSec_);
            NotamManager::checkRestrictions(notams_, simTimeSec_, graph_, airports_, sectors_, fleet_);
            WeatherManager::applyWeatherToGraph(graph_, weatherZones_);
            WeatherManager::applyWeatherToAirports(airports_, weatherZones_);
            logEventAndPersist("WEATHER", active ? "WARNING" : "INFO", z.id,
                z.name + (active ? " ACTIVATED." : " CANCELLED/DEACTIVATED."));
            refreshAlerts();
            return true;
        }
    }
    return false;
}

WeatherZone SimulationEngine::addWeatherZone(const WeatherZone& zone) {
    lock_guard<recursive_mutex> lock(mutex_);
    WeatherZone created = zone;
    if (created.id.empty()) {
        created.id = "WX-" + to_string(weatherZones_.size() + 1);
    }
    if (created.issueTimeSec <= 0.0) created.issueTimeSec = simTimeSec_;
    created.updateLifecycle(simTimeSec_);
    weatherZones_.push_back(created);
    WeatherManager::applyWeatherToGraph(graph_, weatherZones_);
    WeatherManager::applyWeatherToAirports(airports_, weatherZones_);
    logEventAndPersist("WEATHER", created.active ? "WARNING" : "INFO", created.id,
        "Weather event " + created.id + " (" + created.name + ") added [" +
        weatherLifecycleToString(created.lifecycleStatus) + "].");
    refreshAlerts();
    return created;
}

bool SimulationEngine::cancelWeatherZone(const string& zoneId) {
    return toggleWeatherZone(zoneId, false);
}

Notam SimulationEngine::addNotam(const Notam& notam) {
    lock_guard<recursive_mutex> lock(mutex_);
    Notam created = notam;
    if (created.id.empty()) {
        created.id = "NTM-" + to_string(nextNotamNum_++);
    }
    if (created.issueTimeSec <= 0.0) created.issueTimeSec = simTimeSec_;
    if (!created.replacesNotamId.empty()) {
        for (auto& existing : notams_) {
            if (existing.id == created.replacesNotamId) {
                existing.replaced = true;
                existing.replacedByNotamId = created.id;
                existing.updateLifecycle(simTimeSec_);
            }
        }
    }
    created.updateLifecycle(simTimeSec_);
    notams_.push_back(created);

    auto impact = NotamManager::checkRestrictions(notams_, simTimeSec_, graph_, airports_, sectors_, fleet_);
    WeatherManager::applyWeatherToGraph(graph_, weatherZones_);
    for (auto& ap : airports_) {
        evaluateAirportAvailability(ap, true);
    }
    logEventAndPersist("NOTAM", created.active ? "WARNING" : "INFO", created.id,
        "NOTAM " + created.id + " (" + created.targetId + ", " +
        notamLifecycleToString(created.lifecycleStatus) + "): " + created.description +
        " | Rerouted " + to_string(impact.affectedAircraftIds.size()) + " flight(s).");

    if (!impact.affectedAircraftIds.empty()) {
        recordDecisionAndPersist(
            "Active NOTAM restriction on " + created.targetId,
            created.targetId,
            "NOTAM Restriction Checker + A* Rerouting",
            "Rerouted " + to_string(impact.affectedAircraftIds.size()) + " affected flights",
            created.description,
            "Checked unrestricted corridors around " + created.targetId,
            "All affected routes updated clear of restricted zone"
        );
    }

    refreshAlerts();
    return created;
}

bool SimulationEngine::setNotamActive(const string& notamId, bool active) {
    lock_guard<recursive_mutex> lock(mutex_);
    for (auto& n : notams_) {
        if (n.id == notamId) {
            n.cancelled = !active;
            n.draft = false;
            if (active && (simTimeSec_ < n.startTimeSec || simTimeSec_ >= n.endTimeSec)) {
                n.startTimeSec = simTimeSec_;
                n.endTimeSec = simTimeSec_ + 3600.0;
            }
            n.updateLifecycle(simTimeSec_);
            auto impact = NotamManager::checkRestrictions(notams_, simTimeSec_, graph_, airports_, sectors_, fleet_);
            WeatherManager::applyWeatherToGraph(graph_, weatherZones_);
            for (auto& ap : airports_) {
                evaluateAirportAvailability(ap, true);
            }
            logEventAndPersist("NOTAM", active ? "WARNING" : "INFO", n.id,
                "NOTAM " + n.id + (active ? " ACTIVATED" : " CANCELLED/DEACTIVATED") +
                " [" + notamLifecycleToString(n.lifecycleStatus) +
                "] (affected flights: " + to_string(impact.affectedAircraftIds.size()) + ").");
            refreshAlerts();
            return true;
        }
    }
    return false;
}

bool SimulationEngine::cancelNotam(const string& notamId) {
    return setNotamActive(notamId, false);
}

HoldingDecisionResult SimulationEngine::assignHolding(
    const string& aircraftId,
    const string& fixId,
    const string& reason,
    double efcDurationSec
) {
    lock_guard<recursive_mutex> lock(mutex_);
    HoldingDecisionResult res;
    auto it = aircraftIndex_.find(aircraftId);
    if (it == aircraftIndex_.end()) {
        res.audit.reason = "Aircraft not found.";
        return res;
    }
    Aircraft& ac = fleet_[it->second];
    ac.updateFuelMetrics();

    string chosenFix = fixId;
    GeoPoint fixPos = ac.position;
    if (!chosenFix.empty() && graph_.hasNode(chosenFix)) {
        fixPos = graph_.getNode(chosenFix).position;
    } else if (graph_.hasNode(ac.destination)) {
        chosenFix = ac.destination + "-HOLD";
        fixPos = graph_.getNode(ac.destination).position;
    }

    res = OperationalRuleEngine::evaluateHoldingRequest(ac, chosenFix, fixPos, reason, simTimeSec_, efcDurationSec);
    if (res.approved) {
        ac.holding = res.assignment;
        transitionAircraftStatus(ac, AircraftStatus::HOLDING, "SimulationEngine::assignHolding", res.audit.reason);
        ac.operationalExplanation = res.audit.reason;
        recordDecisionAndPersist(
            res.audit.triggerEvent, ac.callsign, res.audit.applicableRule,
            res.audit.decision, res.audit.reason, res.audit.requiredConditions,
            res.audit.releaseCondition
        );
    } else if (res.recommendDiversion) {
        ac.holding = res.assignment;
        ac.holding.active = false;
        logEventAndPersist("HOLDING", "WARNING", ac.callsign, res.audit.reason);
        triggerFuelDiversion(ac, res.audit.reason);
    }
    refreshAlerts();
    return res;
}

bool SimulationEngine::releaseHolding(const string& aircraftId) {
    lock_guard<recursive_mutex> lock(mutex_);
    auto it = aircraftIndex_.find(aircraftId);
    if (it == aircraftIndex_.end()) return false;
    Aircraft& ac = fleet_[it->second];
    if (ac.status != AircraftStatus::HOLDING) return false;
    ac.holding.active = false;
    bool ok = transitionAircraftStatus(
        ac, AircraftStatus::APPROACH,
        "SimulationEngine::releaseHolding",
        "Operator/ATC cleared aircraft out of holding at " + ac.holding.holdingFixId
    );
    refreshAlerts();
    return ok;
}

DepartureValidationResult SimulationEngine::validateDepartureFeasibility(
    const Aircraft& ac,
    const Airport& originAirport,
    const Airport& destinationAirport
) const {
    return OperationalRuleEngine::validateDepartureFeasibility(
        ac, originAirport, destinationAirport,
        airports_, graph_, weatherZones_, notams_, simTimeSec_
    );
}

DepartureValidationResult SimulationEngine::validateDepartureFeasibility(const string& aircraftId) {
    lock_guard<recursive_mutex> lock(mutex_);
    DepartureValidationResult res;
    auto it = aircraftIndex_.find(aircraftId);
    if (it == aircraftIndex_.end()) {
        res.evaluated = true;
        res.approved = false;
        res.decision = "REQUIRES_ATC_REVIEW";
        res.failedCheck = "AIRCRAFT_LOOKUP";
        res.reason = "Aircraft not found.";
        return res;
    }
    Aircraft& ac = fleet_[it->second];
    const Airport* origAp = nullptr;
    const Airport* destAp = nullptr;
    for (const auto& ap : airports_) {
        if (ap.code == ac.origin) origAp = &ap;
        if (ap.code == ac.destination) destAp = &ap;
    }
    if (!origAp || !destAp) {
        res.evaluated = true;
        res.approved = false;
        res.decision = "REQUIRES_ATC_REVIEW";
        res.failedCheck = "AIRPORT_LOOKUP";
        res.reason = "Origin or destination airport not found.";
        ac.lastDepartureValidation = res;
        return res;
    }
    res = validateDepartureFeasibility(ac, *origAp, *destAp);
    ac.lastDepartureValidation = res;
    return res;
}

GroundRoutePlan SimulationEngine::dispatchGroundVehicle(const string& vehicleId, const string& targetNode) {
    lock_guard<recursive_mutex> lock(mutex_);
    GroundRoutePlan plan;
    for (auto& veh : groundVehicles_) {
        if (veh.id == vehicleId) {
            for (auto& ap : airports_) {
                if (ap.code == veh.airportCode) {
                    plan = groundManager_.planGroundRoute(veh, targetNode, ap, simTimeSec_);
                    if (plan.requiresRunwayCrossing) {
                        runwayDecisions_.push_back(plan.crossingDecision);
                        if (!plan.crossingDecision.granted) {
                            runwayIncursionsPrevented_++;
                            logEventAndPersist("RUNWAY", "CRITICAL", veh.callsign, plan.crossingDecision.reason);
                            recordDecisionAndPersist(
                                "Runway incursion risk on " + plan.crossingRunwayId,
                                veh.callsign,
                                "Runway Surface Conflict Guard (Interval Overlap)",
                                "BLOCKED runway crossing clearance",
                                plan.crossingDecision.reason,
                                "Computed earliest safe alternative crossing slot at T+" +
                                    to_string(static_cast<int>(plan.crossingDecision.suggestedSafeStartSec)) + "s",
                                "Incursion prevented; vehicle instructed to hold short"
                            );
                        } else {
                            logEventAndPersist("RUNWAY", "INFO", veh.callsign, plan.crossingDecision.reason);
                        }
                    }
                    refreshAlerts();
                    return plan;
                }
            }
        }
    }
    return plan;
}

ClearanceDecision SimulationEngine::testRunwayIncursionScenario() {
    lock_guard<recursive_mutex> lock(mutex_);
    // Signature Scenario B: Aircraft UAE324 landing on ISB-28L vs Fire Brigade FIRE-01 crossing
    Airport& isb = airports_[0];
    Runway& rwy28L = isb.runways[0];
    rwy28L.available = true;
    rwy28L.underMaintenance = false;
    rwy28L.closedByNotam = false;
    rwy28L.occupancies.clear();

    ClearanceRequest landingReq;
    landingReq.actorId = "AC-UAE324";
    landingReq.actorLabel = "UAE324 (B777 Landing)";
    landingReq.activity = RunwayActivityType::AIRCRAFT_LANDING;
    landingReq.requestedStartSec = simTimeSec_ + 20.0;
    landingReq.durationSec = 90.0;
    auto landingDec = RunwayConflictGuard::requestRunwayClearance(rwy28L, landingReq);
    runwayDecisions_.push_back(landingDec);

    GroundVehicle& fireTruck = groundVehicles_[0];
    fireTruck.currentNode = "FIRE-STN";
    GroundRoutePlan firePlan = groundManager_.planGroundRoute(fireTruck, "SOUTH-APRON", isb, simTimeSec_ + 35.0);
    runwayDecisions_.push_back(firePlan.crossingDecision);

    if (!firePlan.crossingDecision.granted) {
        runwayIncursionsPrevented_++;
        logEventAndPersist("RUNWAY", "CRITICAL", "FIRE-01", firePlan.crossingDecision.reason);
        recordDecisionAndPersist(
            "Aircraft landing vs Fire Brigade runway crossing conflict on ISB-28L",
            "FIRE-01 / UAE324",
            "Runway Surface Conflict Guard (Time-Interval Overlap)",
            "DENIED FIRE-01 crossing; HOLD SHORT RWY 28L",
            firePlan.crossingDecision.reason,
            "Evaluated active landing interval and computed safe crossing window at T+" +
                to_string(static_cast<int>(firePlan.crossingDecision.suggestedSafeStartSec)) + "s",
            "Runway incursion prevented"
        );
    }

    refreshAlerts();
    return firePlan.crossingDecision;
}

LoadBalanceReport SimulationEngine::runAirspaceLoadBalancer() {
    lock_guard<recursive_mutex> lock(mutex_);
    SectorManager::updateAircraftSectors(sectors_, fleet_, simTimeSec_);
    lastLoadBalance_ = AirspaceLoadBalancer::balanceAirspaceLoad(graph_, sectors_, fleet_);
    logEventAndPersist("SECTOR", "INFO", "LOAD-BALANCER", lastLoadBalance_.summary);
    if (lastLoadBalance_.reroutedAircraftCount > 0) {
        recordDecisionAndPersist(
            "Airspace sector capacity overload",
            "Overloaded Sectors",
            "Congestion-Weighted A* Load Balancing",
            "Rerouted " + to_string(lastLoadBalance_.reroutedAircraftCount) + " en-route flights",
            lastLoadBalance_.summary,
            "Evaluated adjacent under-utilized corridors",
            "Sector load redistributed"
        );
    }
    refreshAlerts();
    return lastLoadBalance_;
}

DelayAnalysisReport SimulationEngine::runCascadingDelayScenario(const string& flightId, double delayMin) {
    lock_guard<recursive_mutex> lock(mutex_);
    lastDelayReport_ = DelayPredictor::propagateAndRecover(
        DelayPredictor::buildDefaultFlightNetwork(), flightId, delayMin
    );
    logEventAndPersist("SCENARIO", "WARNING", flightId, lastDelayReport_.summary);
    recordDecisionAndPersist(
        "Cascading flight delay initiated by " + flightId,
        flightId,
        "Directed Dependency Graph + Kahn's Topological Sort",
        "Applied turnaround compression & standby tail recovery",
        lastDelayReport_.summary,
        "Compared unrecovered propagation vs express turnaround & tail swap",
        "Network delay reduced from " + to_string(static_cast<int>(lastDelayReport_.totalDelayBeforeRecoveryMin)) +
            "m to " + to_string(static_cast<int>(lastDelayReport_.totalDelayAfterRecoveryMin)) + "m"
    );
    return lastDelayReport_;
}

RouteResult SimulationEngine::compareRoute(const string& origin, const string& dest, const string& algorithm) {
    lock_guard<recursive_mutex> lock(mutex_);
    WeatherManager::applyWeatherToGraph(graph_, weatherZones_);
    if (algorithm == "Dijkstra") {
        return RoutePlanner::findShortestPathDijkstra(graph_, origin, dest, 450.0);
    }
    return RoutePlanner::findShortestPathAStar(graph_, origin, dest, 450.0);
}

TraversalResult SimulationEngine::runGraphTraversal(const string& startNode, const string& algorithm) {
    lock_guard<recursive_mutex> lock(mutex_);
    if (algorithm == "DFS") {
        return graph_.runDFS(startNode);
    }
    return graph_.runBFS(startNode);
}

const Aircraft* SimulationEngine::findAircraftById(const string& id) const {
    auto it = aircraftIndex_.find(id);
    if (it == aircraftIndex_.end()) return nullptr;
    return &fleet_[it->second];
}

void SimulationEngine::logEventAndPersist(
    const string& cat, const string& sev,
    const string& entity, const string& msg
) {
    eventLogger_.log(simTimeSec_, cat, sev, entity, msg);
    persistedEventCount_++;
    if (database_.isOpen() && !eventLogger_.getEvents().empty()) {
        database_.saveEvent(currentSessionId_, eventLogger_.getEvents().back());
    }
}

void SimulationEngine::recordDecisionAndPersist(
    const string& problem, const string& entity,
    const string& algo, const string& decision,
    const string& reason, const string& alts,
    const string& result
) {
    decisionExplainer_.recordDecision(simTimeSec_, problem, entity, algo, decision, reason, alts, result);
    if (database_.isOpen() && !decisionExplainer_.getDecisions().empty()) {
        database_.saveDecision(currentSessionId_, decisionExplainer_.getDecisions().back());
    }
}

string SimulationEngine::getCurrentSessionId() const {
    lock_guard<recursive_mutex> lock(mutex_);
    return currentSessionId_;
}

vector<SimulationSession> SimulationEngine::listSessions() const {
    lock_guard<recursive_mutex> lock(mutex_);
    return database_.listSessions();
}

vector<EventEntry> SimulationEngine::getSessionEvents(const string& sessionId) const {
    lock_guard<recursive_mutex> lock(mutex_);
    if (sessionId == currentSessionId_ || !database_.isOpen()) {
        return eventLogger_.getEvents();
    }
    return database_.getSessionEvents(sessionId);
}

vector<DecisionRecord> SimulationEngine::getSessionDecisions(const string& sessionId) const {
    lock_guard<recursive_mutex> lock(mutex_);
    if (sessionId == currentSessionId_ || !database_.isOpen()) {
        return decisionExplainer_.getDecisions();
    }
    return database_.getSessionDecisions(sessionId);
}

vector<StoredReplayFrame> SimulationEngine::getSessionReplayFrames(const string& sessionId) const {
    lock_guard<recursive_mutex> lock(mutex_);
    return database_.getSessionReplayFrames(sessionId);
}

bool SimulationEngine::deleteSession(const string& sessionId) {
    lock_guard<recursive_mutex> lock(mutex_);
    if (sessionId.empty() || sessionId == currentSessionId_) {
        return false; // Never delete the currently active session
    }
    return database_.deleteSession(sessionId);
}

} // namespace atc
