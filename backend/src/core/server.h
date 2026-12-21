#pragma once

#include "core/simulation_engine.h"
#include <string>

namespace atc {

class ApiServer {
public:
    explicit ApiServer(SimulationEngine& engine);
    void start(const std::string& host, int port);

private:
    SimulationEngine& engine_;
};

} // namespace atc
