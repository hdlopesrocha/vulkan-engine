#pragma once

#include <string>
#include <vector>

#include "src/core/character/AdiposeCompartment.hpp"

// Deterministic regional subcutaneous adipose compartments (scalp/face,
// neck, breast/anterior/posterior thorax, abdomen, flanks, lumbar, gluteal,
// limbs and feet). Each compartment has distinct thickness distribution,
// septa organization and compression response.
class AdiposeCompartmentCatalogue {
public:
    static std::vector<AdiposeCompartment> createDefaultHuman();
    static const AdiposeCompartment* find(
        const std::vector<AdiposeCompartment>& compartments, const char* id);
    static bool validate(const std::vector<AdiposeCompartment>& compartments,
                         std::string* error = nullptr);
};
