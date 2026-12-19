#pragma once

#include <string>

#include "src/core/animation/AnimationValueType.hpp"
#include "src/core/animation/InterpolationMode.hpp"

// Registration metadata for one animatable engine property. The timeline UI
// and serializer are driven by descriptors; adding a new property only needs
// registerProperty() plus an app-side resolver, never timeline changes.
struct AnimationPropertyDescriptor {
    std::string id;
    std::string displayName;
    std::string category;
    AnimationValueType type = AnimationValueType::Float;
    InterpolationMode defaultInterpolation = InterpolationMode::Linear;
    bool hasRange = false;
    float minValue = -1000000.0f;
    float maxValue = 1000000.0f;
    bool supported = true;
    std::string note;
};
