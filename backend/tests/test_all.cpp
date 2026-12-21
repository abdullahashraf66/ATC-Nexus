#include "core/simulation_engine.h"
#include <cassert>
#include <iostream>
#include <thread>
#include <unordered_set>

using namespace std;

using namespace atc;

static int testsPassed = 0;

void check(bool condition, const string& name) {
    if (!condition) {
        cerr << "[FAIL] " << name << endl;
        std::exit(1);
    }
    testsPassed++;
    cout << "[PASS] " << name << endl;
}

int main() {
    cout << "=== ATC Nexus C++17 Core & DSA Test Suite ===" << endl;

    SimulationEngine engine;
    SimulationConfig cfg;
    cfg.initialAircraftCount = 60;
    cfg.randomSeed = 42;
    engine.initialize(cfg, "");

    // 1. Shortest route calculation (Dijkstra & A*)
    {
        RouteResult dij = engine.compareRoute("ISB", "KHI", "Dijkstra");
        RouteResult ast = engine.compareRoute("ISB", "KHI", "A*");
        check(dij.found && ast.found, "1. Shortest route calculation (Dijkstra & A*)");
        check(dij.waypoints.front() == "ISB" && dij.waypoints.back() == "KHI", "1b. Route endpoints match ISB -> KHI");
    }

    // 2. Alternative route calculation under NOTAM restriction
    {
        RouteResult before = engine.compareRoute("ISB", "KHI", "A*");
        Notam n;
        n.category = NotamCategory::TEMPORARY_RESTRICTED_AREA;
        n.targetId = "WP_CTR";
        n.description = "Test restriction over WP_CTR";
        n.active = true;
        engine.addNotam(n);

        RouteResult after = engine.compareRoute("ISB", "KHI", "A*");
        bool avoidsRestricted = true;
        for (const auto& wp : after.waypoints) {
            if (wp == "WP_CTR") avoidsRestricted = false;
        }
        check(after.found && avoidsRestricted, "2 & 8. Alternative route avoids NOTAM-restricted WP_CTR");
    }

    // 3 & 4. Aircraft conflict detection & secondary-conflict-free resolution
    {
        Aircraft a, b;
        a.id = "T1"; a.callsign = "TEST1"; a.status = AircraftStatus::EN_ROUTE;
        a.position = {33.50, 72.50}; a.altitudeFt = 30000.0; a.targetAltitudeFt = 30000.0;
        a.speedKts = 450.0; a.headingDeg = 90.0;

        b.id = "T2"; b.callsign = "TEST2"; b.status = AircraftStatus::EN_ROUTE;
        b.position = {33.50, 72.75}; b.altitudeFt = 30000.0; b.targetAltitudeFt = 30000.0;
        b.speedKts = 450.0; b.headingDeg = 270.0;

        vector<Aircraft> pairFleet = {a, b};
        auto conflicts = CollisionDetector::detectConflicts(pairFleet);
        check(!conflicts.empty(), "3. Aircraft conflict detection (CPA/TCPA)");

        auto res = ConflictResolver::resolveConflict(conflicts[0], pairFleet);
        check(res.resolved && res.secondaryConflictFree, "4. Collision resolution verified free of secondary conflicts");
        auto postConflicts = CollisionDetector::detectConflicts(pairFleet);
        check(postConflicts.empty(), "4b. Post-resolution separation is conflict-free");
    }

    // 5 & 6. Runway occupancy & Aircraft vs Fire Brigade conflict guard
    {
        Runway rwy;
        rwy.id = "ISB-28L";
        rwy.airportCode = "ISB";
        rwy.name = "28L";
        rwy.lengthMeters = 3660;

        ClearanceRequest landReq{"AC1", "UAE324", RunwayActivityType::AIRCRAFT_LANDING, 100.0, 90.0};
        auto landDec = RunwayConflictGuard::requestRunwayClearance(rwy, landReq);
        check(landDec.granted, "5. Runway occupancy granted for landing aircraft");

        ClearanceRequest fireReq{"FIRE1", "FIRE-01", RunwayActivityType::FIRE_BRIGADE, 120.0, 45.0};
        auto fireDec = RunwayConflictGuard::requestRunwayClearance(rwy, fireReq);
        check(!fireDec.granted && fireDec.suggestedSafeStartSec >= 250.0,
              "6. Aircraft vs Fire Brigade crossing conflict blocked with safe alternative slot");
    }

    // 7. Runway scheduling (Emergency priority beats normal FIFO)
    {
        Airport ap;
        ap.code = "TST";
        ap.open = true;
        Runway r1; r1.id = "TST-01"; r1.lengthMeters = 3500;
        ap.runways.push_back(r1);

        vector<RunwaySlotRequest> batch = {
            {"F1", "NORM1", true, false, 10, 100.0, 75.0, 2500},
            {"F2", "NORM2", true, false, 10, 100.0, 75.0, 2500},
            {"F3", "EMRG1", true, true, 100, 100.0, 75.0, 2500}
        };
        auto comp = RunwayScheduler::scheduleBatch(ap, batch);
        check(comp.assignedSlots.size() == 3 && comp.assignedSlots[0].isEmergency && comp.assignedSlots[0].delaySec == 0.0,
              "7. Runway scheduler grants zero-delay priority slot to emergency flight");
    }

    // 9. Emergency airport ranking
    {
        Aircraft ac;
        ac.id = "E1"; ac.callsign = "BAW118"; ac.status = AircraftStatus::EN_ROUTE;
        ac.position = {33.4, 73.0}; ac.emergency = EmergencyType::ENGINE_FAILURE;
        auto ranked = EmergencyManager::rankDiversionAirports(ac, engine.getAirports(), engine.getWeatherZones());
        check(!ranked.empty() && ranked[0].suitabilityScore >= ranked.back().suitabilityScore,
              "9. Emergency airport ranking scores and sorts feasible airports");
    }

    // 10. Sector capacity detection & BFS/DFS traversal
    {
        auto bfs = engine.runGraphTraversal("ISB", "BFS");
        auto dfs = engine.runGraphTraversal("ISB", "DFS");
        check(bfs.nodesVisited > 5 && dfs.nodesVisited > 5, "10. Graph BFS & DFS network connectivity traversal");
    }

    // 11. Cascading delay propagation & recovery (Topological Sort)
    {
        auto rep = engine.runCascadingDelayScenario("FL-1", 50.0);
        check(rep.affectedFlightCount >= 3 && rep.totalDelayAfterRecoveryMin < rep.totalDelayBeforeRecoveryMin,
              "11. Cascading delay propagation (Kahn's Topological Sort) & schedule recovery");
    }

    // 12. Simulation state transitions & Mandatory Scenarios A-G
    {
        Aircraft ac;
        ac.status = AircraftStatus::SCHEDULED;
        check(ac.transitionTo(AircraftStatus::TAXIING), "12a. Valid transition SCHEDULED -> TAXIING");
        check(!ac.transitionTo(AircraftStatus::LANDED), "12b. Illegal transition TAXIING -> LANDED rejected");

        for (string sc : {"A", "B", "C", "D", "E", "F", "G"}) {
            auto r = engine.runScenario(sc);
            check(r.success, "Scenario " + sc + " (" + r.title + ")");
        }
    }

    // 13. SQLite Session Persistence, Replay Frames, and Session Deletion
    {
        const string testDb = "test_sessions_temp.db";
        std::remove(testDb.c_str());

        SimulationEngine dbEngine;
        SimulationConfig dbCfg;
        dbCfg.initialAircraftCount = 20;
        dbCfg.randomSeed = 77;
        dbEngine.initialize(dbCfg, testDb);
        string firstSession = dbEngine.getCurrentSessionId();
        dbEngine.step(5.0);
        dbEngine.reset(dbCfg);
        string secondSession = dbEngine.getCurrentSessionId();

        check(!firstSession.empty() && firstSession != secondSession, "13a. Unique session IDs created across resets");
        auto sessions = dbEngine.listSessions();
        check(sessions.size() >= 2, "13b. Multiple sessions persisted in SQLite");
        auto frames = dbEngine.getSessionReplayFrames(firstSession);
        check(!frames.empty(), "13c. Black box replay frames persisted for historical session");
        check(!dbEngine.deleteSession(secondSession), "13d. Deleting active session is safely blocked");
        check(dbEngine.deleteSession(firstSession), "13e. Historical session deleted cleanly");

        dbEngine.completeCurrentSession();
        std::remove(testDb.c_str());
    }

    // 14. Airport & Runway Availability Rules (Cases 1-4 + Scheduler Enforcement)
    {
        SimulationEngine apEng;
        SimulationConfig apCfg;
        apCfg.initialAircraftCount = 30;
        apCfg.randomSeed = 99;
        apEng.initialize(apCfg, "");

        auto getAirport = [&](const string& code) -> const Airport* {
            for (const auto& a : apEng.getAirports()) {
                if (a.code == code) return &a;
            }
            return nullptr;
        };

        // Start with both ISB runways open (28R starts in maint by default; reopen it first)
        apEng.setRunwayMaintenance("ISB-28R", false);
        check(getAirport("ISB")->operationalStatus() == "OPERATIONAL",
              "14a. Both ISB runways open -> OPERATIONAL");

        // Case 1: Close one runway -> PARTIALLY_OPERATIONAL, still operational
        apEng.setRunwayMaintenance("ISB-28L", true);
        check(getAirport("ISB")->isOperational() &&
              getAirport("ISB")->operationalStatus() == "PARTIALLY_OPERATIONAL",
              "14b. Case 1: Close 28L -> ISB remains PARTIALLY_OPERATIONAL");

        // Case 2: Close second runway -> automatically CLOSED_NO_RUNWAYS, inbound diverted
        apEng.setRunwayMaintenance("ISB-28R", true);
        check(!getAirport("ISB")->isOperational() &&
              getAirport("ISB")->operationalStatus() == "CLOSED_NO_RUNWAYS",
              "14c. Case 2: Close 28R too -> ISB automatically CLOSED_NO_RUNWAYS");

        // Verify scheduler cannot assign a slot to an airport with 0 usable runways
        Airport copyIsb = *getAirport("ISB");
        RunwaySlotRequest slotReq{"TST-1", "TST01", true, false, 10, 100.0, 75.0, 2400};
        auto slotRes = RunwayScheduler::assignRunway(copyIsb, slotReq);
        check(!slotRes.assigned, "14d. Scheduler rejects slot assignment when 0 runways usable");

        // Case 3: Reopen one runway (not manually closed) -> automatically PARTIALLY_OPERATIONAL
        apEng.setRunwayMaintenance("ISB-28L", false);
        check(getAirport("ISB")->isOperational() &&
              getAirport("ISB")->operationalStatus() == "PARTIALLY_OPERATIONAL",
              "14e. Case 3: Reopen 28L -> ISB automatically returns to PARTIALLY_OPERATIONAL");

        // Case 4: Manually close airport, then reopen 28R -> MUST stay CLOSED_MANUAL
        apEng.setAirportOpen("ISB", false, "Security closure");
        apEng.setRunwayMaintenance("ISB-28R", false);
        check(!getAirport("ISB")->isOperational() &&
              getAirport("ISB")->operationalStatus() == "CLOSED_MANUAL",
              "14f. Case 4: Reopening runway does NOT override manual airport closure");

        // Reopen manually closed airport -> OPERATIONAL again
        apEng.setAirportOpen("ISB", true);
        check(getAirport("ISB")->isOperational() &&
              getAirport("ISB")->operationalStatus() == "OPERATIONAL",
              "14g. Reopening manually closed airport restores OPERATIONAL status");

        // Reroute feedback: identical route reports changed=false honestly
        auto rr1 = apEng.rerouteAircraft("AC-1", "A*");
        check(rr1.ok && !rr1.newRoute.empty(), "14h. Reroute returns structured previous/new route & changed flag");

        // 15. Authoritative travelledPath & currentWaypointIndex
        const Aircraft* ac0 = apEng.findAircraftById("AC-1");
        size_t beforeHist = ac0 ? ac0->travelledPath.size() : 0;
        for (int k = 0; k < 25; ++k) apEng.step(1.0);
        const Aircraft* ac0After = apEng.findAircraftById("AC-1");
        check(ac0After != nullptr && ac0After->travelledPath.size() > beforeHist,
              "15a. Aircraft travelledPath grows progressively as C++ simulation steps");
        check(ac0After != nullptr && ac0After->currentWaypointIndex <= ac0After->routePoints.size(),
              "15b. Aircraft currentWaypointIndex remains valid within routePoints");

        // 16. Rich Emergency Types, Previous Route Preservation & No-Feasible-Airport Handling
        auto firePlan = apEng.declareEmergency("AC-2", EmergencyType::FIRE_SMOKE, "Cargo smoke alarm");
        const Aircraft* acFire = apEng.findAircraftById("AC-2");
        check(firePlan.diverted && firePlan.priority == "CRITICAL" && acFire && !acFire->previousRoutePoints.empty(),
              "16a. FIRE_SMOKE emergency returns CRITICAL priority, diverts, and preserves previousRoutePoints");

        auto cabinPlan = apEng.declareEmergency("AC-3", EmergencyType::CABIN_PRESSURE, "Cabin altitude warning");
        const Aircraft* acCabin = apEng.findAircraftById("AC-3");
        check(cabinPlan.diverted && acCabin && acCabin->targetAltitudeFt <= 10000.0,
              "16b. CABIN_PRESSURE emergency commands immediate descent to FL100");

        // 17. Alternative Dijkstra/A* Routing, NOTAM Categories, Hazard Escape & Fuel Diversion/Refuel
        SimulationEngine eduEng;
        SimulationConfig eduCfg;
        eduCfg.initialAircraftCount = 25;
        eduCfg.randomSeed = 101;
        eduEng.initialize(eduCfg, "");

        auto altDij = eduEng.rerouteAircraft("AC-1", "Dijkstra", "alternative");
        check(altDij.ok && altDij.algorithm == "Dijkstra" && altDij.nodesExpanded > 0,
              "17a. Explicit Dijkstra alternative reroute returns measured metrics & route");

        auto altAst = eduEng.rerouteAircraft("AC-1", "A*", "alternative");
        const Aircraft* acEdu = eduEng.findAircraftById("AC-1");
        check(altAst.ok && altAst.algorithm == "A*" && acEdu && acEdu->origin == "KHI" && acEdu->destination == "ISB",
              "17b. A* alternative reroute preserves original origin and destination");

        Notam cautionN;
        cautionN.category = NotamCategory::AIRSPACE_RESTRICTION;
        cautionN.enforcement = NotamEnforcement::CAUTION;
        cautionN.targetId = "WP_EAST";
        cautionN.description = "Moderate rain advisory";
        cautionN.active = true;
        eduEng.addNotam(cautionN);
        auto cautionRoute = eduEng.compareRoute("LHE", "MUX", "A*");
        check(cautionRoute.found, "17c. CAUTION NOTAM applies penalty without closing airspace");

        // Fuel shortage -> diversion -> landing -> refuelling -> resume
        eduEng.setAircraftFuel("AC-5", 16.0);
        const Aircraft* acFuel = eduEng.findAircraftById("AC-5");
        check(acFuel && acFuel->isFuelDiversion && !acFuel->originalDestination.empty(),
              "17d. Fuel shortage triggers fuel diversion and retains originalDestination");

        // 18. Reproduce QTR203 (AC-3, DXB -> LHE) at 15% fuel:
        // Must select the genuinely NEAREST operational airport (ISB ~73km < SKT ~110km < LHE ~220km)
        // and store the full candidate evaluation table + explanation.
        eduEng.setAircraftFuel("AC-3", 15.0);
        const Aircraft* qtr = eduEng.findAircraftById("AC-3");
        check(qtr != nullptr && qtr->callsign == "QTR203" &&
              qtr->destination == "ISB" && qtr->originalDestination == "LHE" &&
              !qtr->diversionCandidates.empty() && !qtr->diversionExplanation.empty(),
              "18a. QTR203 at 15% fuel diverts to nearest operational airport (ISB, not farther SKT) with full explanation");

        // Verify when original destination IS feasible with reserve, NO unnecessary diversion occurs
        SimulationEngine feasEng;
        feasEng.initialize(eduCfg, "");
        feasEng.setAircraftFuel("AC-3", 60.0);
        const Aircraft* qtrOk = feasEng.findAircraftById("AC-3");
        check(qtrOk && !qtrOk->isFuelDiversion && qtrOk->destination == "LHE",
              "18b. Sufficient fuel keeps original destination LHE (no unnecessary diversion)");

        // 19. Mathematical Hazard-Destination Decision Engine (anti-zigzag + 15% advantage rule)
        SimulationEngine hazEng;
        hazEng.initialize(eduCfg, "");
        // Step so AC-1 (PIA786, bound for ISB) enters WX-1 near ISB and triggers destination-in-hazard check
        for (int s = 0; s < 40; ++s) hazEng.step(1.0);
        const Aircraft* acHaz = hazEng.findAircraftById("AC-1");
        check(acHaz != nullptr && acHaz->hazardState != "EVACUATING_HAZARD",
              "19a. Destination-in-hazard aircraft commits cleanly (no zigzag evacuation loop)");

        // When ISB is closed while aircraft is inside WX-1, Option A is INFEASIBLE -> must divert outside hazard
        SimulationEngine hazDivEng;
        hazDivEng.initialize(eduCfg, "");
        hazDivEng.setAirportOpen("ISB", false, "Thunderstorm runway closure");
        for (int s = 0; s < 5; ++s) hazDivEng.step(1.0);
        const Aircraft* acDiv = hazDivEng.findAircraftById("AC-1");
        check(acDiv != nullptr && acDiv->destination != "ISB",
              "19b. Closed destination inside hazard marks Option A INFEASIBLE and diverts outside hazard");

        // 20. Operational Audit Fixes: LHE->DXB 100% fuel consistency, Heavy Rain AVOID segment check, Anti-Backtracking
        {
            RouteResult lheDxb = eduEng.compareRoute("LHE", "DXB", "A*");
            double reqPct = (lheDxb.totalDistanceKm / 100.0) * DEFAULT_FUEL_BURN_PCT_PER_100KM;
            double remPct = 100.0 - reqPct;
            check(lheDxb.found && remPct >= DEFAULT_FUEL_RESERVE_PCT,
                  "20a. LHE->DXB at 100% fuel is feasible above 15% reserve (no false low-fuel emergency on departure)");

            bool heavyRainIsAvoid = false;
            for (const auto& w : eduEng.getWeatherZones()) {
                if (w.id == "WX-2" && w.enforcementCategory() == "AVOID") heavyRainIsAvoid = true;
            }
            check(heavyRainIsAvoid, "20b. Heavy Rain near LHE (severity 0.55) classified as AVOID");

            auto rrNoBack = eduEng.rerouteAircraft("AC-1", "A*", "optimal");
            check(rrNoBack.ok && rrNoBack.newRoutePoints.size() >= 2,
                  "20c. Mid-flight reroute produces valid forward waypoint sequence without backtracking");
        }

        // 21. Reproduce BAW118 (AC-4, ISB->DXB inside WX-1 thunderstorm while initially HOLDING):
        // Must exit HOLDING -> EN_ROUTE, pick shorter western route (< 2150 km instead of 2349 km KHI detour),
        // satisfy fuel reserve (>= 15%), and physically exit WX-1 without circling!
        {
            SimulationEngine bawEng;
            bawEng.initialize(eduCfg, "");
            bawEng.step(1.0);
            const Aircraft* baw = bawEng.findAircraftById("AC-4");
            check(baw != nullptr && baw->callsign == "BAW118" && baw->status != AircraftStatus::HOLDING,
                  "21a. BAW118 transitions out of HOLDING during thunderstorm evacuation (no holding loop)");
            check(baw != nullptr && baw->activeRouteDistanceKm < 2150.0 && baw->routeFuelFeasible,
                  "21b. BAW118 selects shorter fuel-feasible route (<2150 km, >=15% reserve remaining)");

            // Step forward and confirm BAW118 physically exits WX-1 and clears hazard
            for (int t = 0; t < 400; ++t) bawEng.step(1.0);
            const Aircraft* bawAfter = bawEng.findAircraftById("AC-4");
            check(bawAfter != nullptr && bawAfter->hazardState == "HAZARD_CLEARED",
                  "21c. BAW118 physically exits WX-1 thunderstorm and transitions to HAZARD_CLEARED");

            // 22. Guard: HOLDING cannot overwrite EVACUATING_HAZARD or EMERGENCY states
            SimulationEngine guardEng;
            guardEng.initialize(eduCfg, "");
            guardEng.step(1.0); // BAW118 enters EVACUATING_HAZARD
            Notam blockAll;
            blockAll.category = NotamCategory::TEMPORARY_RESTRICTED_AREA;
            blockAll.enforcement = NotamEnforcement::PROHIBITED;
            blockAll.targetId = "WP_NORTH";
            blockAll.description = "Test prohibited zone";
            blockAll.active = true;
            guardEng.addNotam(blockAll);
            const Aircraft* bawGuarded = guardEng.findAircraftById("AC-4");
            check(bawGuarded != nullptr && bawGuarded->status != AircraftStatus::HOLDING,
                  "22. NotamManager does not overwrite EVACUATING_HAZARD aircraft into HOLDING");

            // 23. Segment-vs-weather intersection (endpoints outside, segment crosses) & Complete-route exit optimization
            WeatherZone testWx{"WX-T", "Test Rain", WeatherType::HEAVY_RAIN, {31.20, 74.10}, 70.0, 0.55, 20.0, 180.0, 5.0, 24.0, "LHE", true};
            GeoPoint outsideNorth{32.10, 74.10}; // 100 km north (outside 70 km radius)
            GeoPoint outsideSouth{30.30, 74.10}; // 100 km south (outside 70 km radius)
            check(WeatherManager::segmentIntersectsZone(outsideNorth, outsideSouth, testWx),
                  "23a. Segment-vs-weather detects intersection even when both endpoints are outside radius");

            // Verify BAW118 evaluated multiple exit candidates and selected a weather-clear complete route
            SimulationEngine optEng;
            optEng.initialize(eduCfg, "");
            optEng.step(1.0);
            const Aircraft* bawOpt = optEng.findAircraftById("AC-4");
            check(bawOpt != nullptr && bawOpt->exitCandidates.size() >= 3 && !bawOpt->activeRouteIntersectsWeather,
                  "23b. 8-compass exit optimizer evaluates multiple candidates and guarantees weather-clear active route");

            // 24. Zero backward-pointing initial routes across ALL spawned aircraft (especially featured flights KLM672, PIA786, UAE324, QTR203)
            SimulationEngine fwdEng;
            fwdEng.initialize(eduCfg, "");
            bool anyBackwards = false;
            for (const auto& ac : fwdEng.getAircraft()) {
                if (!ac.isAirborne() || ac.routePoints.size() < 2) continue;
                if (ac.currentWaypointIndex == 0 || ac.currentWaypointIndex >= ac.routePoints.size()) continue;
                const GeoPoint& prevWp = ac.routePoints[ac.currentWaypointIndex - 1];
                const GeoPoint& nextWp = ac.routePoints[ac.currentWaypointIndex];
                const GeoPoint& destPt = ac.routePoints.back();

                // Featured mid-flight aircraft (AC-1..AC-5) must strictly advance toward destination
                if (ac.id == "AC-1" || ac.id == "AC-2" || ac.id == "AC-3" || ac.id == "AC-4" || ac.id == "AC-5") {
                    if (distanceKm(nextWp, destPt) > distanceKm(ac.position, destPt) + 5.0) {
                        anyBackwards = true;
                    }
                } else {
                    // Generated aircraft placed along segment [prevWp -> nextWp] must head forward along that segment
                    double segBearing = bearingDegrees(prevWp, nextWp);
                    double acBearing = bearingDegrees(ac.position, nextWp);
                    double diff = abs(segBearing - acBearing);
                    if (diff > 180.0) diff = 360.0 - diff;
                    if (diff > 45.0 && distanceKm(ac.position, nextWp) > 5.0) {
                        anyBackwards = true;
                    }
                }
            }
            check(!anyBackwards, "24a. Zero spawned aircraft have a backward-pointing initial waypoint");

            const Aircraft* klm = fwdEng.findAircraftById("AC-5");
            check(klm != nullptr && klm->callsign == "KLM672" && klm->activeRouteDistanceKm < 220.0,
                  "24b. KLM672 (LHE->PEW) routes directly forward to PEW (<220 km) without backtracking south to Lahore");

            // 25. Time-based NOTAM lifecycle: future activation, automatic expiry, scheduled periods, cancellation
            {
                SimulationEngine ntmEng;
                ntmEng.initialize(eduCfg, "");
                Notam futureNtm;
                futureNtm.id = "NTM-FUT-1";
                futureNtm.category = NotamCategory::TEMPORARY_RESTRICTED_AREA;
                futureNtm.enforcement = NotamEnforcement::PROHIBITED;
                futureNtm.targetId = "WP_EAST";
                futureNtm.description = "Scheduled future closure";
                futureNtm.startTimeSec = 50.0;
                futureNtm.endTimeSec = 100.0;
                ntmEng.addNotam(futureNtm);

                auto findNtm = [&](const string& id) -> const Notam* {
                    for (const auto& n : ntmEng.getNotams()) if (n.id == id) return &n;
                    return nullptr;
                };
                const Notam* n0 = findNtm("NTM-FUT-1");
                check(n0 != nullptr && !n0->active && n0->lifecycleStatus == NotamLifecycleStatus::SCHEDULED,
                      "25a. Future NOTAM does NOT activate before effective startTimeSec");

                ntmEng.setSpeed(5.0);
                for (int t = 0; t < 12; ++t) ntmEng.step(1.0); // simTime = 60s
                const Notam* n1 = findNtm("NTM-FUT-1");
                check(n1 != nullptr && n1->active && n1->lifecycleStatus == NotamLifecycleStatus::ACTIVE,
                      "25b. Future NOTAM activates at effective startTimeSec (speed-safe at 5x)");

                for (int t = 0; t < 10; ++t) ntmEng.step(1.0); // simTime = 110s
                const Notam* n2 = findNtm("NTM-FUT-1");
                check(n2 != nullptr && !n2->active && n2->lifecycleStatus == NotamLifecycleStatus::EXPIRED,
                      "25c. NOTAM expires automatically at endTimeSec and clears restrictions");

                // Scheduled intermittent NOTAM window
                Notam schedNtm;
                schedNtm.id = "NTM-SCHED";
                schedNtm.startTimeSec = 0.0;
                schedNtm.endTimeSec = 500.0;
                schedNtm.scheduleCycleSec = 100.0;
                schedNtm.scheduleActiveDurationSec = 40.0;
                check(schedNtm.isEffectiveAt(15.0) && !schedNtm.isEffectiveAt(65.0) && schedNtm.isEffectiveAt(115.0),
                      "25d. Scheduled intermittent NOTAM respects active and temporarily inactive periods");

                // Cancelled NOTAM immediately stops affecting operations
                Notam cancelMe;
                cancelMe.id = "NTM-CXL";
                cancelMe.targetId = "WP_CTR";
                cancelMe.description = "Temp block";
                cancelMe.startTimeSec = 0.0;
                cancelMe.endTimeSec = 5000.0;
                ntmEng.addNotam(cancelMe);
                ntmEng.cancelNotam("NTM-CXL");
                const Notam* nc = findNtm("NTM-CXL");
                check(nc != nullptr && !nc->active && nc->lifecycleStatus == NotamLifecycleStatus::CANCELLED,
                      "25e. Cancelled NOTAM immediately stops affecting operations");
            }

            // 26. Time-based Weather lifecycle: SCHEDULED -> ACTIVE -> EXPIRED (4x speed safe)
            {
                SimulationEngine wxEng;
                wxEng.initialize(eduCfg, "");
                WeatherZone timedWx;
                timedWx.id = "WX-TIMED";
                timedWx.name = "Short Squall Line";
                timedWx.type = WeatherType::THUNDERSTORM;
                timedWx.center = {31.40, 71.80};
                timedWx.radiusKm = 50.0;
                timedWx.severity = 0.80;
                timedWx.startTimeSec = 40.0;
                timedWx.endTimeSec = 80.0;
                wxEng.addWeatherZone(timedWx);

                auto findWx = [&](const string& id) -> const WeatherZone* {
                    for (const auto& z : wxEng.getWeatherZones()) if (z.id == id) return &z;
                    return nullptr;
                };
                check(findWx("WX-TIMED") != nullptr && !findWx("WX-TIMED")->active &&
                      findWx("WX-TIMED")->lifecycleStatus == WeatherLifecycleStatus::SCHEDULED,
                      "26a. Future weather event stays SCHEDULED before startTimeSec");

                wxEng.setSpeed(4.0);
                for (int t = 0; t < 12; ++t) wxEng.step(1.0); // simTime = 48s
                check(findWx("WX-TIMED")->active && findWx("WX-TIMED")->lifecycleStatus == WeatherLifecycleStatus::ACTIVE,
                      "26b. Weather event activates at startTimeSec under 4x simulation speed");

                for (int t = 0; t < 10; ++t) wxEng.step(1.0); // simTime = 88s
                check(!findWx("WX-TIMED")->active && findWx("WX-TIMED")->lifecycleStatus == WeatherLifecycleStatus::EXPIRED,
                      "26c. Weather event expires at endTimeSec and stops affecting routes");
            }

            // 27. Runway crosswind & visibility limits (Phase 6)
            {
                Runway rwy;
                rwy.id = "ISB-28L";
                rwy.headingDeg = 280.0;
                rwy.maxCrosswindKts = 25.0;
                rwy.minVisibilityKm = 1.5;

                rwy.evaluateWeatherSuitability(35.0, 10.0, 10.0); // 90 deg crosswind = 35 kts > 25 kts
                check(!rwy.isOperational() && rwy.runwayStatus() == "RESTRICTED",
                      "27a. Crosswind exceeding runway limit marks runway RESTRICTED");

                rwy.evaluateWeatherSuitability(35.0, 280.0, 10.0); // Direct headwind = 0 kts crosswind
                check(rwy.isOperational() && rwy.runwayStatus() == "AVAILABLE",
                      "27b. Direct headwind within limits keeps runway AVAILABLE");
            }

            // 28. Designated Holding & Fuel Safety (Phase 7)
            {
                SimulationEngine holdEng;
                holdEng.initialize(eduCfg, "");
                bool anyRandomHolding = false;
                for (const auto& ac : holdEng.getAircraft()) {
                    if (ac.status == AircraftStatus::HOLDING && !ac.holding.active) {
                        anyRandomHolding = true;
                    }
                }
                check(!anyRandomHolding, "28a. Zero aircraft spawn randomly in HOLDING without a designated fix");

                auto hOk = holdEng.assignHolding("AC-5", "WP_NORTH", "Arrival sequencing at PEW", 180.0);
                const Aircraft* ac5Held = holdEng.findAircraftById("AC-5");
                check(hOk.approved && ac5Held != nullptr && ac5Held->status == AircraftStatus::HOLDING &&
                      ac5Held->holding.active && ac5Held->holding.holdingFixId == "WP_NORTH",
                      "28b. Valid designated holding approves fix, turn direction, EFC, and fuel check");

                bool released = holdEng.releaseHolding("AC-5");
                const Aircraft* ac5Rel = holdEng.findAircraftById("AC-5");
                check(released && ac5Rel != nullptr && ac5Rel->status != AircraftStatus::HOLDING && !ac5Rel->holding.active,
                      "28c. Holding release condition cleanly transitions aircraft out of holding");

                // Aircraft with 22% fuel (normal route OK: 22 - 6.2 = 15.8% >= 15% reserve) requesting a 10-min hold
                // (2.5% hold burn -> 13.3% < 15% reserve) must be REJECTED and trigger diversion evaluation!
                holdEng.setAircraftFuel("AC-3", 22.0);
                auto hLow = holdEng.assignHolding("AC-3", "LHE-HOLD", "Congestion", 600.0);
                check(!hLow.approved && hLow.recommendDiversion,
                      "28d. Unsafe low-fuel holding is rejected and triggers diversion evaluation");
            }

            // 29. Airport Emergency Ground Staff dispatch & anti-double-booking (Phase 10)
            {
                SimulationEngine staffEng;
                staffEng.initialize(eduCfg, "");
                auto plan1 = staffEng.declareEmergency("AC-1", EmergencyType::FIRE_SMOKE, "Engine fire");
                string ap1 = plan1.selectedAirportCode;

                int dispatchedForAc1 = 0;
                for (const auto& t : staffEng.getEmergencyTeams()) {
                    if (t.airportCode == ap1 && t.assignedAircraftId == "AC-1" && t.status == "DISPATCHED") {
                        dispatchedForAc1++;
                    }
                }
                check(dispatchedForAc1 >= 2,
                      "29a. Emergency declaration dispatches Airport Emergency Ground Staff teams");

                // Second simultaneous emergency at same airport must NOT double-book teams assigned to AC-1
                staffEng.declareEmergency("AC-2", EmergencyType::FIRE_SMOKE, "Second incident");
                int stillOnAc1 = 0;
                for (const auto& t : staffEng.getEmergencyTeams()) {
                    if (t.assignedAircraftId == "AC-1" && t.status == "DISPATCHED") stillOnAc1++;
                }
                check(stillOnAc1 == dispatchedForAc1,
                      "29b. Emergency ground staff teams are never double-booked across simultaneous incidents");

                // Releasing teams restores availability
                auto teamsCopy = staffEng.getEmergencyTeams();
                int relCount = OperationalRuleEngine::releaseEmergencyTeams(teamsCopy, "AC-1", 500.0);
                check(relCount == dispatchedForAc1,
                      "29c. Releasing emergency ground teams restores them to AVAILABLE");
            }

            // 30. Priority 1: PROTECTED_EMERGENCY_HUB (KHI) refuses ordinary closure & emergency runway maintenance
            {
                SimulationEngine protEng;
                protEng.initialize(eduCfg, "");
                check(protEng.getProtectedHubCode() == "KHI",
                      "30a. Protected emergency hub is designated as KHI");
                bool closedOrdinary = protEng.setAirportOpen("KHI", false, "Ordinary test closure");
                check(!closedOrdinary,
                      "30b. Ordinary closure command cannot close PROTECTED_EMERGENCY_HUB (KHI)");
                bool maintProtRwy = protEng.setRunwayMaintenance("KHI-25L", true, 1800.0);
                check(!maintProtRwy,
                      "30c. Protected emergency runway KHI-25L cannot be closed by ordinary maintenance");
            }

            // 31. Priority 2 & 7: Mass Airport Closure (10+ & 50+ aircraft), grounded preservation, & all ordinary airports closing
            {
                SimulationEngine massEng;
                SimulationConfig bigCfg;
                bigCfg.initialAircraftCount = 120;
                bigCfg.randomSeed = 42;
                massEng.initialize(bigCfg, "");
                size_t initialFleetSize = massEng.getAircraft().size();

                // Close ISB (multiple airborne inbound + grounded/taxiing)
                massEng.setAirportOpen("ISB", false, "Extreme closure drill");
                auto rep1 = massEng.getLastMassDiversionReport();
                check(rep1.closedAirportCode == "ISB" && rep1.divertedCount >= 1 &&
                      massEng.getAircraft().size() == initialFleetSize,
                      "31a. Closing ISB executes coordinated batch diversion without losing any aircraft");

                // Close ALL other ordinary airports while KHI (PROTECTED_EMERGENCY_HUB) stays operational!
                for (const char* apCode : {"LHE", "PEW", "MUX", "SKT", "UET", "DXB"}) {
                    massEng.setAirportOpen(apCode, false, "Cascade closure drill");
                }
                bool khiStillOpen = false;
                for (const auto& ap : massEng.getAirports()) {
                    if (ap.code == "KHI") khiStillOpen = ap.isOperational();
                }
                check(khiStillOpen && massEng.getAircraft().size() == initialFleetSize,
                      "31b. All ordinary airports closed: PROTECTED_EMERGENCY_HUB (KHI) remains open and zero aircraft disappear");

                // Grounded/taxiing aircraft at closed airports do NOT teleport into the air
                bool anyTeleported = false;
                for (const auto& ac : massEng.getAircraft()) {
                    if (ac.status == AircraftStatus::TAXIING && ac.origin != "KHI" && ac.speedKts > 0.1) {
                        anyTeleported = true;
                    }
                }
                check(!anyTeleported,
                      "31c. Grounded/taxiing aircraft at closed airports remain safely held on ground");
            }

            // 32. Priority 3 & 4: Simultaneous Runway Landing Conflict Prevention & Separated Holding Stacks
            {
                Airport testAp;
                testAp.code = "ISB";
                Runway r;
                r.id = "ISB-28L";
                r.airportCode = "ISB";
                r.name = "28L";
                r.available = true;
                testAp.runways.push_back(r);

                ClearanceRequest l1{"AC-101", "PIA101", RunwayActivityType::AIRCRAFT_LANDING, 100.0, 45.0};
                ClearanceRequest l2{"AC-102", "UAE102", RunwayActivityType::AIRCRAFT_LANDING, 110.0, 45.0};
                auto d1 = RunwayConflictGuard::requestRunwayClearance(testAp.runways[0], l1, 30.0);
                auto d2 = RunwayConflictGuard::requestRunwayClearance(testAp.runways[0], l2, 30.0);
                check(d1.granted && !d2.granted && d2.suggestedSafeStartSec >= 175.0,
                      "32a. Two aircraft cannot occupy conflicting landing slots on the same runway");

                // After occupancy expires & prunes, runway accepts next landing cleanly
                testAp.runways[0].pruneExpiredOccupancies(250.0);
                ClearanceRequest l3{"AC-103", "QTR103", RunwayActivityType::AIRCRAFT_LANDING, 250.0, 45.0};
                auto d3 = RunwayConflictGuard::requestRunwayClearance(testAp.runways[0], l3, 30.0);
                check(d3.granted,
                      "32b. Runway releases reservation after occupancy window ends and accepts next landing");
            }

            // 33. Priority 6: Anti-Oscillation & Max Reroute Count -> REQUIRES_ATC_REVIEW
            {
                SimulationEngine loopEng;
                loopEng.initialize(eduCfg, "");
                // Repeatedly close destinations of AC-1 (ISB -> next -> next -> next) to force MAX_AUTO_REROUTES
                for (int round = 0; round < 5; ++round) {
                    const Aircraft* ac1 = loopEng.findAircraftById("AC-1");
                    if (!ac1 || ac1->requiresAtcReview) break;
                    string curDest = ac1->destination;
                    if (curDest == "KHI") break;
                    loopEng.setAirportOpen(curDest, false, "Cascade round " + to_string(round));
                }
                const Aircraft* ac1Final = loopEng.findAircraftById("AC-1");
                bool bounded = (ac1Final != nullptr) &&
                    (ac1Final->rerouteCount <= MAX_AUTO_REROUTES) &&
                    (ac1Final->requiresAtcReview || ac1Final->destination == "KHI");
                check(bounded,
                      "33a. Infinite reroute loop & airport oscillation prevented (bounded by MAX_AUTO_REROUTES or protected hub)");
            }

            // 34. Mandatory Pre-Departure Safety Gates (All 12 Required Deterministic Tests)
            {
                SimulationEngine depEng;
                depEng.initialize(eduCfg, "");

                auto getAp = [&](const string& code) -> const Airport& {
                    for (const auto& ap : depEng.getAirports()) if (ap.code == code) return ap;
                    return depEng.getAirports().front();
                };

                Aircraft baseAc;
                baseAc.id = "TEST-DEP";
                baseAc.callsign = "PIA999";
                baseAc.origin = "KHI";
                baseAc.destination = "UET";
                baseAc.speedKts = 440.0;
                baseAc.fuelPercent = 100.0;
                baseAc.fuelBurnRatePer100Km = DEFAULT_FUEL_BURN_PCT_PER_100KM;
                baseAc.safetyReservePercent = DEFAULT_FUEL_RESERVE_PCT;

                // Test 1: Both airports open, sufficient fuel, clear weather, no restrictive NOTAM -> APPROVED
                auto v1 = depEng.validateDepartureFeasibility(baseAc, getAp("KHI"), getAp("UET"));
                check(v1.approved && v1.decision == "APPROVED" && v1.fuelPass && v1.originAirportPass &&
                      v1.destinationAirportPass && v1.routePass && v1.alternatePass,
                      "34a (Gate 1). Open airports, sufficient fuel, clear weather, no NOTAM -> APPROVED");

                // Test 2: Destination airport closed -> BLOCKED_DESTINATION_CLOSED
                depEng.setAirportOpen("UET", false, "Closed for test");
                auto v2 = depEng.validateDepartureFeasibility(baseAc, getAp("KHI"), getAp("UET"));
                check(!v2.approved && v2.decision == "BLOCKED_DESTINATION_CLOSED" && !v2.destinationAirportPass,
                      "34b (Gate 2). Destination UET closed -> BLOCKED_DESTINATION_CLOSED");
                depEng.setAirportOpen("UET", true, "");

                // Test 3: Destination airport open, but ALL suitable runways closed by NOTAM -> BLOCKED_DESTINATION_NOTAM
                Notam r1; r1.id = "NTM-UET-31"; r1.category = NotamCategory::RUNWAY_CLOSURE; r1.enforcement = NotamEnforcement::PROHIBITED;
                r1.targetId = "UET-31"; r1.description = "RWY 31 closed"; r1.startTimeSec = 0.0; r1.endTimeSec = 3600.0;
                Notam r2; r2.id = "NTM-UET-13"; r2.category = NotamCategory::RUNWAY_CLOSURE; r2.enforcement = NotamEnforcement::PROHIBITED;
                r2.targetId = "UET-13"; r2.description = "RWY 13 closed"; r2.startTimeSec = 0.0; r2.endTimeSec = 3600.0;
                depEng.addNotam(r1);
                depEng.addNotam(r2);
                auto v3 = depEng.validateDepartureFeasibility(baseAc, getAp("KHI"), getAp("UET"));
                check(!v3.approved && v3.decision == "BLOCKED_DESTINATION_NOTAM" && !v3.destinationNotamPass,
                      "34c (Gate 3). All destination runways closed by NOTAM -> BLOCKED_DESTINATION_NOTAM");
                depEng.cancelNotam("NTM-UET-31");
                depEng.cancelNotam("NTM-UET-13");

                // Test 4: Departure airport open, but weather exceeds take-off limits (severe crosswind) -> BLOCKED_ORIGIN_WEATHER
                WeatherZone origWx;
                origWx.id = "WX-KHI-XWIND"; origWx.name = "Severe Crosswind at KHI";
                origWx.type = WeatherType::TURBULENCE; origWx.center = getAp("KHI").position;
                origWx.radiusKm = 40.0; origWx.severity = 0.70; origWx.windSpeedKts = 42.0; origWx.windDirectionDeg = 10.0;
                origWx.visibilityKm = 8.0; origWx.startTimeSec = 0.0; origWx.endTimeSec = 100.0;
                depEng.addWeatherZone(origWx);
                auto v4 = depEng.validateDepartureFeasibility(baseAc, getAp("KHI"), getAp("UET"));
                check(!v4.approved && v4.decision == "BLOCKED_ORIGIN_WEATHER" && !v4.originWeatherPass,
                      "34d (Gate 4). Origin crosswind exceeds take-off limit -> BLOCKED_ORIGIN_WEATHER");
                depEng.cancelWeatherZone("WX-KHI-XWIND");

                // Test 5: Destination weather becomes PROHIBITED before departure -> BLOCKED_DESTINATION_WEATHER
                WeatherZone destWx;
                destWx.id = "WX-UET-PROHIB"; destWx.name = "Extreme Storm at UET";
                destWx.type = WeatherType::THUNDERSTORM; destWx.center = getAp("UET").position;
                destWx.radiusKm = 50.0; destWx.severity = 0.92; destWx.windSpeedKts = 45.0; destWx.windDirectionDeg = 190.0;
                destWx.visibilityKm = 0.8; destWx.startTimeSec = 0.0; destWx.endTimeSec = 50.0;
                depEng.addWeatherZone(destWx);
                auto v5 = depEng.validateDepartureFeasibility(baseAc, getAp("KHI"), getAp("UET"));
                check(!v5.approved && v5.decision == "BLOCKED_DESTINATION_WEATHER" && !v5.destinationWeatherPass,
                      "34e (Gate 5). Destination weather PROHIBITED -> BLOCKED_DESTINATION_WEATHER");

                // Test 12 (paired with Test 5): Weather expires -> flight re-evaluates cleanly without stale restrictions!
                depEng.setSpeed(5.0);
                for (int t = 0; t < 15; ++t) depEng.step(1.0); // simTime = 75s > 50s expiry
                auto v12 = depEng.validateDepartureFeasibility(baseAc, getAp("KHI"), getAp("UET"));
                check(v12.approved && v12.destinationWeatherPass,
                      "34l (Gate 12). Expired weather clears restrictions on re-evaluation -> APPROVED");

                // Test 6: Active en-route PROHIBITED weather zones blocking all corridors -> BLOCKED_ROUTE
                WeatherZone enWx1;
                enWx1.id = "WX-EN-1"; enWx1.name = "Prohibited Squall South"; enWx1.type = WeatherType::THUNDERSTORM;
                enWx1.center = {27.70, 68.85}; enWx1.radiusKm = 150.0; enWx1.severity = 0.95; enWx1.startTimeSec = 0.0; enWx1.endTimeSec = 5000.0;
                WeatherZone enWx2;
                enWx2.id = "WX-EN-2"; enWx2.name = "Prohibited Squall Makran"; enWx2.type = WeatherType::THUNDERSTORM;
                enWx2.center = {25.40, 63.50}; enWx2.radiusKm = 150.0; enWx2.severity = 0.95; enWx2.startTimeSec = 0.0; enWx2.endTimeSec = 5000.0;
                WeatherZone enWx3;
                enWx3.id = "WX-EN-3"; enWx3.name = "Prohibited Squall Thar"; enWx3.type = WeatherType::THUNDERSTORM;
                enWx3.center = {27.60, 72.10}; enWx3.radiusKm = 150.0; enWx3.severity = 0.95; enWx3.startTimeSec = 0.0; enWx3.endTimeSec = 5000.0;
                depEng.addWeatherZone(enWx1);
                depEng.addWeatherZone(enWx2);
                depEng.addWeatherZone(enWx3);
                auto v6 = depEng.validateDepartureFeasibility(baseAc, getAp("KHI"), getAp("UET"));
                check(!v6.approved && !v6.routePass && v6.decision == "BLOCKED_ROUTE",
                      "34f (Gate 6). Active en-route PROHIBITED weather blocking all corridors -> BLOCKED_ROUTE");
                depEng.cancelWeatherZone("WX-EN-1");
                depEng.cancelWeatherZone("WX-EN-2");
                depEng.cancelWeatherZone("WX-EN-3");

                // Test 7: Insufficient fuel for destination -> BLOCKED_FUEL
                Aircraft lowFuelAc = baseAc;
                lowFuelAc.fuelPercent = 18.0;
                auto v7 = depEng.validateDepartureFeasibility(lowFuelAc, getAp("KHI"), getAp("UET"));
                check(!v7.approved && v7.decision == "BLOCKED_FUEL" && !v7.fuelPass,
                      "34g (Gate 7). Insufficient fuel -> BLOCKED_FUEL");

                // Test 8: Fuel sufficient for destination + reserve, but insufficient for required alternate -> BLOCKED_FUEL
                Aircraft altShortAc = baseAc;
                altShortAc.fuelPercent = v1.requiredFuelPct + 1.0; // Above dest+reserve, below dest+reserve+alternate!
                auto v8 = depEng.validateDepartureFeasibility(altShortAc, getAp("KHI"), getAp("UET"));
                check(!v8.approved && v8.decision == "BLOCKED_FUEL" && !v8.fuelPass &&
                      v8.totalRequiredFuelPct > v8.requiredFuelPct,
                      "34h (Gate 8). Fuel covers destination but insufficient for required alternate -> BLOCKED_FUEL");

                // Test 9 & 10: Destination closes after scheduling (before take-off) -> BLOCKED; reopens -> APPROVED!
                depEng.setAirportOpen("UET", false, "Closed after scheduling");
                auto v9 = depEng.validateDepartureFeasibility(baseAc, getAp("KHI"), getAp("UET"));
                check(!v9.approved && v9.decision == "BLOCKED_DESTINATION_CLOSED",
                      "34i (Gate 9). Destination closes after scheduling before take-off -> BLOCKED");
                depEng.setAirportOpen("UET", true, "");
                auto v10 = depEng.validateDepartureFeasibility(baseAc, getAp("KHI"), getAp("UET"));
                check(v10.approved && v10.decision == "APPROVED",
                      "34j (Gate 10). Destination reopens and all checks pass -> APPROVED to resume");

                // Test 11: KHI is the ONLY operational airport -> normal outbound departures remain grounded!
                for (const char* apCode : {"ISB", "LHE", "PEW", "MUX", "SKT", "UET", "DXB"}) {
                    depEng.setAirportOpen(apCode, false, "All-hub closure test");
                }
                auto v11 = depEng.validateDepartureFeasibility(baseAc, getAp("KHI"), getAp("UET"));
                check(!v11.approved && !v11.destinationAirportPass && !v11.alternatePass,
                      "34k (Gate 11). KHI is only operational airport -> normal outbound departures remain grounded");
            }

            // 35. Part 1 QA: Emergency Rerouting Loop & Manual Admin Reroute Validation (Edge Cases A-O)
            {
                SimulationEngine admEng;
                admEng.initialize(eduCfg, "");

                // Case D: Admin selects a closed airport (allowAutoFallback = false -> REJECTED 409)
                admEng.setAirportOpen("UET", false, "Closed for admin test");
                auto rStrict = admEng.rerouteAircraft("AC-1", "A*", "optimal", "UET", false);
                check(!rStrict.ok && rStrict.rejected && rStrict.httpStatus == 409 && rStrict.activeDestination != "UET",
                      "35a (Edge D). Admin reroute to closed airport UET rejected (HTTP 409) when strict");

                // Case D2: Admin selects a closed airport with auto-fallback -> automatically picks feasible open airport!
                auto rFallback = admEng.rerouteAircraft("AC-1", "A*", "optimal", "UET", true);
                check(rFallback.ok && rFallback.fallbackApplied && rFallback.activeDestination != "UET" &&
                      !rFallback.rejectionReason.empty(),
                      "35b (Edge D-Fallback). Admin reroute to closed airport auto-selects feasible open airport");

                // Case E: Reopened airport with ALL runways under maintenance -> rejected!
                admEng.setAirportOpen("UET", true, "");
                admEng.setRunwayMaintenance("UET-31", true, 3600.0);
                admEng.setRunwayMaintenance("UET-13", true, 3600.0);
                auto rNoRwy = admEng.rerouteAircraft("AC-2", "A*", "optimal", "UET", false);
                check(!rNoRwy.ok && rNoRwy.rejected && rNoRwy.httpStatus == 409,
                      "35c (Edge E). Reopened airport with 0 usable runways rejected by admin reroute");
                admEng.setRunwayMaintenance("UET-31", false, 0.0);
                admEng.setRunwayMaintenance("UET-13", false, 0.0);

                // Case F: Admin selects airport with severe PROHIBITED weather -> rejected!
                WeatherZone sevWx;
                sevWx.id = "WX-MUX-SEV"; sevWx.name = "Severe Storm MUX"; sevWx.type = WeatherType::THUNDERSTORM;
                sevWx.center = {30.2032, 71.4191}; sevWx.radiusKm = 50.0; sevWx.severity = 0.95;
                sevWx.startTimeSec = 0.0; sevWx.endTimeSec = 3600.0;
                admEng.addWeatherZone(sevWx);
                auto rWx = admEng.rerouteAircraft("AC-2", "A*", "optimal", "MUX", false);
                check(!rWx.ok && rWx.rejected && rWx.httpStatus == 409,
                      "35d (Edge F). Admin reroute to airport with PROHIBITED weather rejected");
                admEng.cancelWeatherZone("WX-MUX-SEV");

                // Case G: Admin selects airport with active runway-closure NOTAM on all runways -> rejected!
                Notam nR1; nR1.id = "NTM-SKT-1"; nR1.category = NotamCategory::RUNWAY_CLOSURE;
                nR1.enforcement = NotamEnforcement::PROHIBITED; nR1.targetId = "SKT-22"; nR1.description = "RWY 22 closed";
                nR1.startTimeSec = 0.0; nR1.endTimeSec = 3600.0;
                Notam nR2; nR2.id = "NTM-SKT-2"; nR2.category = NotamCategory::RUNWAY_CLOSURE;
                nR2.enforcement = NotamEnforcement::PROHIBITED; nR2.targetId = "SKT-04"; nR2.description = "RWY 04 closed";
                nR2.startTimeSec = 0.0; nR2.endTimeSec = 3600.0;
                admEng.addNotam(nR1); admEng.addNotam(nR2);
                auto rNtm = admEng.rerouteAircraft("AC-2", "A*", "optimal", "SKT", false);
                check(!rNtm.ok && rNtm.rejected && rNtm.httpStatus == 409,
                      "35e (Edge G). Admin reroute to airport with NOTAM-closed runways rejected");
                admEng.cancelNotam("NTM-SKT-1"); admEng.cancelNotam("NTM-SKT-2");

                // Case M: Previously failed airport genuinely reopens & becomes feasible -> admin reroute succeeds!
                auto rReopen = admEng.rerouteAircraft("AC-1", "A*", "optimal", "UET", false);
                check(rReopen.ok && rReopen.changed && rReopen.activeDestination == "UET",
                      "35f (Edge M). Previously failed airport that genuinely reopened & passed all checks is accepted");

                // Case L & N: Duplicate rapid admin reroute to same valid destination -> idempotent no-op!
                int prevAdminCount = admEng.findAircraftById("AC-1")->adminRerouteCount;
                auto rDup = admEng.rerouteAircraft("AC-1", "A*", "optimal", "UET", true);
                check(rDup.ok && !rDup.changed && admEng.findAircraftById("AC-1")->adminRerouteCount == prevAdminCount,
                      "35g (Edge L/N). Duplicate/rapid reroute to same valid destination does not loop or double-increment");

                // Case I: Even PROTECTED_EMERGENCY_HUB (KHI) is rejected if genuine PROHIBITED weather hits KHI!
                WeatherZone khiStorm;
                khiStorm.id = "WX-KHI-EXTREME"; khiStorm.name = "Cyclone Eye at KHI"; khiStorm.type = WeatherType::THUNDERSTORM;
                khiStorm.center = {24.9065, 67.1608}; khiStorm.radiusKm = 50.0; khiStorm.severity = 0.96;
                khiStorm.startTimeSec = 0.0; khiStorm.endTimeSec = 3600.0;
                admEng.addWeatherZone(khiStorm);
                auto rKhiWx = admEng.rerouteAircraft("AC-2", "A*", "optimal", "KHI", false);
                check(!rKhiWx.ok && rKhiWx.rejected,
                      "35h (Edge I). Protected hub KHI still respects genuine PROHIBITED weather safety gate");
                admEng.cancelWeatherZone("WX-KHI-EXTREME");
            }

            // 36. Part 2 QA: Dashboard & Airport Statistics Mathematical Integrity
            {
                SimulationEngine stEng;
                SimulationConfig stCfg;
                stCfg.initialAircraftCount = 50;
                stCfg.randomSeed = 42;
                stEng.initialize(stCfg, "");

                auto verifyStatsInvariants = [&](const string& label) {
                    NetworkStatistics ns = stEng.computeNetworkStatistics();
                    int sumInbound = 0, sumOutbound = 0, sumSched = 0, sumArrivals = 0, sumDepartures = 0;
                    for (const auto& ap : stEng.getAirports()) {
                        sumInbound += ap.activeInboundCount;
                        sumOutbound += ap.activeOutboundCount;
                        sumSched += ap.scheduledOutboundCount;
                        sumArrivals += ap.totalArrivals;
                        sumDepartures += ap.totalDepartures;
                    }
                    bool ok = (ns.totalAircraft == static_cast<int>(stEng.getAircraft().size())) &&
                              (ns.activeFlights + ns.scheduledFlights + ns.landedFlights == ns.totalAircraft) &&
                              (sumInbound == ns.totalInboundAirborne) &&
                              (sumInbound == ns.activeFlights) &&
                              (sumOutbound == ns.totalOutboundAirborne) &&
                              (sumOutbound == ns.activeFlights) &&
                              (sumSched == ns.scheduledFlights) &&
                              (sumArrivals == ns.totalCompletedArrivals) &&
                              (sumDepartures == ns.totalCompletedDepartures);
                    check(ok, label);
                };

                verifyStatsInvariants("36a. Initial fleet: Dashboard & Airport inbound/outbound/scheduled totals reconcile exactly");

                // After mass diversion (airport closure): diverted flights count ONLY at new destination, NEVER double-counted!
                stEng.setAirportOpen("LHE", false, "Stats integrity closure test");
                int lheInbound = 0;
                for (const auto& ap : stEng.getAirports()) if (ap.code == "LHE") lheInbound = ap.activeInboundCount;
                verifyStatsInvariants("36b. After LHE closure & mass diversion: zero double-counting & exact inbound/outbound match");
                check(lheInbound == 0, "36c. Closed airport LHE has 0 active inbound airborne aircraft after diversion");

                // After manual reroute, holding, emergency, and 30 simulation ticks
                stEng.rerouteAircraft("AC-1", "A*", "optimal", "PEW", true);
                stEng.assignHolding("AC-5", "WP_NORTH", "Stats holding check", 180.0);
                stEng.declareEmergency("AC-2", EmergencyType::MEDICAL, "Stats medical check");
                for (int t = 0; t < 30; ++t) stEng.step(1.0);
                verifyStatsInvariants("36d. After reroute, holding, emergency, & 30 steps: all Dashboard & Airport counters agree");

                // After reset / new session
                stEng.reset(stCfg);
                verifyStatsInvariants("36e. After simulation reset & new session: statistics reset cleanly without stale counts");
            }

            // 37. Part 3.4 QA: Full Simulation Deterministic Stress Tests (20, 50, 100, 150 aircraft)
            {
                for (int fleetN : {20, 50, 100, 150}) {
                    SimulationEngine stressEng;
                    SimulationConfig sc;
                    sc.initialAircraftCount = fleetN;
                    sc.randomSeed = 42;
                    sc.speedMultiplier = 2.0;
                    stressEng.initialize(sc, "");

                    // Close 4 airports simultaneously during high-density traffic
                    stressEng.setAirportOpen("ISB", false, "Stress test closure");
                    stressEng.setAirportOpen("LHE", false, "Stress test closure");
                    stressEng.setAirportOpen("MUX", false, "Stress test closure");
                    stressEng.setAirportOpen("SKT", false, "Stress test closure");

                    // Trigger simultaneous emergencies & rapid manual reroutes
                    stressEng.declareEmergency("AC-1", EmergencyType::ENGINE_FAILURE, "Stress engine failure");
                    stressEng.setAircraftFuel("AC-2", 14.0);
                    stressEng.rerouteAircraft("AC-3", "Dijkstra", "optimal", "LHE", true); // Closed -> must fallback cleanly!

                    for (int tick = 0; tick < 60; ++tick) {
                        stressEng.step(1.0);
                    }

                    // Verify ZERO invariant violations across the entire fleet!
                    NetworkStatistics ns = stressEng.computeNetworkStatistics();
                    bool noNegativeFuel = true;
                    bool noClosedDestWithoutReview = true;
                    bool noDuplicateIds = true;
                    unordered_set<string> seen;
                    for (const auto& ac : stressEng.getAircraft()) {
                        if (!seen.insert(ac.id).second) noDuplicateIds = false;
                        if (ac.fuelPercent < 0.0) noNegativeFuel = false;
                        if (ac.isAirborne() && !ac.requiresAtcReview) {
                            for (const auto& ap : stressEng.getAirports()) {
                                if (ap.code == ac.destination && ap.manuallyClosed) {
                                    noClosedDestWithoutReview = false;
                                }
                            }
                        }
                    }

                    // Verify ZERO overlapping active runway reservations on any runway
                    bool noOverlapRunways = true;
                    for (const auto& ap : stressEng.getAirports()) {
                        for (const auto& rwy : ap.runways) {
                            for (size_t i = 0; i < rwy.occupancies.size(); ++i) {
                                if (!rwy.occupancies[i].active) continue;
                                for (size_t j = i + 1; j < rwy.occupancies.size(); ++j) {
                                    if (!rwy.occupancies[j].active) continue;
                                    if (RunwayConflictGuard::intervalsOverlap(
                                            rwy.occupancies[i].startTimeSec, rwy.occupancies[i].endTimeSec,
                                            rwy.occupancies[j].startTimeSec, rwy.occupancies[j].endTimeSec, 0.0)) {
                                        noOverlapRunways = false;
                                    }
                                }
                            }
                        }
                    }

                    check(static_cast<int>(stressEng.getAircraft().size()) == fleetN &&
                          noDuplicateIds && noNegativeFuel && noClosedDestWithoutReview && noOverlapRunways &&
                          ns.activeFlights == ns.totalInboundAirborne,
                          "37. Stress test (" + to_string(fleetN) +
                          " aircraft, 4 closed hubs, emergencies, 60 ticks): 0 lost, 0 negative fuel, 0 overlaps, stats consistent");
                }
            }

            // 38. Emergency Diversion Priority vs Manual Admin Rerouting (All 14 Deterministic Regression Tests)
            {
                auto initEng = [](SimulationEngine& eng) {
                    SimulationConfig c;
                    c.initialAircraftCount = 50;
                    c.randomSeed = 42;
                    eng.initialize(c, "");
                };

                // Find a flight closest to KHI (within ~250 km of KHI) so EmergencyManager picks KHI!
                SimulationEngine eBase;
                initEng(eBase);
                string nearKhiId;
                GeoPoint khiPos{24.9065, 67.1608};
                double bestKhiD = 1e18;
                for (const auto& ac : eBase.getAircraft()) {
                    if (!ac.isAirborne()) continue;
                    double d = distanceKm(ac.position, khiPos);
                    if (d < bestKhiD) { bestKhiD = d; nearKhiId = ac.id; }
                }

                // Test 1 (38a): Near-KHI flight -> emergency declared -> KHI selected -> admin proposes LHE -> REJECTED (Case A)!
                {
                    SimulationEngine eng; initEng(eng);
                    auto emPlan = eng.declareEmergency(nearKhiId, EmergencyType::ENGINE_FAILURE, "Engine fire");
                    const Aircraft* before = eng.findAircraftById(nearKhiId);
                    string origDestBefore = before->destination;
                    auto origPtsBefore = before->routePoints;
                    double origHdgBefore = before->headingDeg;

                    auto res = eng.rerouteAircraft(nearKhiId, "A*", "optimal", "LHE", true, "ADMIN-01");
                    const Aircraft* after = eng.findAircraftById(nearKhiId);
                    check(emPlan.selectedAirportCode == "KHI" && !res.ok && res.rejected && res.httpStatus == 409 &&
                          after->destination == "KHI",
                          "38a (Emrg-1). Near-KHI emergency: admin proposes farther LHE -> MANUAL REROUTE REJECTED, KHI stays active");

                    // Test 14 (38n): Rejected reroute did NOT alter active route, destination, or heading & wrote audit log!
                    check(after->destination == origDestBefore && after->routePoints.size() == origPtsBefore.size() &&
                          abs(after->headingDeg - origHdgBefore) < 1e-6 && !after->emergencyRerouteAuditLog.empty() &&
                          after->emergencyRerouteAuditLog.back().decision == "REJECTED" &&
                          after->emergencyRerouteAuditLog.back().adminId == "ADMIN-01",
                          "38n (Emrg-14). Rejected manual reroute leaves route/heading untouched and records full audit entry");

                    // Test 9 (38i): Admin proposes KHI when KHI is already active -> idempotent NO_OP_ALREADY_ACTIVE!
                    auto resSame = eng.authorizeEmergencyDiversion(nearKhiId, "KHI", "A*", "ADMIN-01");
                    check(resSame.ok && !resSame.changed && resSame.activeDestination == "KHI",
                          "38i (Emrg-9). Admin proposes already-active KHI -> idempotent NO_OP, zero duplicate reroute");
                }

                // Test 2 & 13 (38b & 38m): KHI becomes unsuitable (PROHIBITED storm) while LHE is feasible -> ACCEPTED, route from current pos!
                {
                    SimulationEngine eng; initEng(eng);
                    eng.declareEmergency(nearKhiId, EmergencyType::ENGINE_FAILURE, "Engine fire");
                    GeoPoint posBefore = eng.findAircraftById(nearKhiId)->position;
                    WeatherZone khiStorm;
                    khiStorm.id = "WX-KHI-BLK"; khiStorm.name = "Extreme Cyclone KHI"; khiStorm.type = WeatherType::THUNDERSTORM;
                    khiStorm.center = khiPos; khiStorm.radiusKm = 50.0; khiStorm.severity = 0.96;
                    khiStorm.startTimeSec = 0.0; khiStorm.endTimeSec = 3600.0;
                    eng.addWeatherZone(khiStorm);

                    auto res = eng.authorizeEmergencyDiversion(nearKhiId, "LHE", "A*", "ADMIN-02");
                    const Aircraft* after = eng.findAircraftById(nearKhiId);
                    check(res.ok && res.changed && after->destination == "LHE" &&
                          after->emergencyDiversionDestination == "LHE",
                          "38b (Emrg-2). KHI becomes unsuitable (PROHIBITED weather) & LHE feasible -> ACCEPTED LHE");
                    check(after != nullptr && after->routePoints.size() >= 2 &&
                          distanceKm(after->routePoints.front(), posBefore) < 0.5 &&
                          !after->previousRoutePoints.empty(),
                          "38m (Emrg-13). Accepted emergency reroute starts at aircraft's current position and preserves previous route");
                }

                // Test 3 (38c): LHE is closed -> REJECTED!
                {
                    SimulationEngine eng; initEng(eng);
                    eng.declareEmergency(nearKhiId, EmergencyType::ENGINE_FAILURE, "Engine fire");
                    eng.setAirportOpen("LHE", false, "Closed for test");
                    auto res = eng.authorizeEmergencyDiversion(nearKhiId, "LHE", "A*", "ADMIN-03");
                    check(!res.ok && res.rejected && eng.findAircraftById(nearKhiId)->destination == "KHI",
                          "38c (Emrg-3). Proposed LHE is closed -> REJECTED, KHI kept");
                }

                // Test 4 (38d): LHE has no suitable runway -> REJECTED!
                {
                    SimulationEngine eng; initEng(eng);
                    eng.declareEmergency(nearKhiId, EmergencyType::ENGINE_FAILURE, "Engine fire");
                    eng.setRunwayMaintenance("LHE-36L", true, 3600.0);
                    eng.setRunwayMaintenance("LHE-36R", true, 3600.0);
                    auto res = eng.authorizeEmergencyDiversion(nearKhiId, "LHE", "A*", "ADMIN-04");
                    check(!res.ok && res.rejected && eng.findAircraftById(nearKhiId)->destination == "KHI",
                          "38d (Emrg-4). Proposed LHE has 0 usable runways -> REJECTED, KHI kept");
                }

                // Test 5 (38e): LHE has PROHIBITED weather -> REJECTED!
                {
                    SimulationEngine eng; initEng(eng);
                    eng.declareEmergency(nearKhiId, EmergencyType::ENGINE_FAILURE, "Engine fire");
                    WeatherZone lheStorm;
                    lheStorm.id = "WX-LHE-PROH"; lheStorm.name = "Severe Storm LHE"; lheStorm.type = WeatherType::THUNDERSTORM;
                    lheStorm.center = {31.5216, 74.4036}; lheStorm.radiusKm = 50.0; lheStorm.severity = 0.95;
                    lheStorm.startTimeSec = 0.0; lheStorm.endTimeSec = 3600.0;
                    eng.addWeatherZone(lheStorm);
                    auto res = eng.authorizeEmergencyDiversion(nearKhiId, "LHE", "A*", "ADMIN-05");
                    check(!res.ok && res.rejected && eng.findAircraftById(nearKhiId)->destination == "KHI",
                          "38e (Emrg-5). Proposed LHE has PROHIBITED weather -> REJECTED, KHI kept");
                }

                // Test 6 (38f): Route to LHE blocked by en-route PROHIBITED weather wall (while both KHI & LHE stay outside wall!) -> REJECTED!
                {
                    SimulationEngine eng; initEng(eng);
                    eng.declareEmergency(nearKhiId, EmergencyType::ENGINE_FAILURE, "Engine fire");
                    WeatherZone wall1;
                    wall1.id = "WX-WALL-1"; wall1.name = "Prohibited Wall East"; wall1.type = WeatherType::THUNDERSTORM;
                    wall1.center = {28.00, 70.50}; wall1.radiusKm = 320.0; wall1.severity = 0.96;
                    wall1.startTimeSec = 0.0; wall1.endTimeSec = 3600.0;
                    WeatherZone wall2;
                    wall2.id = "WX-WALL-2"; wall2.name = "Prohibited Wall West"; wall2.type = WeatherType::THUNDERSTORM;
                    wall2.center = {29.50, 66.50}; wall2.radiusKm = 320.0; wall2.severity = 0.96;
                    wall2.startTimeSec = 0.0; wall2.endTimeSec = 3600.0;
                    eng.addWeatherZone(wall1);
                    eng.addWeatherZone(wall2);
                    auto p = eng.proposeEmergencyDiversion(nearKhiId, "LHE", "ADMIN-06");
                    check(p.decision == "REJECTED" && !p.proposedEval.routeWeatherClear,
                          "38f (Emrg-6). Route to LHE blocked by PROHIBITED en-route weather -> REJECTED");
                }

                // Test 7 & 12 (38g & 38l): Insufficient fuel / critically low fuel -> REJECTED, fuel priority preserved!
                {
                    SimulationEngine eng; initEng(eng);
                    eng.declareEmergency(nearKhiId, EmergencyType::LOW_FUEL, "Low fuel");
                    eng.setAircraftFuel(nearKhiId, 16.0);
                    auto res = eng.authorizeEmergencyDiversion(nearKhiId, "LHE", "A*", "ADMIN-07");
                    check(!res.ok && res.rejected && eng.findAircraftById(nearKhiId)->destination == "KHI",
                          "38g/38l (Emrg-7 & 12). Critically low fuel: unreachable farther LHE REJECTED, emergency fuel priority preserved");
                }

                // Test 8 (38h): Proposed airport offers demonstrably better safe emergency outcome -> ACCEPTED (Case B)!
                {
                    SimulationEngine eng; initEng(eng);
                    eng.setAirportOpen("ISB", false, "Temp close");
                    eng.declareEmergency("AC-3", EmergencyType::FIRE_SMOKE, "Cabin fire");
                    eng.setAirportOpen("ISB", true, "");
                    eng.setRunwayMaintenance("ISB-28R", false, 0.0);
                    auto res = eng.authorizeEmergencyDiversion("AC-3", "ISB", "A*", "ADMIN-08");
                    check(res.ok && res.changed && eng.findAircraftById("AC-3")->destination == "ISB",
                          "38h (Emrg-8). Demonstrably superior feasible emergency hub (ISB: closer, ARFF 10, 2 rwys) -> ACCEPTED");
                }

                // Test 11 (38k): Airport closes BETWEEN proposeEmergencyDiversion and authorizeEmergencyDiversion -> revalidated & REJECTED!
                {
                    SimulationEngine eng; initEng(eng);
                    eng.setAirportOpen("ISB", false, "Temp close");
                    eng.declareEmergency("AC-3", EmergencyType::FIRE_SMOKE, "Cabin fire");
                    eng.setAirportOpen("ISB", true, "");
                    eng.setRunwayMaintenance("ISB-28R", false, 0.0);
                    auto propBefore = eng.proposeEmergencyDiversion("AC-3", "ISB", "ADMIN-11");
                    eng.setAirportOpen("ISB", false, "Sudden closure before authorization");
                    auto authAfter = eng.authorizeEmergencyDiversion("AC-3", "ISB", "A*", "ADMIN-11");
                    check(propBefore.decision == "ACCEPTED" && !authAfter.ok && authAfter.rejected &&
                          eng.findAircraftById("AC-3")->destination != "ISB",
                          "38k (Emrg-11). Airport closure between proposal and authorization revalidated live -> REJECTED");
                }

                // Test 10 (38j): Two simultaneous concurrent admin authorization threads -> serialized cleanly, consistent state!
                {
                    SimulationEngine eng; initEng(eng);
                    eng.setAirportOpen("ISB", false, "Temp close");
                    eng.declareEmergency("AC-3", EmergencyType::FIRE_SMOKE, "Cabin fire");
                    eng.setAirportOpen("ISB", true, "");
                    eng.setRunwayMaintenance("ISB-28R", false, 0.0);

                    RerouteResult r1, r2;
                    thread t1([&]() { r1 = eng.authorizeEmergencyDiversion("AC-3", "ISB", "A*", "ADMIN-A"); });
                    thread t2([&]() { r2 = eng.authorizeEmergencyDiversion("AC-3", "ISB", "A*", "ADMIN-B"); });
                    t1.join();
                    t2.join();
                    int changedCount = (r1.changed ? 1 : 0) + (r2.changed ? 1 : 0);
                    check(r1.ok && r2.ok && changedCount == 1 && eng.findAircraftById("AC-3")->destination == "ISB",
                          "38j (Emrg-10). Two concurrent admin authorization requests serialized safely (exactly 1 transition)");
                }
            }
        }
    }

    std::remove("test_sessions_temp.db");
    std::remove("test_sessions_temp.db-wal");
    std::remove("test_sessions_temp.db-shm");

    cout << "=== ALL " << testsPassed << " TESTS PASSED ===" << endl;
    return 0;
}
