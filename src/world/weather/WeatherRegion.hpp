#pragma once

#include <array>
#include <string>

#include <glm/glm.hpp>

#include "src/world/weather/WeatherRegionType.hpp"

// One editable weather system/region on the Weather Laboratory map. Positions
// and extents are world-space kilometres (consistent across chunks/scale).
// Fronts/zones may carry a world-space polyline of up to 8 control points.
struct WeatherRegion {
    WeatherRegionType type = WeatherRegionType::HighPressure;
    std::string name;
    bool enabled = true;
    float xKm = 0.0f;
    float zKm = 0.0f;
    float extentKm = 120.0f;
    float widthKm = 80.0f;
    float strength = 0.6f;
    float directionDeg = 0.0f;
    float speedKmh = 0.0f;
    float temperatureDeltaC = 0.0f;
    float humidityDelta = 0.0f;
    float pressureDeltaHpa = 0.0f;
    float verticalMotion = 0.0f;
    float convectionDelta = 0.0f;
    float precipitationDelta = 0.0f;
    float windX = 0.0f;
    float windZ = 0.0f;
    float curvature = 0.0f;
    std::array<glm::vec2, 8> points{};
    int pointCount = 0;

    // Factory with sensible defaults for a region type.
    static WeatherRegion make(WeatherRegionType type, float xKm, float zKm);
    void sanitize();
};
