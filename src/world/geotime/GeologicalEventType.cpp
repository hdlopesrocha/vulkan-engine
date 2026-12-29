#include "src/world/geotime/GeologicalEventType.hpp"

#include <cstring>

const char* geologicalEventTypeName(GeologicalEventType type) {
    switch (type) {
        case GeologicalEventType::TectonicUplift: return "Tectonic Uplift";
        case GeologicalEventType::TectonicSubsidence:
            return "Tectonic Subsidence";
        case GeologicalEventType::MountainBuilding:
            return "Mountain Building";
        case GeologicalEventType::Folding: return "Folding";
        case GeologicalEventType::Faulting: return "Faulting";
        case GeologicalEventType::Sedimentation: return "Sedimentation";
        case GeologicalEventType::Compaction: return "Compaction";
        case GeologicalEventType::HydraulicErosion:
            return "Hydraulic Erosion";
        case GeologicalEventType::ThermalErosion: return "Thermal Erosion";
        case GeologicalEventType::Weathering: return "Weathering";
        case GeologicalEventType::RiverIncision: return "River Incision";
        case GeologicalEventType::Glacial: return "Glacial";
        case GeologicalEventType::SeaLevelChange: return "Sea-Level Change";
        case GeologicalEventType::Volcanic: return "Volcanic";
        default: return "Unknown";
    }
}

const char* geologicalEventTypeKey(GeologicalEventType type) {
    switch (type) {
        case GeologicalEventType::TectonicUplift: return "tectonic-uplift";
        case GeologicalEventType::TectonicSubsidence:
            return "tectonic-subsidence";
        case GeologicalEventType::MountainBuilding:
            return "mountain-building";
        case GeologicalEventType::Folding: return "folding";
        case GeologicalEventType::Faulting: return "faulting";
        case GeologicalEventType::Sedimentation: return "sedimentation";
        case GeologicalEventType::Compaction: return "compaction";
        case GeologicalEventType::HydraulicErosion:
            return "hydraulic-erosion";
        case GeologicalEventType::ThermalErosion: return "thermal-erosion";
        case GeologicalEventType::Weathering: return "weathering";
        case GeologicalEventType::RiverIncision: return "river-incision";
        case GeologicalEventType::Glacial: return "glacial";
        case GeologicalEventType::SeaLevelChange: return "sea-level-change";
        case GeologicalEventType::Volcanic: return "volcanic";
        default: return "unknown";
    }
}

GeologicalEventType geologicalEventTypeFromKey(const char* key) {
    if (!key) return GeologicalEventType::TectonicUplift;
    for (int i = 0; i < static_cast<int>(kGeologicalEventTypeCount); ++i) {
        const auto type = static_cast<GeologicalEventType>(i);
        if (std::strcmp(key, geologicalEventTypeKey(type)) == 0)
            return type;
    }
    return GeologicalEventType::TectonicUplift;
}

bool geologicalEventUsesErosionSolver(GeologicalEventType type) {
    return type == GeologicalEventType::HydraulicErosion ||
           type == GeologicalEventType::ThermalErosion ||
           type == GeologicalEventType::Weathering ||
           type == GeologicalEventType::RiverIncision;
}

bool geologicalEventProducesLayer(GeologicalEventType type) {
    return type == GeologicalEventType::Sedimentation ||
           type == GeologicalEventType::Glacial ||
           type == GeologicalEventType::Volcanic ||
           type == GeologicalEventType::SeaLevelChange ||
           geologicalEventUsesErosionSolver(type);
}
