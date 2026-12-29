#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "src/core/clothing/GarmentCatalogueEntry.hpp"
#include "src/core/clothing/GarmentCatalogueFilter.hpp"
#include "src/core/clothing/GarmentDocument.hpp"

// Data-driven garment catalogue: stable-ID registration, validation, built-in
// catalogue construction, directory loading/export of `.vkclothing` v1 assets,
// deterministic queries and category/material metadata. Geometry engine and
// renderer never hardcode catalogue entries.
class GarmentCatalogue {
public:
    static GarmentCatalogue createBuiltin();

    bool add(const GarmentCatalogueEntry& entry,
             std::string* error = nullptr);
    bool addDefinition(const GarmentDefinition& definition,
                       const std::vector<std::string>& compatibleMaterials,
                       std::string* error = nullptr);
    bool loadDirectory(const std::string& directory,
                       std::string* error = nullptr);
    bool exportDirectory(const std::string& directory,
                         std::string* error = nullptr) const;

    const GarmentCatalogueEntry* find(const std::string& id) const;
    std::vector<const GarmentCatalogueEntry*> entries() const;
    std::vector<const GarmentCatalogueEntry*> query(
        const GarmentCatalogueFilter& filter) const;
    std::vector<const GarmentCatalogueEntry*> bySubcategory(
        GarmentSubcategory subcategory) const;
    std::vector<const GarmentCatalogueEntry*> byCategory(
        GarmentCategory category) const;
    std::vector<std::string> ids() const;
    size_t size() const { return entries_.size(); }
    void clear() { entries_.clear(); }

private:
    std::map<std::string, GarmentCatalogueEntry> entries_;
};
