#pragma once

#include <cstdint>

namespace lighting {

// Stable wire/serialization ids for the supported scene light types. New
// types append here (never renumber) so saved scenes keep loading.
enum class LightType : uint8_t {
    Directional = 0,
    Point = 1,
    Count
};

inline constexpr uint32_t kLightTypeCount =
    static_cast<uint32_t>(LightType::Count);

// Human-readable UI label.
inline const char* lightTypeName(LightType type) {
    switch (type) {
        case LightType::Directional: return "Directional Light";
        case LightType::Point: return "Point Light";
        default: return "Unknown Light";
    }
}

} // namespace lighting
