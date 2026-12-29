#pragma once

#include <cstdint>

// Fabric family taxonomy for procedural textile appearance. Values append only.
enum class GarmentFabricFamily : uint32_t {
    Cotton = 0,
    Denim,
    Wool,
    Leather,
    Linen,
    Polyester,
    Knitted,
    Rubber,
    Count
};

const char* garmentFabricFamilyKey(GarmentFabricFamily family);
const char* garmentFabricFamilyDisplayName(GarmentFabricFamily family);
bool garmentFabricFamilyFromKey(const char* key, GarmentFabricFamily& out);
