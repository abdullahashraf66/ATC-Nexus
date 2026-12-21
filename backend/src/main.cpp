#include "core/server.h"
#include "core/simulation_engine.h"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>

using namespace std;

int main() {
    int port = 8080;
    if (const char* envPort = getenv("PORT")) {
        port = atoi(envPort);
    }

    string dbPath = "data/atc_nexus.db";
    if (const char* envDb = getenv("ATC_DB_PATH")) {
        dbPath = envDb;
    }

    atc::SimulationEngine engine;
    atc::SimulationConfig cfg;
    cfg.initialAircraftCount = 12;
    cfg.randomSeed = 42;
    cfg.speedMultiplier = 3.0;

    engine.initialize(cfg, dbPath);

    // Background 4 Hz simulation tick thread (250ms steps for smooth radar motion at all speeds)
    atomic<bool> keepTicking{true};
    thread simThread([&engine, &keepTicking]() {
        while (keepTicking.load()) {
            engine.step(0.25);
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
        }
    });

    atc::ApiServer server(engine);
    server.start("0.0.0.0", port);

    keepTicking.store(false);
    if (simThread.joinable()) simThread.join();
    return 0;
}
