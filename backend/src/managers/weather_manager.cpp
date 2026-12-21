#include "managers/weather_manager.h"
#include <algorithm>
#include <cmath>

using namespace std;

namespace atc {

WeatherLifecycleChanges WeatherManager::updateWeatherLifecycles(
    vector<WeatherZone>& zones,
    double currentSimTimeSec
) {
    WeatherLifecycleChanges changes;
    for (auto& z : zones) {
        bool wasActive = z.active;
        bool changed = z.updateLifecycle(currentSimTimeSec);
        if (changed) {
            if (!wasActive && z.active) {
                changes.activatedIds.push_back(z.id);
            } else if (wasActive && !z.active) {
                changes.expiredIds.push_back(z.id);
            }
        }
    }
    return changes;
}

void WeatherManager::applyWeatherToAirports(
    vector<Airport>& airports,
    const vector<WeatherZone>& zones
) {
    for (auto& ap : airports) {
        // Default benign weather at airport if no active zone covers it
        double worstWindKts = 8.0;
        double worstWindDir = 270.0;
        double worstVisKm = 10.0;

        for (const auto& z : zones) {
            if (!z.active || z.type == WeatherType::CLEAR) continue;
            if (distanceKm(ap.position, z.center) <= z.radiusKm) {
                if (z.windSpeedKts > worstWindKts) {
                    worstWindKts = z.windSpeedKts;
                    worstWindDir = z.windDirectionDeg;
                }
                if (z.visibilityKm < worstVisKm) {
                    worstVisKm = z.visibilityKm;
                }
            }
        }

        for (auto& rwy : ap.runways) {
            rwy.evaluateWeatherSuitability(worstWindKts, worstWindDir, worstVisKm);
        }
        ap.open = ap.isOperational();
    }
}

// Exact minimum distance (in km) from a geographic point 'pt' to line segment [a, b]
double WeatherManager::pointToSegmentDistKm(
    const GeoPoint& pt,
    const GeoPoint& a,
    const GeoPoint& b
) {
    double cosLat = max(0.1, cos(degreesToRadians((a.lat + b.lat) * 0.5)));
    double ax = 0.0, ay = 0.0;
    double bx = (b.lon - a.lon) * 111.32 * cosLat;
    double by = (b.lat - a.lat) * 111.32;
    double px = (pt.lon - a.lon) * 111.32 * cosLat;
    double py = (pt.lat - a.lat) * 111.32;

    double abSq = bx * bx + by * by;
    double t = 0.0;
    if (abSq > 1e-9) {
        t = clamp((px * bx + py * by) / abSq, 0.0, 1.0);
    }
    double projX = ax + t * bx;
    double projY = ay + t * by;
    double dx = px - projX;
    double dy = py - projY;
    return sqrt(dx * dx + dy * dy);
}

bool WeatherManager::segmentIntersectsZone(
    const GeoPoint& a,
    const GeoPoint& b,
    const WeatherZone& z
) {
    if (!z.active || z.type == WeatherType::CLEAR) return false;
    return pointToSegmentDistKm(z.center, a, b) <= z.radiusKm;
}

bool WeatherManager::routeIntersectsHazard(
    const vector<GeoPoint>& pts,
    const vector<WeatherZone>& zones,
    size_t startSegIdx
) {
    if (pts.size() < 2) return false;
    for (size_t i = startSegIdx; i + 1 < pts.size(); ++i) {
        for (const auto& z : zones) {
            if (!z.active) continue;
            string enf = z.enforcementCategory();
            if (enf != "AVOID" && enf != "PROHIBITED") continue;
            if (segmentIntersectsZone(pts[i], pts[i + 1], z)) {
                return true;
            }
        }
    }
    return false;
}

double WeatherManager::getWeatherPenalty(
    const GeoPoint& pt,
    const vector<WeatherZone>& zones
) {
    double maxPenalty = 0.0;
    for (const auto& z : zones) {
        if (!z.active || z.type == WeatherType::CLEAR) continue;
        double d = distanceKm(pt, z.center);
        if (d <= z.radiusKm) {
            string enf = z.enforcementCategory();
            if (enf == "PROHIBITED") {
                return 100.0;
            }
            if (enf == "AVOID") {
                maxPenalty = max(maxPenalty, 6.0);
            } else {
                maxPenalty = max(maxPenalty, 0.60);
            }
        }
    }
    return maxPenalty;
}

// Checks EVERY route segment against active weather zones using exact point-to-segment distance.
void WeatherManager::applyWeatherToGraph(
    AirspaceGraph& graph,
    const vector<WeatherZone>& zones
) {
    auto& adj = graph.getMutableAdjacencyList();
    for (auto& kv : adj) {
        for (auto& edge : kv.second) {
            if (!graph.hasNode(edge.fromId) || !graph.hasNode(edge.toId)) continue;
            const GeoPoint& p1 = graph.getNode(edge.fromId).position;
            const GeoPoint& p2 = graph.getNode(edge.toId).position;

            double worstPenalty = 0.0;
            bool hardProhibited = false;

            for (const auto& z : zones) {
                if (!z.active || z.type == WeatherType::CLEAR) continue;
                if (segmentIntersectsZone(p1, p2, z)) {
                    string enf = z.enforcementCategory();
                    if (enf == "PROHIBITED") {
                        hardProhibited = true;
                        worstPenalty = 100.0;
                        break;
                    } else if (enf == "AVOID") {
                        worstPenalty = max(worstPenalty, 6.0);
                    } else {
                        worstPenalty = max(worstPenalty, 0.60);
                    }
                }
            }

            edge.weatherPenalty = max(edge.weatherPenalty, worstPenalty);
            if (hardProhibited) {
                edge.restricted = true;
            }
        }
    }
}

double WeatherManager::getAirportWeatherSeverity(
    const GeoPoint& airportPos,
    const vector<WeatherZone>& zones
) {
    double worst = 0.0;
    for (const auto& z : zones) {
        if (!z.active || z.type == WeatherType::CLEAR) continue;
        if (distanceKm(airportPos, z.center) <= z.radiusKm) {
            worst = max(worst, z.severity);
        }
    }
    return worst;
}

} // namespace atc
