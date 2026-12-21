#pragma once

#include "models/types.h"
#include <string>
#include <vector>

namespace atc {

struct Sector {
    std::string id;
    std::string name;
    std::string controllerName;

    // Geographic bounding box
    double minLat = 0.0;
    double maxLat = 0.0;
    double minLon = 0.0;
    double maxLon = 0.0;

    int capacity = 18;
    int currentAircraftCount = 0;
    int incomingCount = 0;
    int outgoingCount = 0;
    bool restricted = false;
    std::string restrictionReason;

    std::vector<std::string> aircraftIds;

    bool containsPoint(const GeoPoint& pt) const {
        return pt.lat >= minLat && pt.lat <= maxLat &&
               pt.lon >= minLon && pt.lon <= maxLon;
    }

    double loadRatio() const {
        if (capacity <= 0) return 1.0;
        return static_cast<double>(currentAircraftCount) / static_cast<double>(capacity);
    }
};

} // namespace atc
