#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/clothing/GarmentDefinition.hpp"

// One catalogue entry: reusable garment definition plus presentation/
// compatibility metadata. Entries are immutable in the built-in catalogue and
// reconstruct deterministically from their definition/document.
class GarmentCatalogueEntry {
public:
    GarmentDefinition definition;
    std::vector<std::string> compatibleMaterialProfiles;
    std::vector<std::string> tags;
    std::string thumbnailId;

    bool validate(std::string* error = nullptr) const;
    uint64_t contentHash() const;
    std::vector<std::string> optionalDetailTypes() const;
};
