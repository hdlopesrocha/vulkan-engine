#pragma once

#include <cstdint>

// Optional authoritative geometry classification supplied from exact source
// evidence (never inferred from residency absence). Used by mapping only when
// the source state permits that classification.
enum class ProgressiveGeometryEvidence : std::uint8_t {
    Unknown = 0,
    Empty,
    Solid,
    Surface
};

inline constexpr const char* progressiveGeometryEvidenceName(
    ProgressiveGeometryEvidence evidence) {
    switch (evidence) {
        case ProgressiveGeometryEvidence::Unknown: return "Unknown";
        case ProgressiveGeometryEvidence::Empty: return "Empty";
        case ProgressiveGeometryEvidence::Solid: return "Solid";
        case ProgressiveGeometryEvidence::Surface: return "Surface";
    }
    return "Unknown";
}
