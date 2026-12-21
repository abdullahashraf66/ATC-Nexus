#pragma once

#include "models/aircraft.h"
#include "models/airport.h"
#include "algorithms/collision_detection.h"
#include "algorithms/conflict_resolution.h"
#include "core/database.h"
#include "managers/decision_explainer.h"
#include "algorithms/delay_prediction.h"
#include "managers/emergency_manager.h"
#include "managers/event_logger.h"
#include "algorithms/graph.h"
#include "managers/ground_movement.h"
#include "models/ground_vehicle.h"
#include "algorithms/load_balancer.h"
#include "models/notam.h"
#include "managers/notam_manager.h"
#include "managers/operational_rule_engine.h"
#include "algorithms/route_planner.h"
#include "algorithms/runway_conflict_guard.h"
#include "algorithms/runway_scheduler.h"
#include "models/sector.h"
#include "managers/sector_manager.h"
#include "models/weather.h"
#include "managers/weather_manager.h"

#include <mutex>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

namespace atc {

struct SimulationConfig {
    int initialAircraftCount = 120;
    unsigned int randomSeed = 42;
    double speedMultiplier = 1.0;
    double minHorizontalSepKm = 9.26;
    double minVerticalSepFt = 1000.0;
    bool autoResolveConflicts = true;
};

struct AlertItem {
    std::string id;
    std::string type;     // CONFLICT, WEATHER, RUNWAY, NOTAM, EMERGENCY, SECTOR
    std::string severity; // CRITICAL, WARNING, INFO
    std::string title;
    std::string detail;
    double simTimeSec = 0.0;
};

struct ScenarioRunResult {
    bool success = false;
    std::string scenarioId;
    std::string title;
    std::string summary;
    std::vector<std::string> steps;
};

struct MassDiversionReport {
    std::string closedAirportCode;
    std::string closureReason;
    int groundedPreservedCount = 0;
    int departingDelayedCount = 0;
    int airborneAffectedCount = 0;
    int divertedCount = 0;
    int requiresReviewCount = 0;
    std::unordered_map<std::string, int> assignedPerAirport;
    std::string summary;
};

struct NetworkStatistics {
    int totalAircraft = 0;
    int activeFlights = 0;           // Airborne unique aircraft
    int scheduledFlights = 0;        // Grounded SCHEDULED + TAXIING (not yet departed)
    int landedFlights = 0;           // Currently LANDED
    int arrivals = 0;                // Airborne in terminal arrival phase (APPROACH/DESCENDING/LANDING)
    int departures = 0;              // Airborne in departure phase (TAKEOFF/CLIMBING; excludes grounded TAXIING)
    int holding = 0;                 // Currently HOLDING
    int emergencies = 0;             // Active emergencies
    int diverted = 0;                // Active diverted flights
    int requiresReview = 0;          // Flights in REQUIRES_ATC_REVIEW
    int totalInboundAirborne = 0;    // Sum of all airports' activeInboundCount (== activeFlights)
    int totalOutboundAirborne = 0;   // Sum of all airports' activeOutboundCount (== activeFlights)
    int totalCompletedArrivals = 0;  // Sum of all airports' totalArrivals
    int totalCompletedDepartures = 0;// Sum of all airports' totalDepartures
};

struct DestinationFeasibilityResult {
    bool feasible = false;
    bool fuelWithReserve = false;
    bool fuelEmergencyReachable = false;
    double distanceKm = 0.0;
    double requiredFuelPct = 0.0;
    double remainingFuelPct = 0.0;
    double score = 1e18;
    std::string airportCode;
    std::string reason;
};

struct EmergencyCandidateEval {
    std::string airportCode;
    std::string airportName;
    bool feasible = false;
    bool airportOpen = false;
    bool routeWeatherClear = true;
    bool airportWeatherOk = true;
    bool notamOk = true;
    bool fuelWithReserve = false;
    bool fuelReachable = false;
    int usableRunways = 0;
    int maxRunwayLengthM = 0;
    int arffLevel = 0;
    int activeInbound = 0;
    int capacity = 25;
    double distanceKm = 0.0;
    double etaMin = 0.0;
    double requiredFuelPct = 0.0;
    double remainingFuelPct = 0.0;
    double suitabilityScore = -1e9;
    std::string reason;
    std::vector<std::string> routeWaypoints;
    std::vector<GeoPoint> routePoints;
};

struct EmergencyDiversionProposal {
    bool validRequest = false;
    std::string aircraftId;
    std::string callsign;
    std::string emergencyType;
    std::string decision; // ACCEPTED, REJECTED, NO_OP_ALREADY_ACTIVE
    std::string reason;
    std::string adminId = "ATC-ADMIN";
    double simTimeSec = 0.0;
    EmergencyCandidateEval currentEval;
    EmergencyCandidateEval proposedEval;
    std::string recommendedFallbackCode;
};

struct RerouteResult {
    bool ok = false;
    bool changed = false;
    bool rejected = false;
    bool fallbackApplied = false;
    bool requiresAtcReview = false;
    int httpStatus = 200;
    std::string aircraftId;
    std::string callsign;
    std::string algorithm;
    std::string mode = "alternative"; // "optimal" or "alternative"
    std::string routingSource;
    std::string requestedDestination;
    std::string activeDestination;
    std::string rejectionReason;
    std::vector<std::string> previousRoute;
    std::vector<std::string> newRoute;
    std::vector<GeoPoint> newRoutePoints;
    double previousDistanceKm = 0.0;
    double distanceKm = 0.0;
    int nodesExpanded = 0;
    double calculationTimeMs = 0.0;
    bool fuelFeasible = true;
    double estimatedFuelRequiredPct = 0.0;
    double estimatedRemainingFuelPct = 0.0;
    bool fuelDiverted = false;
    std::string divertedAirportCode;
    std::string reason;
};

class SimulationEngine {
public:
    SimulationEngine();
    ~SimulationEngine();

    void initialize(const SimulationConfig& config = SimulationConfig{}, const std::string& dbPath = "");
    void reset(const SimulationConfig& config);
    void completeCurrentSession();

    // Simulation lifecycle controls
    void start();
    void pause();
    void resume();
    void setSpeed(double multiplier);
    void step(double dtSec = 1.0);

    bool isRunning() const;
    double getSimTimeSec() const;
    SimulationConfig getConfig() const;

    // Traffic & network operations
    int generateAdditionalTraffic(int count);
    RerouteResult rerouteAircraft(
        const std::string& aircraftId,
        const std::string& algorithm = "A*",
        const std::string& mode = "alternative",
        const std::string& targetDestination = "",
        bool allowAutoFallback = true,
        const std::string& adminId = "ATC-ADMIN"
    );
    EmergencyDiversionProposal proposeEmergencyDiversion(
        const std::string& aircraftId,
        const std::string& proposedDestination,
        const std::string& adminId = "ATC-ADMIN"
    );
    RerouteResult authorizeEmergencyDiversion(
        const std::string& aircraftId,
        const std::string& proposedDestination,
        const std::string& algorithm = "A*",
        const std::string& adminId = "ATC-ADMIN"
    );
    DestinationFeasibilityResult validateDestinationFeasibility(
        const Aircraft& ac,
        const Airport& destAp,
        int extraPlannedLoad = 0
    ) const;
    NetworkStatistics computeNetworkStatistics();
    void refreshNetworkStatistics();
    bool setAircraftFuel(const std::string& aircraftId, double fuelPercent);
    std::vector<FuelDiversionCandidate> evaluateDiversionCandidates(const std::string& aircraftId) const;
    EmergencyResponsePlan declareEmergency(
        const std::string& aircraftId,
        EmergencyType type,
        const std::string& description = ""
    );
    bool setAirportOpen(const std::string& airportCode, bool open, const std::string& reason = "", bool forceOverrideProtected = false);
    bool setRunwayMaintenance(const std::string& runwayId, bool underMaintenance, double durationSec = 1800.0);
    const MassDiversionReport& getLastMassDiversionReport() const { return lastMassDiversion_; }
    std::string getProtectedHubCode() const;
    double getActualTickHz() const;

    // Weather & NOTAM operations
    bool toggleWeatherZone(const std::string& zoneId, bool active);
    WeatherZone addWeatherZone(const WeatherZone& zone);
    bool cancelWeatherZone(const std::string& zoneId);
    Notam addNotam(const Notam& notam);
    bool setNotamActive(const std::string& notamId, bool active);
    bool cancelNotam(const std::string& notamId);

    // Designated Holding operations (Operational Rule Engine)
    HoldingDecisionResult assignHolding(
        const std::string& aircraftId,
        const std::string& fixId = "",
        const std::string& reason = "Arrival sequencing / runway congestion",
        double efcDurationSec = 180.0
    );
    bool releaseHolding(const std::string& aircraftId);

    // Authoritative Pre-Departure Safety Gate
    DepartureValidationResult validateDepartureFeasibility(const std::string& aircraftId);
    DepartureValidationResult validateDepartureFeasibility(
        const Aircraft& ac,
        const Airport& originAirport,
        const Airport& destinationAirport
    ) const;

    // Ground & Runway Surface Conflict Guard
    GroundRoutePlan dispatchGroundVehicle(const std::string& vehicleId, const std::string& targetNode);
    ClearanceDecision testRunwayIncursionScenario();

    // Optimization & Intelligence triggers
    LoadBalanceReport runAirspaceLoadBalancer();
    DelayAnalysisReport runCascadingDelayScenario(const std::string& flightId, double delayMin);
    ScenarioRunResult runScenario(const std::string& scenarioId);

    // DSA Lab live algorithm runner
    RouteResult compareRoute(const std::string& origin, const std::string& dest, const std::string& algorithm);
    TraversalResult runGraphTraversal(const std::string& startNode, const std::string& algorithm);

    // Thread-safe state access (caller locks mutex via getMutex() or uses helper getters)
    std::recursive_mutex& getMutex() const { return mutex_; }

    const std::vector<Aircraft>& getAircraft() const { return fleet_; }
    const std::vector<Airport>& getAirports() const { return airports_; }
    const std::vector<Sector>& getSectors() const { return sectors_; }
    const std::vector<WeatherZone>& getWeatherZones() const { return weatherZones_; }
    const std::vector<Notam>& getNotams() const { return notams_; }
    const std::vector<GroundVehicle>& getGroundVehicles() const { return groundVehicles_; }
    const std::vector<EmergencyTeam>& getEmergencyTeams() const { return emergencyTeams_; }
    long long getSimEpochUtcSec() const { return simEpochUtcSec_; }
    const std::vector<ConflictInfo>& getActiveConflicts() const { return activeConflicts_; }
    const std::vector<AlertItem>& getAlerts() const { return alerts_; }
    const std::vector<EmergencyResponsePlan>& getEmergencyPlans() const { return emergencyPlans_; }
    const std::vector<ClearanceDecision>& getRunwayDecisions() const { return runwayDecisions_; }
    const AirspaceGraph& getAirspaceGraph() const { return graph_; }
    const AirspaceGraph& getTaxiwayGraph() const { return groundManager_.getTaxiwayGraph(); }
    const EventLogger& getEventLogger() const { return eventLogger_; }
    const DecisionExplainer& getDecisionExplainer() const { return decisionExplainer_; }
    const LoadBalanceReport& getLastLoadBalanceReport() const { return lastLoadBalance_; }
    const DelayAnalysisReport& getLastDelayReport() const { return lastDelayReport_; }
    const ScheduleComparison& getLastScheduleComparison() const { return lastScheduleComp_; }
    int getConflictsResolvedTotal() const { return conflictsResolvedTotal_; }
    int getRunwayIncursionsPrevented() const { return runwayIncursionsPrevented_; }

    // Session history & persistence APIs
    std::string getCurrentSessionId() const;
    std::vector<SimulationSession> listSessions() const;
    std::vector<EventEntry> getSessionEvents(const std::string& sessionId) const;
    std::vector<DecisionRecord> getSessionDecisions(const std::string& sessionId) const;
    std::vector<StoredReplayFrame> getSessionReplayFrames(const std::string& sessionId) const;
    bool deleteSession(const std::string& sessionId);

    const Aircraft* findAircraftById(const std::string& id) const;

private:
    mutable std::recursive_mutex mutex_;
    SimulationConfig config_;
    bool running_ = true;
    double simTimeSec_ = 0.0;
    double lastSnapshotSec_ = 0.0;
    std::mt19937 rng_;

    AirspaceGraph graph_;
    GroundMovementManager groundManager_;
    EventLogger eventLogger_;
    DecisionExplainer decisionExplainer_;
    Database database_;

    std::vector<Airport> airports_;
    std::vector<Sector> sectors_;
    std::vector<WeatherZone> weatherZones_;
    std::vector<Notam> notams_;
    std::vector<Aircraft> fleet_;
    std::unordered_map<std::string, size_t> aircraftIndex_; // Hash map for O(1) lookup
    std::vector<GroundVehicle> groundVehicles_;
    std::vector<EmergencyTeam> emergencyTeams_;
    long long simEpochUtcSec_ = 1797830400LL;

    std::vector<ConflictInfo> activeConflicts_;
    std::vector<AlertItem> alerts_;
    std::vector<EmergencyResponsePlan> emergencyPlans_;
    std::vector<ClearanceDecision> runwayDecisions_;

    LoadBalanceReport lastLoadBalance_;
    DelayAnalysisReport lastDelayReport_;
    ScheduleComparison lastScheduleComp_;
    MassDiversionReport lastMassDiversion_;

    int nextAircraftNum_ = 1;
    int nextNotamNum_ = 100;
    int conflictsResolvedTotal_ = 0;
    int runwayIncursionsPrevented_ = 0;

    std::string currentSessionId_;
    int sessionCounter_ = 0;
    int persistedEventCount_ = 0;
    double actualTickHz_ = 4.0;
    double lastTickWallMs_ = 0.0;

    void startNewSessionRecord();
    void persistSnapshotFrame();
    int evaluateAirportAvailability(Airport& ap, bool divertInboundIfUnavailable);
    MassDiversionReport executeCoordinatedMassDiversion(const Airport& closedAp);
    bool tryApproveLandingOrHold(Aircraft& ac, Airport& destAp);
    int computeArrivalPriority(const Aircraft& ac) const;
    int countHoldingAtAirport(const std::string& airportCode) const;
    void checkHazardsAndFuel(double dtSec);
    bool transitionAircraftStatus(
        Aircraft& ac,
        AircraftStatus nextStatus,
        const std::string& functionName,
        const std::string& triggerReason
    );
    void evaluateDestinationInHazard(Aircraft& ac, const WeatherZone& wx, const Airport& destAp);
    std::vector<FuelDiversionCandidate> computeFuelCandidatesForAircraft(const Aircraft& ac) const;
    bool triggerFuelDiversion(Aircraft& ac, const std::string& triggerReason);

    void setupAirports();
    void setupSectors();
    void setupAirspaceGraph();
    void setupDefaultWeatherAndNotams();
    void setupGroundVehicles();
    void spawnInitialFleet(int count);
    void rebuildAircraftIndex();
    void updateAircraftPhysics(double dtSec);
    void refreshAlerts();
    void logEventAndPersist(const std::string& cat, const std::string& sev,
                            const std::string& entity, const std::string& msg);
    void recordDecisionAndPersist(const std::string& problem, const std::string& entity,
                                  const std::string& algo, const std::string& decision,
                                  const std::string& reason, const std::string& alts,
                                  const std::string& result);
};

} // namespace atc
