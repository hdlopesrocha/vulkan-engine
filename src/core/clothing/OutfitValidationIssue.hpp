#pragma once

#include <string>

#include "src/core/clothing/OutfitCompatibilityStatus.hpp"

// One outfit validation/compatibility/clearance diagnostic with offending
// garment/region attribution. Errors prevent loading/equipping; warnings
// report adjustments/confirmations needed without blocking.
struct OutfitValidationIssue {
    bool error = false;
    OutfitCompatibilityStatus status = OutfitCompatibilityStatus::Allowed;
    std::string code;
    std::string message;
    std::string garmentA;
    std::string garmentB;
    std::string region;
    float clearance = 0.0f;
};
