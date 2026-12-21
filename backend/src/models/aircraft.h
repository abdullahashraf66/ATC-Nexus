#pragma once

#include "models/types.h"
#include <string>
#include <unordered_map>
#include <vector>

namespace atc {

// Configurable educational fuel & hazard decision parameters (easy to adjust during instructor demo)
// 2.8% per 100 km -> full 100% tank has ~3,570 km total range (~3,035 km with 15% reserve),
// covering regional routes like LHE->DXB (~2,200 km) cleanly while 15-20% low fuel triggers diversion.
constexpr double DEFAULT_FUEL_BURN_PCT_PER_100KM = 2.8;
constexpr double DEFAULT_FUEL_RESERVE_PCT = 15.0;
constexpr double DEFAULT_MIN_EMERGENCY_LANDING_FUEL_PCT = 3.0;
constexpr double DEFAULT_REFUELLING_DURATION_SEC = 20.0;
constexpr double MIN_DIVERSION_ADVANTAGE_PCT = 15.0; // Prefer diversion only if >= 15% shorter when orig is feasible
constexpr int MAX_AUTO_REROUTES = 3;                 // Bounded reroute limit to prevent infinite loops
constexpr int MAX_HOLDING_STACK_PER_AIRPORT = 8;     // Maximum separated holding stack levels per airport

struct FuelDiversionCandidate {
    std::string airportCode;
    std::string airportName;
    double distanceKm = 0.0;
    double estimatedFuelRequiredPct = 0.0;
    double estimatedRemainingFuelPct = 0.0;
    double safetyReservePct = DEFAULT_FUEL_RESERVE_PCT;
    bool airportOperational = false;
    int availableRunways = 0;
    bool notamRestricted = false;
    double weatherSeverity = 0.0;
    bool feasibleWithReserve = false;
    bool reachableEmergency = false;
    bool isOriginalDestination = false;
    bool selected = false;
    std::string statusReason; // Exact reason why selected or rejected
};

struct ExitRouteCandidate {
    std::string label;       // e.g., "North (0°)", "West (270°)"
    std::string exitWpId;
    double dToExitKm = 0.0;
    double dOnwardKm = 0.0;
    double dTotalKm = 0.0;
    double fuelRequiredPct = 0.0;
    double fuelRemainingPct = 0.0;
    bool weatherValid = false;
    bool fuelFeasible = false;
    bool selected = false;
    std::vector<std::string> waypoints;
    std::string reason;
};

// Designated holding pattern assignment (ICAO Doc 4444 / Doc 8168 inspired)
struct HoldingAssignment {
    bool active = false;
    std::string holdingFixId;
    GeoPoint fixPosition;
    double inboundCourseDeg = 280.0;
    std::string turnDirection = "RIGHT"; // Standard ICAO right-hand pattern
    double legDurationSec = 60.0;        // 60s <= 14,000 ft, 90s > 14,000 ft
    double assignedAltitudeFt = 12000.0;
    double enteredAtSec = 0.0;
    double expectedFurtherClearanceSec = 0.0;
    std::string reason;
    std::string releaseCondition;
    double fuelAllowancePct = 5.0;
    bool fuelFeasible = true;
};

// Mandatory Pre-Departure Safety Gate Result (Single Source of Truth for Backend & UI)
struct DepartureValidationResult {
    bool evaluated = false;
    bool approved = false;
    std::string decision = "APPROVED";
    std::string failedCheck;
    std::string reason;

    bool fuelPass = true;
    bool originAirportPass = true;
    bool originWeatherPass = true;
    bool originNotamPass = true;
    bool destinationAirportPass = true;
    bool destinationWeatherPass = true;
    bool destinationNotamPass = true;
    bool routePass = true;
    bool alternatePass = true;

    double requiredFuelPct = 0.0;
    double alternateFuelPct = 0.0;
    double totalRequiredFuelPct = 0.0;
    double availableFuelPct = 0.0;
    std::string selectedAlternateCode;
    double validatedAtSimTimeSec = 0.0;
};

// Complete audit entry for every manual emergency diversion proposal / authorization
struct EmergencyDiversionAudit {
    std::string aircraftId;
    std::string emergencyType;
    std::string previousDestination;
    std::string proposedDestination;
    GeoPoint position;
    double remainingFuelPct = 0.0;
    bool previousFeasible = false;
    bool proposedFeasible = false;
    double previousSuitabilityScore = 0.0;
    double proposedSuitabilityScore = 0.0;
    std::string decision; // ACCEPTED, REJECTED, NO_OP_ALREADY_ACTIVE
    std::string reason;
    std::string adminId = "ATC-ADMIN";
    double simTimeSec = 0.0;
    std::string newActiveDestination;
};

struct Aircraft {
    std::string id;
    std::string callsign;
    std::string aircraftType = "A320";

    // Three separate route-identity concepts:
    std::string origin;               // Original flight origin (preserved throughout journey)
    std::string currentRoutingSource; // Current waypoint/position used as source for latest reroute
    std::string destination;                 // Current confirmed operational destination
    std::string originalDestination;         // Original flight destination (preserved throughout journey)
    std::string emergencyDiversionDestination; // Active authoritative emergency diversion airport
    std::string proposedAdminDestination;    // Latest administrator-proposed destination

    GeoPoint position;
    double altitudeFt = 0.0;
    double targetAltitudeFt = 32000.0;
    double speedKts = 0.0;
    double headingDeg = 0.0;
    int flightLevel = 0;

    AircraftStatus status = AircraftStatus::SCHEDULED;
    EmergencyType emergency = EmergencyType::NONE;
    std::string emergencyPriority = "NONE"; // CRITICAL, HIGH, MEDIUM, NONE
    std::string emergencyDescription;
    std::string emergencyDiversionReason;
    std::vector<std::string> emergencyHistory; // Resolved historical emergency records
    std::vector<EmergencyDiversionAudit> emergencyRerouteAuditLog; // Audit log for manual emergency reroute requests
    HoldingAssignment holding;                 // Designated holding assignment (active only when justified)

    // Explainable fuel model
    double fuelPercent = 100.0;
    double fuelBurnRatePer100Km = DEFAULT_FUEL_BURN_PCT_PER_100KM;
    double safetyReservePercent = DEFAULT_FUEL_RESERVE_PCT;
    double estimatedFuelRequiredPct = 0.0;
    double estimatedRemainingFuelPct = 100.0;
    bool routeFuelFeasible = true;
    std::string fuelStatus = "Sufficient"; // Sufficient, Low Fuel, Critical Fuel, Fuel Emergency, Refuelling, Ready to Resume
    bool isFuelDiversion = false;
    double refuellingRemainingSec = 0.0;

    // Hazard / NOTAM avoidance state
    std::string hazardState = "NONE"; // NONE, APPROACHING_HAZARD, INSIDE_HAZARD, EVACUATING_HAZARD, COMMITTED_TO_DESTINATION, HAZARD_CLEARED, DIVERTING
    std::string activeHazardName;
    std::string activeHazardType;     // PROHIBITED, AVOID, CAUTION, or NONE
    std::string hazardActionTaken;
    std::string lastClearedHazardId;
    std::string hazardDecisionLockedForId; // Prevents zigzagging once destination-in-hazard decision is committed

    // Operational routing metadata & human-readable explanation
    std::string lastRoutingAlgorithm = "A*";
    std::string lastRerouteReason;
    int lastNodesExpanded = 0;
    double lastCalcTimeMs = 0.0;
    double previousRemainingDistanceKm = 0.0;
    double activeRouteDistanceKm = 0.0;
    std::string operationalExplanation;
    std::string diversionExplanation; // Detailed "Why was this aircraft diverted?" summary
    std::vector<FuelDiversionCandidate> diversionCandidates;
    std::vector<ExitRouteCandidate> exitCandidates;
    bool previousRouteIntersectsWeather = false;
    bool activeRouteIntersectsWeather = false;
    std::vector<std::string> timeline;

    std::string currentSectorId = "SEC-CENTRAL";
    std::string assignedRunwayId;
    double scheduledSlotTimeSec = -1.0;

    // Infinite-loop & route-oscillation protection
    int rerouteCount = 0;
    int adminRerouteCount = 0;
    double lastRouteDecisionTimeSec = -1.0;
    std::vector<std::string> previousDiversionDestinations;
    std::vector<std::string> failedCandidateAirports;
    std::unordered_map<std::string, std::string> failedCandidateReasons;
    std::string currentDiversionDecision;
    bool requiresAtcReview = false;
    std::string atcReviewReason;
    DepartureValidationResult lastDepartureValidation;

    // Route as ordered list of waypoint IDs + coordinates
    std::vector<std::string> routeWaypoints;
    std::vector<GeoPoint> routePoints;
    size_t currentWaypointIndex = 0;

    // Preserved previous REMAINING route starting from the reroute/diversion point
    std::vector<std::string> previousRouteWaypoints;
    std::vector<GeoPoint> previousRoutePoints;

    // Authoritative travelled position history recorded by the C++ simulation
    std::vector<GeoPoint> travelledPath;

    // Conflict tracking for radar visualization
    bool hasConflict = false;
    std::string conflictWithId;
    std::vector<GeoPoint> originalTrajectory;
    std::vector<GeoPoint> proposedTrajectory;
    double conflictTrajectoryExpiresAtSec = -1.0;

    bool isAirborne() const;
    bool canTransitionTo(AircraftStatus nextStatus) const;
    bool transitionTo(AircraftStatus nextStatus);
    void updateFlightLevel();
    void addTimelineEntry(double simTimeSec, const std::string& message);
    void updateFuelMetrics();
};

} // namespace atc
