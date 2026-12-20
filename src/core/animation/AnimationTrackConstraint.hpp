#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// One deterministic post-evaluation constraint on a property track. Known
// types: clamp/min_max/limit (min,max), wrap (min, period), quantize (step),
// normalize (quaternion normalize). Parameters are typed JSON values.
struct AnimationTrackConstraint {
    std::string type = "clamp";
    geojson::Value parameters;
    bool enabled = true;

    AnimationTrackConstraint() {
        parameters.type = geojson::Value::Type::Object;
    }
};
