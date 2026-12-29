#pragma once

#include <cstdint>
#include <cstring>

enum class GeologicalFoldStyle : std::uint8_t {
    Anticline = 0,
    Syncline,
    Count
};

inline const char* geologicalFoldStyleName(GeologicalFoldStyle style) {
    switch (style) {
        case GeologicalFoldStyle::Anticline: return "Anticline";
        case GeologicalFoldStyle::Syncline: return "Syncline";
        default: return "?";
    }
}

inline const char* geologicalFoldStyleKey(GeologicalFoldStyle style) {
    return style == GeologicalFoldStyle::Syncline ? "syncline" : "anticline";
}

inline GeologicalFoldStyle geologicalFoldStyleFromKey(const char* key) {
    return key && std::strcmp(key, "syncline") == 0
               ? GeologicalFoldStyle::Syncline
               : GeologicalFoldStyle::Anticline;
}
