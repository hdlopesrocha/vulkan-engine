#pragma once

#include <cstdint>

// Result of layering compatibility evaluation between garment instances.
enum class OutfitCompatibilityStatus : uint32_t {
    Allowed = 0,
    AllowedWithAdjustment,
    RequiresConfirmation,
    Incompatible,
    Count
};

const char* outfitCompatibilityStatusKey(OutfitCompatibilityStatus status);
const char* outfitCompatibilityStatusDisplayName(OutfitCompatibilityStatus status);
bool outfitCompatibilityStatusFromKey(const char* key,
                                      OutfitCompatibilityStatus& out);
