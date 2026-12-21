#pragma once

#include "models/aircraft.h"
#include "models/airport.h"
#include "algorithms/graph.h"
#include "models/ground_vehicle.h"
#include "models/notam.h"
#include "models/weather.h"
#include <string>
#include <vector>

namespace atc {

// Structured audit record for every major operational rule evaluation
struct RuleAuditRecord {
    std::string triggerEvent;
    std::string applicableRule;
    std::string requiredConditions;
    std::string decision;
    std::string reason;
    double startTimeSec = 0.0;
    std::string releaseCondition;
};

struct HoldingDecisionResult {
    bool approved = false;
    bool recommendDiversion = false;
    HoldingAssignment assignment;
    RuleAuditRecord audit;
};

struct EmergencyDispatchResult {
    std::vector<std::string> assignedTeamIds;
    std::vector<std::string> rolesAssigned;
    std::string summary;
};

// Central Operational Rule Engine:
// Validates holding procedures, fuel safety margins, and airport emergency ground staff dispatch.
class OperationalRuleEngine {
public:
    static constexpr double HOLDING_FUEL_BURN_PCT_PER_MIN = 0.25;

    // Mandatory 6-Gate Pre-Departure Safety Validation:
    // Checks Fuel -> Origin -> Destination -> Weather -> NOTAM -> Route & Alternate.
    static DepartureValidationResult validateDepartureFeasibility(
        const Aircraft& ac,
        const Airport& originAirport,
        const Airport& destinationAirport,
        const std::vector<Airport>& allAirports,
        const AirspaceGraph& graph,
        const std::vector<WeatherZone>& weatherZones,
        const std::vector<Notam>& notams,
        double currentSimTimeSec
    );

    // Evaluates whether an aircraft may safely enter designated holding at a fix
    static HoldingDecisionResult evaluateHoldingRequest(
        const Aircraft& ac,
        const std::string& fixId,
        const GeoPoint& fixPos,
        const std::string& reason,
        double currentSimTimeSec,
        double efcDurationSec = 180.0
    );

    // Evaluates whether a currently holding aircraft should continue, release to approach, or divert
    static std::string evaluateHoldingContinuation(
        const Aircraft& ac,
        const Airport* destAirport,
        double currentSimTimeSec
    );

    // Creates default ARFF, Medical, and Ops Safety ground staff teams for every airport
    static std::vector<EmergencyTeam> buildDefaultEmergencyTeams(
        const std::vector<Airport>& airports
    );

    // Dispatches suitable AVAILABLE teams at targetAirportCode without double-booking
    static EmergencyDispatchResult dispatchEmergencyTeams(
        std::vector<EmergencyTeam>& teams,
        const std::string& targetAirportCode,
        const Aircraft& ac,
        double currentSimTimeSec
    );

    // Releases teams assigned to aircraftId back to AVAILABLE after emergency resolution
    static int releaseEmergencyTeams(
        std::vector<EmergencyTeam>& teams,
        const std::string& aircraftId,
        double currentSimTimeSec
    );
};

} // namespace atc
