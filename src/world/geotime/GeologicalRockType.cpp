#include "src/world/geotime/GeologicalRockType.hpp"

#include <cstring>

const char* geologicalRockTypeName(GeologicalRockType type) {
    switch (type) {
        case GeologicalRockType::Granite: return "Granite";
        case GeologicalRockType::Limestone: return "Limestone";
        case GeologicalRockType::Sandstone: return "Sandstone";
        case GeologicalRockType::Shale: return "Shale";
        case GeologicalRockType::Basalt: return "Basalt";
        case GeologicalRockType::Metamorphic: return "Metamorphic Rock";
        case GeologicalRockType::UnconsolidatedSediment:
            return "Unconsolidated Sediment";
        default: return "Unknown";
    }
}

const char* geologicalRockTypeKey(GeologicalRockType type) {
    switch (type) {
        case GeologicalRockType::Granite: return "granite";
        case GeologicalRockType::Limestone: return "limestone";
        case GeologicalRockType::Sandstone: return "sandstone";
        case GeologicalRockType::Shale: return "shale";
        case GeologicalRockType::Basalt: return "basalt";
        case GeologicalRockType::Metamorphic: return "metamorphic";
        case GeologicalRockType::UnconsolidatedSediment:
            return "unconsolidated-sediment";
        default: return "granite";
    }
}

GeologicalRockType geologicalRockTypeFromKey(const char* key) {
    if (!key) return GeologicalRockType::Granite;
    for (std::size_t i = 0; i < kGeologicalRockTypeCount; ++i) {
        const auto type = static_cast<GeologicalRockType>(i);
        if (std::strcmp(key, geologicalRockTypeKey(type)) == 0) return type;
    }
    return GeologicalRockType::Granite;
}
