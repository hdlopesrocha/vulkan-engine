#include "src/world/weather/WeatherRegion.hpp"

#include <algorithm>
#include <cmath>

WeatherRegion WeatherRegion::make(WeatherRegionType type, float xKm, float zKm) {
    WeatherRegion r;
    r.type = type;
    r.name = weatherRegionTypeDisplayName(type);
    r.xKm = xKm;
    r.zKm = zKm;
    switch (type) {
        case WeatherRegionType::HighPressure:
            r.extentKm = 320.0f; r.widthKm = 320.0f; r.strength = 0.75f;
            r.pressureDeltaHpa = 10.0f; r.temperatureDeltaC = 1.5f;
            r.humidityDelta = -0.18f; r.verticalMotion = -0.15f;
            r.convectionDelta = -0.15f; r.speedKmh = 8.0f;
            break;
        case WeatherRegionType::LowPressure:
            r.extentKm = 280.0f; r.widthKm = 280.0f; r.strength = 0.75f;
            r.pressureDeltaHpa = -12.0f; r.temperatureDeltaC = -0.5f;
            r.humidityDelta = 0.20f; r.verticalMotion = 0.22f;
            r.convectionDelta = 0.25f; r.speedKmh = 14.0f;
            break;
        case WeatherRegionType::ColdFront:
            r.extentKm = 260.0f; r.widthKm = 95.0f; r.strength = 0.85f;
            r.temperatureDeltaC = -4.0f; r.humidityDelta = 0.12f;
            r.pressureDeltaHpa = -4.0f; r.verticalMotion = 0.25f;
            r.convectionDelta = 0.25f; r.precipitationDelta = 0.25f;
            r.speedKmh = 32.0f; r.directionDeg = 0.0f;
            break;
        case WeatherRegionType::WarmFront:
            r.extentKm = 280.0f; r.widthKm = 130.0f; r.strength = 0.70f;
            r.temperatureDeltaC = 3.0f; r.humidityDelta = 0.18f;
            r.pressureDeltaHpa = -2.0f; r.verticalMotion = 0.12f;
            r.convectionDelta = 0.10f; r.precipitationDelta = 0.20f;
            r.speedKmh = 18.0f; r.directionDeg = 0.0f;
            break;
        case WeatherRegionType::StationaryFront:
            r.extentKm = 260.0f; r.widthKm = 110.0f; r.strength = 0.65f;
            r.humidityDelta = 0.15f; r.verticalMotion = 0.15f;
            r.convectionDelta = 0.12f; r.precipitationDelta = 0.20f;
            r.speedKmh = 0.0f; r.directionDeg = 0.0f;
            break;
        case WeatherRegionType::OccludedFront:
            r.extentKm = 250.0f; r.widthKm = 110.0f; r.strength = 0.80f;
            r.temperatureDeltaC = -1.5f; r.humidityDelta = 0.18f;
            r.pressureDeltaHpa = -5.0f; r.verticalMotion = 0.22f;
            r.convectionDelta = 0.20f; r.precipitationDelta = 0.30f;
            r.speedKmh = 24.0f; r.directionDeg = 0.0f;
            break;
        case WeatherRegionType::StormCell:
            r.extentKm = 160.0f; r.widthKm = 160.0f; r.strength = 0.85f;
            r.pressureDeltaHpa = -9.0f; r.temperatureDeltaC = -1.0f;
            r.humidityDelta = 0.18f; r.verticalMotion = 0.55f;
            r.convectionDelta = 0.45f; r.precipitationDelta = 0.55f;
            r.speedKmh = 15.0f;
            break;
        case WeatherRegionType::ConvectiveCell:
            r.extentKm = 130.0f; r.widthKm = 130.0f; r.strength = 0.65f;
            r.humidityDelta = 0.12f; r.verticalMotion = 0.35f;
            r.convectionDelta = 0.35f; r.precipitationDelta = 0.20f;
            r.speedKmh = 10.0f;
            break;
        case WeatherRegionType::PrecipitationRegion:
            r.extentKm = 180.0f; r.widthKm = 180.0f; r.strength = 0.75f;
            r.humidityDelta = 0.12f; r.precipitationDelta = 0.55f;
            break;
        case WeatherRegionType::WindZone:
            r.extentKm = 220.0f; r.widthKm = 140.0f; r.strength = 0.70f;
            r.windX = 8.0f; r.windZ = 4.0f;
            break;
        case WeatherRegionType::Count:
            break;
    }
    r.sanitize();
    return r;
}

void WeatherRegion::sanitize() {
    int typeIndex = static_cast<int>(type);
    if (typeIndex < 0 || typeIndex >= kWeatherRegionTypeCount) {
        type = WeatherRegionType::HighPressure;
    }
    if (name.empty()) name = weatherRegionTypeDisplayName(type);
    if (name.size() > 48) name.resize(48);
    xKm = std::clamp(xKm, -100000.0f, 100000.0f);
    zKm = std::clamp(zKm, -100000.0f, 100000.0f);
    extentKm = std::clamp(extentKm, 5.0f, 2000.0f);
    widthKm = std::clamp(widthKm, 5.0f, 2000.0f);
    strength = std::clamp(strength, 0.0f, 1.5f);
    directionDeg = std::fmod(directionDeg, 360.0f);
    if (directionDeg < 0.0f) directionDeg += 360.0f;
    speedKmh = std::clamp(speedKmh, 0.0f, 150.0f);
    temperatureDeltaC = std::clamp(temperatureDeltaC, -25.0f, 25.0f);
    humidityDelta = std::clamp(humidityDelta, -0.6f, 0.6f);
    pressureDeltaHpa = std::clamp(pressureDeltaHpa, -40.0f, 40.0f);
    verticalMotion = std::clamp(verticalMotion, -1.0f, 1.0f);
    convectionDelta = std::clamp(convectionDelta, -0.6f, 0.9f);
    precipitationDelta = std::clamp(precipitationDelta, -0.5f, 1.0f);
    windX = std::clamp(windX, -40.0f, 40.0f);
    windZ = std::clamp(windZ, -40.0f, 40.0f);
    curvature = std::clamp(curvature, -1.0f, 1.0f);
    pointCount = std::clamp(pointCount, 0, 8);
    for (int i = 0; i < pointCount; ++i) {
        points[static_cast<size_t>(i)].x =
            std::clamp(points[static_cast<size_t>(i)].x, -100000.0f, 100000.0f);
        points[static_cast<size_t>(i)].y =
            std::clamp(points[static_cast<size_t>(i)].y, -100000.0f, 100000.0f);
    }
    if (pointCount >= 2) {
        // A drawn polyline defines the system centre and normal from its
        // world-space control points so the map and simulation stay aligned.
        glm::vec2 centroid(0.0f);
        for (int i = 0; i < pointCount; ++i) {
            centroid += points[static_cast<size_t>(i)];
        }
        centroid /= static_cast<float>(pointCount);
        xKm = centroid.x;
        zKm = centroid.y;
        const glm::vec2 chord = points[static_cast<size_t>(pointCount - 1)] -
                                points[0];
        const float len = std::sqrt(chord.x * chord.x + chord.y * chord.y);
        if (len > 1.0e-3f) {
            // Normal is chord rotated -90 degrees: a +Z line has normal +X
            // (matching the scalar front convention directionDeg == 0).
            const float nX = chord.y / len;
            const float nZ = -chord.x / len;
            float deg = std::atan2(nZ, nX) * 57.2957795f;
            if (deg < 0.0f) deg += 360.0f;
            directionDeg = deg;
        }
    } else if (pointCount == 1) {
        xKm = points[0].x;
        zKm = points[0].y;
    }
}
