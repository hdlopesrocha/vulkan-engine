#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Authored LOD policy thresholds. Distances are metres; projected size
// thresholds are fractions of viewport height. Hysteresis avoids flicker.
struct BotanicalLodPolicy {
    float nearDistance = 45.0f;
    float intermediateDistance = 160.0f;
    float farDistance = 650.0f;
    float cullDistance = 2400.0f;
    float nearScreenSize = 0.085f;
    float intermediateScreenSize = 0.026f;
    float farScreenSize = 0.007f;
    float hysteresis = 0.12f;
    float crossFadeFraction = 0.12f;
    float densityScaleNear = 1.0f;
    float densityScaleIntermediate = 0.72f;
    float densityScaleFar = 0.34f;
    float densityScaleVeryFar = 0.12f;

    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
