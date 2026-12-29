#include "src/core/clothing/OutfitCompatibilityStatus.hpp"

#include <cstring>

const char* outfitCompatibilityStatusKey(OutfitCompatibilityStatus status) {
    switch (status) {
        case OutfitCompatibilityStatus::Allowed: return "allowed";
        case OutfitCompatibilityStatus::AllowedWithAdjustment:
            return "allowed_with_adjustment";
        case OutfitCompatibilityStatus::RequiresConfirmation:
            return "requires_confirmation";
        case OutfitCompatibilityStatus::Incompatible: return "incompatible";
        case OutfitCompatibilityStatus::Count: break;
    }
    return "unknown";
}

const char* outfitCompatibilityStatusDisplayName(OutfitCompatibilityStatus status) {
    switch (status) {
        case OutfitCompatibilityStatus::Allowed: return "Allowed";
        case OutfitCompatibilityStatus::AllowedWithAdjustment:
            return "Allowed with adjustment";
        case OutfitCompatibilityStatus::RequiresConfirmation:
            return "Requires confirmation";
        case OutfitCompatibilityStatus::Incompatible: return "Incompatible";
        case OutfitCompatibilityStatus::Count: break;
    }
    return "Unknown";
}

bool outfitCompatibilityStatusFromKey(const char* key,
                                      OutfitCompatibilityStatus& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(OutfitCompatibilityStatus::Count); ++i) {
        const auto status = static_cast<OutfitCompatibilityStatus>(i);
        if (std::strcmp(outfitCompatibilityStatusKey(status), key) == 0) {
            out = status;
            return true;
        }
    }
    return false;
}
