#pragma once

#include "models/types.h"
#include <string>
#include <vector>

namespace atc {

struct GroundVehicle {
    std::string id;
    std::string callsign;
    VehicleType type = VehicleType::FIRE_BRIGADE;
    std::string airportCode;
    std::string currentNode;
    std::string targetNode;
    std::string crossingRunwayId;
    std::string status = "STANDBY"; // STANDBY, MOVING, HOLDING_SHORT, CROSSING, BLOCKED
    std::string lastClearanceMessage;
    std::vector<std::string> assignedTaxiRoute;
};

// Airport Emergency Ground Staff team (ICAO Annex 14 ARFF + Medical + Operations Safety)
struct EmergencyTeam {
    std::string teamId;             // e.g., "ARFF-ISB-1"
    std::string airportCode;        // e.g., "ISB"
    std::string role;               // FIRE_RESCUE, MEDICAL_RESPONSE, OPERATIONS_SAFETY
    std::string status = "AVAILABLE"; // AVAILABLE, DISPATCHED, ON_SCENE, RETURNING
    std::string assignedAircraftId;
    std::string assignedCallsign;
    std::string emergencyType;
    double dispatchedAtSec = -1.0;
    double releasedAtSec = -1.0;
    int personnelCount = 6;
    std::string equipmentSummary;
};

} // namespace atc
