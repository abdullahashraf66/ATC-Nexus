cmake_minimum_required(VERSION 3.16)
project(atc_nexus VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)

set(ATC_CORE_SOURCES
    # Domain Models
    src/models/aircraft.cpp
    src/models/airport.cpp
    src/models/runway.cpp

    # DSA & Optimization Algorithms
    src/algorithms/graph.cpp
    src/algorithms/route_planner.cpp
    src/algorithms/collision_detection.cpp
    src/algorithms/conflict_resolution.cpp
    src/algorithms/runway_conflict_guard.cpp
    src/algorithms/runway_scheduler.cpp
    src/algorithms/load_balancer.cpp
    src/algorithms/delay_prediction.cpp

    # Operational Managers & Safety Rules
    src/managers/sector_manager.cpp
    src/managers/weather_manager.cpp
    src/managers/notam_manager.cpp
    src/managers/emergency_manager.cpp
    src/managers/ground_movement.cpp
    src/managers/operational_rule_engine.cpp
    src/managers/decision_explainer.cpp
    src/managers/event_logger.cpp

    # Simulation Engine, Scenarios & Persistence
    src/core/scenario_engine.cpp
    src/core/simulation_engine.cpp
    src/core/database.cpp
)

# Standalone C++17 simulation & DSA core library
add_library(atc_core STATIC ${ATC_CORE_SOURCES})
target_include_directories(atc_core PUBLIC src)
if(TARGET SQLite3::SQLite3)
    target_link_libraries(atc_core PUBLIC SQLite3::SQLite3 Threads::Threads)
else()
    target_link_libraries(atc_core PUBLIC SQLite::SQLite3 Threads::Threads)
endif()

# REST API server executable
add_executable(atc_server src/main.cpp src/core/server.cpp)
target_include_directories(atc_server PRIVATE third_party)
target_link_libraries(atc_server PRIVATE atc_core)
if(WIN32)
    target_link_libraries(atc_server PRIVATE ws2_32)
endif()

# Unit & Scenario Test Suite
add_executable(atc_tests tests/test_all.cpp)
target_link_libraries(atc_tests PRIVATE atc_core)

enable_testing()
add_test(NAME atc_nexus_all_tests COMMAND atc_tests)
