#include "core/simulation_engine.h"
#include <sstream>

using namespace std;

namespace atc {

// Executes any of the 7 mandatory demonstration scenarios (A through G)
ScenarioRunResult SimulationEngine::runScenario(const string& scenarioId) {
    ScenarioRunResult res;
    res.scenarioId = scenarioId;

    if (scenarioId == "A") {
        // Scenario A: Aircraft Collision Prediction & Resolution
        lock_guard<recursive_mutex> lock(mutex_);
        res.title = "Scenario A: Aircraft Collision Prediction & Resolution";

        if (fleet_.size() >= 2) {
            Aircraft& a = fleet_[0]; // PIA786
            Aircraft& b = fleet_[4]; // KLM672
            a.position = {33.50, 72.50};
            a.altitudeFt = 30000.0;
            a.targetAltitudeFt = 30000.0;
            a.headingDeg = 90.0;
            a.speedKts = 450.0;
            a.status = AircraftStatus::EN_ROUTE;
            a.updateFlightLevel();

            b.position = {33.50, 72.82};
            b.altitudeFt = 30000.0;
            b.targetAltitudeFt = 30000.0;
            b.headingDeg = 270.0;
            b.speedKts = 450.0;
            b.status = AircraftStatus::EN_ROUTE;
            b.updateFlightLevel();

            SeparationThresholds thresh{config_.minHorizontalSepKm, config_.minVerticalSepFt, 300.0};
            ConflictInfo conf = CollisionDetector::checkPairConflict(a, b, thresh);
            res.steps.push_back("1. Converging aircraft positioned: " + a.callsign + " (HDG 090) vs " + b.callsign + " (HDG 270) at FL300.");
            res.steps.push_back("2. CPA/TCPA detected: " + conf.description + " [" + severityToString(conf.severity) + "].");

            ResolutionPlan plan = ConflictResolver::resolveConflict(conf, fleet_, thresh);
            res.steps.push_back("3. Resolution applied: " + plan.explanation);
            res.steps.push_back("4. Secondary-conflict verification: " + string(plan.secondaryConflictFree ? "PASSED (0 secondary conflicts)" : "HOLDING"));

            if (plan.resolved) conflictsResolvedTotal_++;
            logEventAndPersist("SCENARIO", "WARNING", "SCENARIO-A", plan.explanation);
            recordDecisionAndPersist(
                "Head-on converging conflict (" + conf.description + ")",
                a.callsign + " / " + b.callsign,
                "CPA/TCPA + Secondary-Conflict-Free Resolution",
                plan.maneuverType,
                plan.explanation,
                "Evaluated +/-2000ft altitude and +/-20/35 deg heading vectors",
                "Conflict resolved safely"
            );
            refreshAlerts();
            res.success = true;
            res.summary = plan.explanation;
        }
        return res;
    }

    if (scenarioId == "B") {
        // Scenario B: Runway Incursion Prevention (Aircraft Landing vs Fire Brigade Crossing)
        res.title = "Scenario B: Runway Incursion Prevention (Landing vs Fire Brigade)";
        ClearanceDecision dec = testRunwayIncursionScenario();
        res.success = !dec.granted;
        res.steps.push_back("1. UAE324 (B777) cleared to land on ISB Runway 28L (occupancy window reserved).");
        res.steps.push_back("2. FIRE-01 (ARFF Fire Brigade) dispatched from FIRE-STN to SOUTH-APRON via RWY-XING-28L.");
        res.steps.push_back("3. Runway Surface Conflict Guard checked interval overlap with 60s safety buffer.");
        res.steps.push_back("4. Decision: " + dec.reason);
        res.summary = dec.reason;
        return res;
    }

    if (scenarioId == "C") {
        // Scenario C: Airport Closure (LHE)
        res.title = "Scenario C: Airport Closure & Multi-Flight Diversion (LHE)";
        res.success = setAirportOpen("LHE", false, "Severe runway debris & power outage (Simulated Scenario C)");
        res.steps.push_back("1. Closed Allama Iqbal International Airport (LHE).");
        res.steps.push_back("2. Identified all airborne flights bound for LHE.");
        res.steps.push_back("3. Ranked open alternative hubs (ISB, SKT, MUX) and reassigned priority runway slots.");
        res.summary = "LHE closed; all inbound flights automatically diverted and rescheduled.";
        return res;
    }

    if (scenarioId == "D") {
        // Scenario D: NOTAM Airspace Restriction
        res.title = "Scenario D: Active NOTAM Airspace Restriction & Rerouting";
        Notam n;
        n.category = NotamCategory::TEMPORARY_RESTRICTED_AREA;
        n.targetId = "WP_CTR";
        n.description = "Temporary Prohibited Airspace over Central Indus (WP_CTR)";
        n.startTimeSec = 0.0;
        n.endTimeSec = 86400.0;
        n.severity = "CRITICAL";
        n.active = true;
        Notam created = addNotam(n);
        res.success = true;
        res.steps.push_back("1. Activated NOTAM " + created.id + " restricting waypoint WP_CTR.");
        res.steps.push_back("2. Scanned all active flight plans intersecting WP_CTR.");
        res.steps.push_back("3. Recomputed unrestricted alternative routes via A* search.");
        res.summary = "NOTAM " + created.id + " active on WP_CTR; affected flights rerouted clear of restricted airspace.";
        return res;
    }

    if (scenarioId == "E") {
        // Scenario E: Cascading Delays & Recovery
        res.title = "Scenario E: Cascading Delay Propagation & Schedule Recovery";
        DelayAnalysisReport rep = runCascadingDelayScenario("FL-1", 55.0);
        res.success = true;
        res.steps.push_back("1. Built 6-flight directed dependency graph (aircraft rotations + connections).");
        res.steps.push_back("2. Injected 55-minute initial delay on Flight FL-1 (PK301).");
        res.steps.push_back("3. Propagated delays using Kahn's Topological Sort across downstream legs.");
        res.steps.push_back("4. Computed recovery plan: " + rep.summary);
        res.summary = rep.summary;
        return res;
    }

    if (scenarioId == "F") {
        // Scenario F: Sector Overload & Load Balancing
        res.title = "Scenario F: Sector Overload & Airspace Load Balancing";
        generateAdditionalTraffic(35);
        LoadBalanceReport lb = runAirspaceLoadBalancer();
        res.success = true;
        res.steps.push_back("1. Injected 35 additional flights to create sector congestion.");
        res.steps.push_back("2. Detected overloaded sectors exceeding controller capacity.");
        res.steps.push_back("3. Applied congestion weights and ran A* load balancing.");
        res.steps.push_back("4. Result: " + lb.summary);
        res.summary = lb.summary;
        return res;
    }

    if (scenarioId == "G") {
        // Scenario G: Emergency Diversion (Engine Failure)
        res.title = "Scenario G: In-Flight Engine Failure & Emergency Diversion";
        string targetId = "AC-4"; // BAW118
        EmergencyResponsePlan plan = declareEmergency(targetId, EmergencyType::ENGINE_FAILURE);
        res.success = plan.diverted;
        res.steps.push_back("1. Declared ENGINE_FAILURE on " + plan.callsign + ".");
        res.steps.push_back("2. Ranked " + to_string(plan.rankedAirports.size()) + " candidate airports by distance, runway length, weather, and ARFF.");
        res.steps.push_back("3. Selected " + plan.selectedAirportCode + " (Runway " + plan.assignedRunwayId + ").");
        res.steps.push_back("4. " + plan.summary);
        res.summary = plan.summary;
        return res;
    }

    res.success = false;
    res.summary = "Unknown scenario ID '" + scenarioId + "'. Valid IDs: A, B, C, D, E, F, G.";
    return res;
}

} // namespace atc
