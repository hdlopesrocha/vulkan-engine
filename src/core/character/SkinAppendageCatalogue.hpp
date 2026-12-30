#pragma once

#include <string>
#include <vector>

#include "src/core/character/SkinAppendage.hpp"

// Regional hair follicle, sebaceous, eccrine, apocrine and nail appendage
// distribution catalogue. Densities and depths vary by region and side;
// palms/soles are hairless with high eccrine density, scalp/face have hair
// follicles and sebaceous glands, axilla/inguinal regions carry apocrine
// glands, and nail beds/folds are present on hand and foot digits.
class SkinAppendageCatalogue {
public:
    static std::vector<SkinAppendage> createDefaultHuman();
    static const SkinAppendage* find(
        const std::vector<SkinAppendage>& appendages, const char* id);
    static bool validate(const std::vector<SkinAppendage>& appendages,
                         std::string* error = nullptr);
};
