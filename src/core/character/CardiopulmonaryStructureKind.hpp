#pragma once

#include <cstddef>
#include <cstdint>

// Functional classification of a cardiopulmonary / major-vascular structure
// in the Task 14 anatomical catalogue.
enum class CardiopulmonaryStructureKind : uint32_t {
    HeartChamber = 0,
    HeartWallLayer,
    HeartValve,
    HeartSupport,
    HeartConduction,
    CoronaryArtery,
    CoronaryVein,
    LungLobe,
    LungFissure,
    AirwayTrachea,
    AirwayBronchus,
    AirwayBronchiole,
    AlveolarStructure,
    AlveolarCapillary,
    PleuraPericardium,
    PulmonaryArtery,
    PulmonaryVein,
    SystemicArtery,
    SystemicVein,
    SystemicCapillary,
    Count
};

inline constexpr size_t kCardiopulmonaryStructureKindCount =
    static_cast<size_t>(CardiopulmonaryStructureKind::Count);

const char* cardiopulmonaryStructureKindName(
    CardiopulmonaryStructureKind kind);
