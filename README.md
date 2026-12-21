# ATC Nexus

**Autonomous Multi-Airport Air Traffic Management & Safety Simulation System**

![C++17](https://img.shields.io/badge/Backend-C%2B%2B17-00599C?logo=cplusplus&logoColor=white)
![React 18](https://img.shields.io/badge/Frontend-React%2018%20%2B%20TypeScript-61DAFB?logo=react&logoColor=101715)
![Vite](https://img.shields.io/badge/Bundler-Vite%206-646CFF?logo=vite&logoColor=white)
![Tailwind CSS](https://img.shields.io/badge/Styling-Tailwind%20CSS-06B6D4?logo=tailwindcss&logoColor=white)
![SQLite3](https://img.shields.io/badge/Database-SQLite3-003B57?logo=sqlite&logoColor=white)
![CMake](https://img.shields.io/badge/Build-CMake%20%2B%20Ninja-064F8C?logo=cmake&logoColor=white)

> **Educational Simulation Notice:** ATC Nexus is a university Data Structures & Algorithms (**CS-250**) simulation project. It is **not** certified for operational air traffic control and does not interface with live radar, aircraft transponders, weather, or official NOTAM feeds.

---

## Table of Contents

1. [Project Overview & Objectives](#1-project-overview--objectives)
2. [Key Features & Functional Modules](#2-key-features--functional-modules)
3. [System Architecture](#3-system-architecture)
4. [Technology Stack](#4-technology-stack)
5. [Algorithms & Data Structures Implemented](#5-algorithms--data-structures-implemented)
6. [Database Overview & Download Instructions](#6-database-overview--download-instructions)
7. [Project Folder Structure](#7-project-folder-structure)
8. [Installation Prerequisites](#8-installation-prerequisites)
9. [Local Setup & Execution Instructions](#9-local-setup--execution-instructions)
10. [Backend & Frontend Startup Commands](#10-backend--frontend-startup-commands)
11. [Testing Instructions](#11-testing-instructions)
12. [Deployment Overview](#12-deployment-overview)
13. [Limitations & Educational-Use Disclaimer](#13-limitations--educational-use-disclaimer)
14. [Contributors](#14-contributors)

---

## 1. Project Overview & Objectives

Modern air traffic management requires continuous coordination across interconnected airports, runways, airspace sectors, weather systems, NOTAM restrictions, ground vehicles, and emergency services. Coordination failures can trigger mid-air separation losses, runway incursions, cascading network delays, and unsafe diversion decisions.

**ATC Nexus** models an automated, multi-airport air traffic management network in **Core C++17**, exposed through an HTTP REST API to a real-time **React + TypeScript** radar dashboard and backed by **SQLite3** persistence.

### Core Objectives
- Simulate simultaneous multi-airport air traffic operations across **8 regional hubs**, **10 geographic airspace sectors**, and **8 en-route navigation waypoints**.
- Implement all core pathfinding, conflict prediction, scheduling, load balancing, delay propagation, and safety-validation algorithms natively in **C++17** using standard STL containers and custom graph/rule structures.
- Enforce deterministic, auditable operational safety rules—including **6-gate pre-departure validation**, **runway surface conflict prevention**, **emergency diversion priority**, and **time-based weather/NOTAM lifecycles**.
- Record structured events, algorithmic decisions, and black-box replay snapshots into **SQLite3** for post-session inspection.

---

## 2. Key Features & Functional Modules

### Multi-Airport Network (8 Hubs & Protected Fallback)
| Code | Airport | City | Runways (Length) | Operational Role |
|---|---|---|---|---|
| **ISB** | Islamabad International | Islamabad | `28L` (3,660 m), `28R` (3,660 m) | Major Hub (`28R` starts under scheduled maintenance) |
| **LHE** | Allama Iqbal International | Lahore | `36L` (3,360 m), `36R` (2,900 m) | Major Hub |
| **KHI** | Jinnah International | Karachi | `25L` (3,400 m), `25R` (3,200 m) | **`PROTECTED_EMERGENCY_HUB`** (`KHI-25L` protected fallback runway) |
| **PEW** | Bacha Khan International | Peshawar | `35` (2,743 m), `17` (2,743 m) | Regional Hub |
| **MUX** | Multan International | Multan | `36` (3,200 m), `18` (2,700 m) | Regional Hub |
| **SKT** | Sialkot International | Sialkot | `22` (3,600 m), `04` (3,600 m) | Regional Hub |
| **UET** | Quetta International | Quetta | `31` (3,658 m), `13` (3,000 m) | Regional Hub |
| **DXB** | Dubai International (Regional) | Dubai | `30L` (4,447 m), `30R` (4,000 m) | International Corridor Hub |

### Core Modules
- **Live ATC Radar Scope & Fleet Lifecycle:** Tracks aircraft across `SCHEDULED`, `TAXIING`, `TAKEOFF`, `CLIMBING`, `EN_ROUTE`, `DESCENDING`, `APPROACH`, `HOLDING`, `LANDING`, `LANDED`, `DIVERTED`, and `EMERGENCY` states with continuous fuel burn, reserve monitoring, refuelling, and clean travelled/active/previous/emergency route visualization.
- **Flight Routing Engine (Dijkstra & A\*):** Computes optimal and genuinely distinct alternative routes from an aircraft's live position over a dynamically weighted airway graph incorporating weather penalties, NOTAM blocks, and sector congestion.
- **Predictive Collision Detection & Resolution (CPA / TCPA):** Predicts Closest Point of Approach (`CPA`) and Time to CPA (`TCPA`) across airborne pairs against configurable horizontal (`9.26 km` / 5 NM) and vertical (`1,000 ft`) separation minima and resolves conflicts with secondary-conflict verification.
- **Runway Scheduler & Surface Conflict Guard:** Uses a priority-queue runway scheduler (comparing FIFO vs. emergency-prioritized allocation) paired with a time-interval overlap guard (`60 s` safety buffer) that blocks incompatible aircraft landing/takeoff and fire-brigade/ground-vehicle runway crossings and proposes the earliest safe clearance window.
- **Mandatory 6-Gate Pre-Departure Validation:** Central rule engine checking **Fuel Feasibility → Departure Airport → Destination Airport → Weather → NOTAM Restrictions → Route & Alternate Feasibility** before takeoff clearance.
- **Time-Based Weather & NOTAM Management:** Supports `PROHIBITED`, `AVOID`, and `CAUTION` enforcement classifications with active validity windows (`startTimeSec` → `endTimeSec`), automatic lifecycle transitions (`SCHEDULED` → `ACTIVE` → `EXPIRED`), and hazard-destination diversion math.
- **Emergency Management & Ground Staff Coordination:** Ranks candidate diversion airports by distance, usable runways, weather severity, capacity, fuel feasibility, and ARFF category; enforces emergency diversion priority against inferior manual reroutes; dispatches and releases airport **ARFF**, **Medical**, and **Ops Safety** ground teams without double-booking.
- **Airspace Sector Management & Load Balancing:** Monitors 10 geographic sectors, logs controller handoffs, and applies congestion-weighted A\* rerouting when sectors exceed capacity.
- **Ground Movement & Taxiway Routing:** Routes ground support and fire-brigade vehicles across an airport taxiway graph and enforces runway-crossing clearances via the Surface Conflict Guard.
- **Cascading Delay Prediction & Recovery:** Propagates upstream flight delays across an interconnected flight-leg DAG using Kahn's Topological Sort and computes recovery schedules.
- **Event Logging, Decision Explainer & Black-Box Replay:** Persists sessions, categorized events, structured algorithmic explanations, and periodic aircraft state frames to SQLite3 for timeline scrubbing and session management.
- **Operational Scenarios (A–G) & DSA Laboratory:** Built-in reproducible scenarios (Collision, Runway Guard, Airport Closure, NOTAM, Cascading Delay, Sector Overload, Emergency) plus a live Dijkstra/A\*/BFS/DFS comparison lab.

---

## 3. System Architecture

ATC Nexus follows a decoupled client–server architecture where all simulation state, graph computations, safety rules, and SQLite persistence live strictly inside the standalone C++17 backend.

```mermaid
flowchart LR
    UI["React 18 + TypeScript UI<br/>(Vite + Tailwind CSS)"]
    API["REST API Server<br/>(cpp-httplib + nlohmann/json)"]
    SIM["C++17 SimulationEngine<br/>(4 Hz Background Tick Loop)"]
    ALG["DSA & Safety Modules<br/>(Dijkstra, A*, CPA/TCPA, PQ,<br/>Kahn's Sort, Rule Engine)"]
    DB[("SQLite3 Database<br/>data/atc_nexus.db")]

    UI -- "HTTP JSON Polling & Commands" --> API
    API -- "Thread-Safe Calls (recursive_mutex)" --> SIM
    SIM <--> ALG
    SIM -- "WAL Mode Persistence<br/>(Sessions, Events, Decisions, Replay)" --> DB
```

### Key REST API Surface (`backend/src/core/server.cpp`)
- **Telemetry & State:** `GET /api/health`, `GET /api/dashboard`, `GET /api/simulation/status`, `GET /api/flights`, `GET /api/flights/:id`, `GET /api/airports`, `GET /api/runways`, `GET /api/airspace/sectors`, `GET /api/weather`, `GET /api/notams`, `GET /api/emergencies`, `GET /api/ground`, `GET /api/analytics`
- **Simulation Controls:** `POST /api/simulation/{start,pause,resume,reset,speed,generate-traffic}`
- **Flight, Diversion & Safety Operations:** `POST /api/flights/:id/{reroute,set-fuel,declare-emergency,propose-emergency-diversion,authorize-emergency-diversion,hold,release-hold}`, `GET /api/flights/:id/{diversion-candidates,departure-check}`
- **Network & Hazard Controls:** `POST /api/airports/status`, `POST /api/runways/maintenance`, `POST /api/weather/toggle`, `POST /api/notams`, `POST /api/notams/:id/activate`, `POST /api/airspace/balance`, `POST /api/ground/{dispatch,test-incursion}`
- **Analytics, Scenarios & Persistence:** `POST /api/delays/simulate`, `POST /api/scenarios/run`, `POST /api/dsa/{route,traversal}`, `GET /api/{events,replay,sessions}`, `GET /api/sessions/:id/{events,replay}`, `DELETE /api/sessions/:id`

---

## 4. Technology Stack

| Layer | Technology | Purpose |
|---|---|---|
| **Core Backend** | **C++17** (Standard Library / STL) | Simulation engine, physics/movement loop, operational rule engine, and all DSA implementations |
| **HTTP REST Server** | **cpp-httplib** (`backend/third_party/httplib.h`) | Embedded multi-threaded HTTP/1.1 REST API server with CORS support |
| **JSON Serialization** | **nlohmann/json** (`backend/third_party/json.hpp`) | Request parsing and telemetry/replay JSON serialization |
| **Database** | **SQLite3** (C API, WAL mode) | Local persistent storage for sessions, events, decisions, weather, NOTAMs, and replay frames |
| **Build System** | **CMake 3.16+** & **Ninja** | Cross-platform C++17 build configuration for `atc_core`, `atc_server`, and `atc_tests` |
| **Frontend** | **React 18**, **TypeScript 5.6**, **Vite 6** | Multi-page operational dashboard and interactive live SVG radar scope |
| **Styling & Icons** | **Tailwind CSS 3.4**, **Lucide React** | Dark aviation glassmorphic interface and icons |
| **Automated Testing** | **C++ Test Harness (`atc_tests`)**, **Node.js**, **Playwright Core** | Unit, regression, stress, live HTTP API, and real-browser E2E testing |

---

## 5. Algorithms & Data Structures Implemented

All algorithms are implemented from scratch in C++17 under `backend/src/algorithms/` and `backend/src/managers/`:

| Algorithm / Data Structure | Implementation File | Role in ATC Nexus |
|---|---|---|
| **Weighted Adjacency-List Graph** (`unordered_map`, `vector`) | `backend/src/algorithms/graph.cpp` | Models the 16-node regional airspace (8 airports + 8 waypoints) and airport taxiway networks with dynamic weather/congestion/NOTAM edge weights |
| **Dijkstra's Shortest Path** (Min-Heap `priority_queue`) | `backend/src/algorithms/route_planner.cpp` | Computes minimum-cost feasible flight and taxiway paths over weighted airspace/ground edges |
| **A\* Search** (Haversine heuristic + Min-Heap) | `backend/src/algorithms/route_planner.cpp` | Heuristic-guided shortest pathfinding with measured node expansion counts and execution latency, plus edge-penalized alternative route calculation |
| **Breadth-First Search (BFS)** (`queue`) & **Depth-First Search (DFS)** (`stack`) | `backend/src/algorithms/graph.cpp` | Airspace network connectivity reachability analysis exposed in the DSA Laboratory |
| **Kinematic CPA & TCPA Vector Projection** | `backend/src/algorithms/collision_detection.cpp` | Pairwise 3D trajectory lookahead (`300 s` window) to detect horizontal/vertical separation violations |
| **Conflict Resolution with Secondary Verification** | `backend/src/algorithms/conflict_resolution.cpp` | Evaluates altitude, speed, and heading maneuvers and verifies the chosen maneuver introduces no secondary conflicts |
| **Priority Queue Runway Scheduler** (`priority_queue`) | `backend/src/algorithms/runway_scheduler.cpp` | Schedules arrivals/departures with `90 s` separation, prioritizing emergencies and comparing total delay against FIFO |
| **Interval Overlap Checking (`RunwayConflictGuard`)** | `backend/src/algorithms/runway_conflict_guard.cpp` | Detects overlapping runway reservations with a `60 s` safety buffer to block aircraft vs. ground-vehicle runway incursions and find the earliest safe window |
| **Kahn's Topological Sort (DAG BFS)** | `backend/src/algorithms/delay_prediction.cpp` | Propagates delays across dependent multi-leg flight rotations and computes schedule recovery savings |
| **Congestion-Weighted Sector Load Balancing** | `backend/src/algorithms/load_balancer.cpp` | Penalizes overloaded sector edges and reroutes flights via A\* to balance controller workload |
| **Multi-Factor Emergency Diversion Scoring** | `backend/src/managers/emergency_manager.cpp` | Evaluates and ranks all open airports across distance, usable runway length, weather, capacity, fuel reserves, and ARFF category |
| **6-Gate Pre-Departure Validation & Holding Rule Engine** | `backend/src/managers/operational_rule_engine.cpp` | Enforces sequential fuel, origin, destination, weather, NOTAM, and route/alternate safety gates plus holding fuel checks and ground team dispatch |

---

## 6. Database Overview & Download Instructions

### Database Download

Because the populated SQLite history database is excluded from version control (`.gitignore` ignores `data/` and `*.db`), you can download the pre-populated database containing saved simulation sessions, events, decisions, and black-box replay frames from Google Drive:

**Download Link:**
https://drive.google.com/file/d/1-M9aExIg8wD7HOvsB3TzTwpRf1SqaUYr/view?usp=sharing

### Required Placement & Exact Path

As defined in `backend/src/main.cpp` (`string dbPath = "data/atc_nexus.db";`) and `backend/.env.example`:

1. Download the SQLite database file from the Google Drive link above.
2. Create the `data/` directory in the **project root** if it does not already exist.
3. Place the downloaded file inside `data/` with the exact filename **`atc_nexus.db`**:

```text
<project-root>/data/atc_nexus.db
```

> **Note:**
> - If you run the server from the project root (including via `start-atc.bat`), it automatically opens `data/atc_nexus.db`.
> - You can override the path using the `ATC_DB_PATH` environment variable (for example, `ATC_DB_PATH=/app/data/atc_nexus.db` in Docker/Render).
> - If `data/atc_nexus.db` is absent on startup, the backend automatically creates a fresh SQLite database and initializes the full schema in WAL mode.

### SQLite Schema (`backend/src/core/database.cpp`)

Foreign keys (`PRAGMA foreign_keys = ON`) and Write-Ahead Logging (`PRAGMA journal_mode = WAL`) are enabled on open across six tables:

| Table | Purpose |
|---|---|
| `sessions` | Tracks each simulation session (`session_id`, timestamps, status, seed, fleet size, duration, aggregate counters) |
| `events` | Chronological categorized operational events (`CONFLICT`, `RUNWAY`, `NOTAM`, `EMERGENCY`, `WEATHER`, `SECTOR`, `SCENARIO`, `SYSTEM`) |
| `decisions` | Structured algorithmic decision explanations (problem, algorithm, action, reason, alternatives considered, result) |
| `replay_frames` | Periodic black-box aircraft state snapshots (`aircraft_json`, active flight count, conflict count) for timeline playback |
| `weather_events` | Persisted weather cell lifecycle records per session |
| `notam_records` | Persisted NOTAM restriction records per session |

---

## 7. Project Folder Structure

```text
ATC/
├── backend/
│   ├── src/
│   │   ├── algorithms/                  # Core DSA & optimization implementations
│   │   │   ├── collision_detection.{h,cpp}
│   │   │   ├── conflict_resolution.{h,cpp}
│   │   │   ├── delay_prediction.{h,cpp}
│   │   │   ├── graph.{h,cpp}
│   │   │   ├── load_balancer.{h,cpp}
│   │   │   ├── route_planner.{h,cpp}
│   │   │   ├── runway_conflict_guard.{h,cpp}
│   │   │   └── runway_scheduler.{h,cpp}
│   │   ├── core/                        # Simulation loop, scenarios, SQLite & REST API
│   │   │   ├── database.{h,cpp}
│   │   │   ├── scenario_engine.cpp
│   │   │   ├── server.{h,cpp}
│   │   │   └── simulation_engine.{h,cpp}
│   │   ├── managers/                    # Domain managers & safety rule engine
│   │   │   ├── decision_explainer.{h,cpp}
│   │   │   ├── emergency_manager.{h,cpp}
│   │   │   ├── event_logger.{h,cpp}
│   │   │   ├── ground_movement.{h,cpp}
│   │   │   ├── notam_manager.{h,cpp}
│   │   │   ├── operational_rule_engine.{h,cpp}
│   │   │   ├── sector_manager.{h,cpp}
│   │   │   └── weather_manager.{h,cpp}
│   │   ├── models/                      # Domain entities & shared types
│   │   │   ├── aircraft.{h,cpp}
│   │   │   ├── airport.{h,cpp}
│   │   │   ├── flight.h
│   │   │   ├── ground_vehicle.h
│   │   │   ├── notam.h
│   │   │   ├── runway.{h,cpp}
│   │   │   ├── sector.h
│   │   │   ├── types.h
│   │   │   └── weather.h
│   │   └── main.cpp                     # Server entry point (4 Hz tick thread + HTTP server)
│   ├── tests/
│   │   └── test_all.cpp                 # C++17 unit, scenario, regression & stress test suite
│   ├── third_party/
│   │   ├── httplib.h                    # Single-header C++ HTTP server
│   │   └── json.hpp                     # nlohmann/json single-header library
│   ├── .env.example
│   ├── CMakeLists.txt
│   └── Dockerfile
├── data/
│   └── atc_nexus.db                     # SQLite database (download from Google Drive link)
├── frontend/
│   ├── src/
│   │   ├── components/                  # Reusable radar, layout & modal components
│   │   │   ├── AircraftDetailPanel.tsx
│   │   │   ├── ConfirmModal.tsx
│   │   │   ├── EmergencyModal.tsx
│   │   │   ├── MainLayout.tsx
│   │   │   └── RadarCanvas.tsx
│   │   ├── pages/                       # 12 application views
│   │   │   ├── AirportsPage.tsx
│   │   │   ├── AirspacePage.tsx
│   │   │   ├── AnalyticsPage.tsx
│   │   │   ├── DashboardPage.tsx
│   │   │   ├── DsaLabPage.tsx
│   │   │   ├── EmergenciesPage.tsx
│   │   │   ├── EventLogsPage.tsx
│   │   │   ├── FlightQueuePage.tsx
│   │   │   ├── GroundOpsPage.tsx
│   │   │   ├── NotamPage.tsx
│   │   │   ├── SettingsPage.tsx
│   │   │   └── WeatherPage.tsx
│   │   ├── api.ts                       # Typed REST API client
│   │   ├── App.tsx                      # Root router & state orchestration
│   │   ├── index.css                    # Tailwind + glassmorphic & animation styles
│   │   ├── main.tsx                     # React entry point
│   │   ├── types.ts                     # Shared TypeScript interfaces
│   │   ├── useSimulation.ts             # Polling & interpolation snapshot hook
│   │   └── vite-env.d.ts
│   ├── .env.example
│   ├── index.html
│   ├── package.json
│   ├── package-lock.json
│   ├── postcss.config.js
│   ├── tailwind.config.js
│   ├── tsconfig.json
│   ├── vercel.json
│   └── vite.config.ts
├── tests/
│   ├── api_integration_test.mjs         # Live HTTP API integration test script
│   └── e2e_playwright_test.mjs          # Real Chrome/Edge Playwright E2E UI test script
├── .gitignore
├── README.md
├── render.yaml                          # Render Docker deployment manifest
├── run-all-tests.bat                    # Automated Windows build + full QA pipeline
├── start-atc.bat                        # One-click Windows local launcher
└── stop-atc.bat                         # Clean Windows process stopper
```

---

## 8. Installation Prerequisites

- **C++17 Compiler:** GCC (`g++` with C++17 support — e.g., MSYS2 UCRT64 on Windows or `g++` on Linux) or Clang
- **Build Tools:** CMake `>= 3.16` and Ninja (or Make)
- **SQLite3 Development Library:** `libsqlite3-dev` (Linux) or `mingw-w64-ucrt-x86_64-sqlite3` (MSYS2 UCRT64 on Windows)
- **Node.js & npm:** Node.js `>= 18` for the React/Vite frontend and integration/E2E test scripts
- **Browser (for E2E tests only):** Google Chrome or Microsoft Edge installed locally (used by `tests/e2e_playwright_test.mjs` via `playwright-core`)

---

## 9. Local Setup & Execution Instructions

### 1. Place the SQLite Database
Download `atc_nexus.db` from the [Database Download](#database-download) link and place it at:
```text
data/atc_nexus.db
```

### 2. Configure Environment Variables (Optional for Local Defaults)
- **Backend** (`backend/.env.example`):
  ```env
  PORT=8080
  ATC_DB_PATH=data/atc_nexus.db
  ```
- **Frontend** (`frontend/.env.example`):
  ```env
  VITE_API_BASE_URL=http://localhost:8080
  ```

### 3. Build the C++17 Backend
From the project root:
```bash
cmake -S backend -B backend/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build backend/build
```
This builds three targets in `backend/build/`:
- `libatc_core.a` — Core C++17 simulation & DSA static library
- `atc_server` (`atc_server.exe` on Windows) — HTTP REST API server
- `atc_tests` (`atc_tests.exe` on Windows) — Automated C++17 test executable

### 4. Install Frontend Dependencies
```bash
cd frontend
npm install
```

---

## 10. Backend & Frontend Startup Commands

### Option A — One-Click Windows Launcher (Recommended on Windows)
From the project root, double-click or run:
```bat
start-atc.bat
```
- Automatically builds `backend\build\atc_server.exe` if missing and installs `frontend\node_modules` if missing.
- Automatically selects the first free port among `8080`, `8085`, `8088`, and `9080` to avoid local port conflicts.
- Verifies `/api/health`, starts the Vite dev server on `http://localhost:5173`, and opens the app in your default browser.
- To stop both local processes cleanly without deleting `data\atc_nexus.db`:
```bat
stop-atc.bat
```

### Option B — Manual Startup (Windows / Linux / macOS)

**Terminal 1 — Start the C++17 Backend (from project root so `data/atc_nexus.db` resolves correctly):**
```bash
# Windows (PowerShell)
$env:PORT="8080"; $env:ATC_DB_PATH="data/atc_nexus.db"; .\backend\build\atc_server.exe

# Linux / macOS
PORT=8080 ATC_DB_PATH=data/atc_nexus.db ./backend/build/atc_server
```
Verify backend health at `http://localhost:8080/api/health`.

**Terminal 2 — Start the React + Vite Frontend:**
```bash
cd frontend
npm run dev
```
Open `http://localhost:5173` in your browser.

**Production Frontend Build:**
```bash
cd frontend
npm run build
```

---

## 11. Testing Instructions

ATC Nexus includes three automated testing layers:

1. **C++17 Core, DSA, Scenario & Stress Test Suite (`backend/tests/test_all.cpp`)**
   - Verifies Dijkstra & A\* routing, BFS/DFS traversals, CPA/TCPA collision detection & resolution, runway conflict guard, priority-queue runway scheduling, Kahn's delay propagation, Scenarios A–G, SQLite session/replay persistence, 6-gate pre-departure safety validation, emergency diversion priority, and multi-aircraft stress runs.
   ```bash
   # Windows
   .\backend\build\atc_tests.exe

   # Linux / macOS (or via CTest)
   ./backend/build/atc_tests
   ctest --test-dir backend/build --output-on-failure
   ```
2. **Live HTTP API Integration Suite (`tests/api_integration_test.mjs`)**
   - Starts or targets a live `atc_server` instance and verifies REST API endpoints, dashboard/airport parity, closure refusals on the protected hub, rerouting, weather/NOTAM controls, and session lifecycle.
   ```bash
   ATC_TEST_API_URL=http://127.0.0.1:8080 node tests/api_integration_test.mjs
   ```
3. **Real-Browser Playwright E2E UI Suite (`tests/e2e_playwright_test.mjs`)**
   - Drives Chrome/Edge against the live frontend and backend to verify dashboard telemetry, airport closures/reopening, closed-destination reroute fallback, emergency priority enforcement, weather/NOTAM/ground/DSA/analytics views, and zero console errors.
   ```bash
   ATC_TEST_API_URL=http://127.0.0.1:8080 ATC_TEST_FRONTEND_URL=http://127.0.0.1:5173 node tests/e2e_playwright_test.mjs
   ```

### Full Automated Pipeline (Windows)
Run all stages end-to-end (C++ build, C++ tests, TypeScript typecheck, Vite production build, isolated API integration tests, and isolated Playwright E2E tests):
```bat
run-all-tests.bat
```
*(Uses an isolated temporary database `data\test_qa_isolated.db` on port `8095` and cleans it up automatically without modifying `data\atc_nexus.db`.)*

### Latest Verified Test Results
- **C++17 Test Suite (`atc_tests.exe`):** `125 / 125 PASSED`
- **Frontend TypeScript (`tsc --noEmit`) & Vite Production Build:** `0 errors`
- **Playwright Browser E2E Suite (`e2e_playwright_test.mjs`):** `14 / 14 PASSED`, `0` console errors

---

## 12. Deployment Overview

Local execution runs both services on `localhost`, whereas online deployment separates the containerized C++17 backend from the static React frontend:

### Backend Deployment — Render (Docker)
Configured via `render.yaml` and `backend/Dockerfile`:
- **Build Context:** `./backend`
- **Multi-stage Docker Build:** Compiles `atc_server` and runs `./build/atc_tests` during the image build step, then copies the compiled binary into a minimal `ubuntu:24.04` runtime image with `libsqlite3-0`.
- **Health Check:** `/api/health`
- **Environment Variables:** `PORT=8080` (injected by Render) and `ATC_DB_PATH=/app/data/atc_nexus.db` (attach a persistent disk on Render if historical SQLite data must survive redeploys).

### Frontend Deployment — Vercel
Configured via `frontend/vercel.json`:
- **Root Directory:** `frontend`
- **Build Command:** `npm run build` (`tsc --noEmit && vite build`)
- **Output Directory:** `dist`
- **SPA Routing Rewrite:** All routes (`/(.*)`) rewrite to `/index.html` so direct URLs (`/weather`, `/airports`, `/settings`, etc.) and page refreshes work cleanly.
- **Environment Variable:** Set `VITE_API_BASE_URL` in Vercel to your deployed Render backend URL (without a trailing slash).

---

## 13. Limitations & Educational-Use Disclaimer

- **Not Certified for Real-World ATC:** ATC Nexus is strictly an academic and educational simulator built for university coursework (**CS-250 Data Structures & Algorithms**). It must never be used for real-world flight planning, air traffic control, or safety-critical operations.
- **Simulated Data Feeds:** All radar tracks, weather zones, NOTAMs, runway statuses, fuel burn rates, and airport telemetry are internally simulated; no real ADS-B, METAR/TAF, or aviation authority feeds are connected.
- **Simplified Aviation Physics & Geography:** Aircraft kinematics use simplified 2D/altitude waypoint kinematics, fixed separation thresholds, and a 16-node regional graph rather than full 4D aircraft performance models, real SIDs/STARs, or international airway charts.
- **Protected Emergency Hub Abstraction:** Designating `KHI` (`KHI-25L`) as `PROTECTED_EMERGENCY_HUB` is a simulation fallback safety net to prevent cascading network deadlocks during extreme stress tests, not a claim that any physical airport remains unconditionally open in real emergencies.

---

## 14. Contributors

Developed as a BSCS 3rd Semester **Data Structures & Algorithms (CS-250)** course project.

- **Project Team:** ATC Nexus Contributors (BSCS — CS-250)
