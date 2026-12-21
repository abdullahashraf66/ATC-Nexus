#pragma once

#include "models/airport.h"
#include "algorithms/graph.h"
#include "models/weather.h"
#include <string>
#include <vector>

namespace atc {

struct WeatherLifecycleChanges {
    std::vector<std::string> activatedIds;
    std::vector<std::string> expiredIds;
};

class WeatherManager {
public:
    // Updates SCHEDULED -> ACTIVE -> EXPIRED / CANCELLED states from canonical simTimeSec
    static WeatherLifecycleChanges updateWeatherLifecycles(
        std::vector<WeatherZone>& zones,
        double currentSimTimeSec
    );

    // Evaluates crosswind and visibility against every runway at each airport
    static void applyWeatherToAirports(
        std::vector<Airport>& airports,
        const std::vector<WeatherZone>& zones
    );

    // Exact minimum distance (in km) from geographic point 'pt' to segment [a, b]
    static double pointToSegmentDistKm(
        const GeoPoint& pt,
        const GeoPoint& a,
        const GeoPoint& b
    );

    // Returns true iff segment [a, b] intersects circular weather zone 'z'
    static bool segmentIntersectsZone(
        const GeoPoint& a,
        const GeoPoint& b,
        const WeatherZone& z
    );

    // Returns true iff any segment [pts[i], pts[i+1]] (i >= startSegIdx) intersects an active AVOID or PROHIBITED zone
    static bool routeIntersectsHazard(
        const std::vector<GeoPoint>& pts,
        const std::vector<WeatherZone>& zones,
        size_t startSegIdx = 0
    );

    // Computes routing penalty for a point based on active weather zones
    // Returns >= 100.0 if the point lies inside a PROHIBITED zone
    static double getWeatherPenalty(
        const GeoPoint& pt,
        const std::vector<WeatherZone>& zones
    );

    // Applies active weather penalties/restrictions to all edges in the airspace graph
    static void applyWeatherToGraph(
        AirspaceGraph& graph,
        const std::vector<WeatherZone>& zones
    );

    // Returns weather severity [0.0, 1.0] at a given airport location
    static double getAirportWeatherSeverity(
        const GeoPoint& airportPos,
        const std::vector<WeatherZone>& zones
    );
};

} // namespace atc
