#pragma once

#include <set>
#include <string>

#include "src/core/clothing/GarmentCategory.hpp"
#include "src/core/clothing/GarmentFitProfile.hpp"
#include "src/core/clothing/GarmentSubcategory.hpp"

// Data-driven catalogue query/filter state shared by the UI and tests. Empty/
// disabled fields impose no constraint; results are always returned in stable
// ID-sorted order.
struct GarmentCatalogueFilter {
    std::string searchText;
    bool filterCategory = false;
    GarmentCategory category = GarmentCategory::UpperBody;
    bool filterSubcategory = false;
    GarmentSubcategory subcategory = GarmentSubcategory::TShirt;
    bool filterFit = false;
    GarmentFitProfile fitProfile = GarmentFitProfile::Regular;
    bool filterMaterial = false;
    std::string materialProfile;
    std::set<std::string> favoriteIds;
    bool favoritesOnly = false;
};
