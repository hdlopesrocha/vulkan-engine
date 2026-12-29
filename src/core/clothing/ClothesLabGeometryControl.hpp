#pragma once

#include <string>

// UI-facing descriptor for one contextual geometry/construction parameter,
// derived from an actual component in the selected garment definition.
struct ClothesLabGeometryControl {
    std::string componentId;
    std::string parameter;
    std::string label;
    std::string unit;
    float value = 0.0f;
    float defaultValue = 0.0f;
    float minValue = 0.0f;
    float maxValue = 1.0f;
    bool overridden = false;
};
