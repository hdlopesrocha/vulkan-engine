#pragma once

#include <cstdint>

// Named fit profiles are data presets over regional garment fit parameters.
// Values append only; string keys are persistent.
enum class GarmentFitProfile : uint32_t {
    Fitted = 0,
    Regular,
    Loose,
    Oversized,
    Count
};

const char* garmentFitProfileKey(GarmentFitProfile profile);
const char* garmentFitProfileDisplayName(GarmentFitProfile profile);
bool garmentFitProfileFromKey(const char* key, GarmentFitProfile& out);
