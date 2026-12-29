#pragma once

#include <cstddef>
#include <cstdint>

// Simplified geological rock/lithology categories. These are geological
// properties, not visual material IDs; material appearance remains owned by
// the existing GeologicalClass/geologicalMaterialKey and procedural material
// library.
enum class GeologicalRockType : std::uint8_t {
    Granite = 0,
    Limestone,
    Sandstone,
    Shale,
    Basalt,
    Metamorphic,
    UnconsolidatedSediment,
    Count
};

inline constexpr std::size_t kGeologicalRockTypeCount =
    static_cast<std::size_t>(GeologicalRockType::Count);

const char* geologicalRockTypeName(GeologicalRockType type);
const char* geologicalRockTypeKey(GeologicalRockType type);
GeologicalRockType geologicalRockTypeFromKey(const char* key);
