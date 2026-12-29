#pragma once

#include <cstddef>
#include <cstdint>

// Data-driven geological event kinds. Approximations reuse existing erosion
// solvers where applicable; none is a full planetary/mantle/fluid simulation.
enum class GeologicalEventType : std::uint8_t {
    TectonicUplift = 0,
    TectonicSubsidence,
    MountainBuilding,
    Folding,
    Faulting,
    Sedimentation,
    Compaction,
    HydraulicErosion,
    ThermalErosion,
    Weathering,
    RiverIncision,
    Glacial,
    SeaLevelChange,
    Volcanic,
    Count
};

inline constexpr std::size_t kGeologicalEventTypeCount =
    static_cast<std::size_t>(GeologicalEventType::Count);

const char* geologicalEventTypeName(GeologicalEventType type);
const char* geologicalEventTypeKey(GeologicalEventType type);
GeologicalEventType geologicalEventTypeFromKey(const char* key);
bool geologicalEventUsesErosionSolver(GeologicalEventType type);
bool geologicalEventProducesLayer(GeologicalEventType type);
