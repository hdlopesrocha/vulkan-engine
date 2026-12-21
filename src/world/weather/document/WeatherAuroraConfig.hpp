#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/weather/AuroraType.hpp"

// Climate-aware aurora suitability and appearance. Climate profiles describe
// regional visibility/suitability; deterministic geomagnetic activity schedules
// actual events at runtime.
struct WeatherAuroraConfig {
    struct Activity {
        float baseLevel = 0.25f;
        float maximumLevel = 1.0f;
        float eventProbability = 0.20f;
        float minDurationMinutes = 10.0f;
        float maxDurationMinutes = 90.0f;
    };
    struct Visibility {
        bool cloudAttenuation = true;
        bool atmosphericAttenuation = true;
        float minimumDarkness = 0.70f;
    };
    struct Appearance {
        AuroraType type = AuroraType::Ifs;
        float intensity = 1.0f;
        float speed = 0.5f;
        float coverage = 0.5f;
        float height = 0.75f;
        float twist = 0.4f;
        int iterations = 32;
        float glow = 0.5f;
        glm::vec3 colorLow{0.16f, 1.0f, 0.45f};
        glm::vec3 colorHigh{0.45f, 0.25f, 0.95f};
    };

    bool enabled = false;
    float propensity = 0.0f; // 0..1 regional suitability
    float geomagneticLatitudeDeg = 40.0f;
    float minimumSunElevationDeg = -8.0f;
    Activity activity;
    Visibility visibility;
    Appearance appearance;

    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    static bool fromJson(const geojson::Value& node,
                         WeatherAuroraConfig& out,
                         std::string* error = nullptr);
};
