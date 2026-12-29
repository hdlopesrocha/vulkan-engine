#pragma once

#include <cstdint>
#include <cstring>

enum class GeologicalFaultType : std::uint8_t {
    Normal = 0,
    Reverse,
    StrikeSlip,
    Count
};

inline const char* geologicalFaultTypeName(GeologicalFaultType type) {
    switch (type) {
        case GeologicalFaultType::Normal: return "Normal Fault";
        case GeologicalFaultType::Reverse: return "Reverse Fault";
        case GeologicalFaultType::StrikeSlip: return "Strike-Slip Fault";
        default: return "?";
    }
}

inline const char* geologicalFaultTypeKey(GeologicalFaultType type) {
    switch (type) {
        case GeologicalFaultType::Reverse: return "reverse";
        case GeologicalFaultType::StrikeSlip: return "strike-slip";
        default: return "normal";
    }
}

inline GeologicalFaultType geologicalFaultTypeFromKey(const char* key) {
    if (!key) return GeologicalFaultType::Normal;
    if (std::strcmp(key, "reverse") == 0)
        return GeologicalFaultType::Reverse;
    if (std::strcmp(key, "strike-slip") == 0)
        return GeologicalFaultType::StrikeSlip;
    return GeologicalFaultType::Normal;
}
