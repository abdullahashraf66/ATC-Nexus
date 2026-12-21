#pragma once

#include "models/types.h"
#include <string>
#include <vector>

namespace atc {

// Represents a scheduled flight leg for cascading delay analysis
struct FlightLeg {
    std::string flightId;
    std::string callsign;
    std::string aircraftTail;
    std::string origin;
    std::string destination;

    double scheduledDepartureMin = 0.0;
    double scheduledArrivalMin = 60.0;
    double turnaroundMinutes = 30.0;

    double initialDelayMin = 0.0;
    double predictedDepartureDelayMin = 0.0;
    double predictedArrivalDelayMin = 0.0;

    double recoveredDepartureDelayMin = 0.0;
    double recoveredArrivalDelayMin = 0.0;
    std::string recoveryAction = "None";

    std::vector<std::string> dependentFlightIds;
};

} // namespace atc
