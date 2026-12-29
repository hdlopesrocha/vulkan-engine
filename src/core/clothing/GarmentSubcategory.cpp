#include "src/core/clothing/GarmentSubcategory.hpp"

#include <cstring>

const char* garmentSubcategoryKey(GarmentSubcategory subcategory) {
    switch (subcategory) {
        case GarmentSubcategory::TShirt: return "tshirt";
        case GarmentSubcategory::Shirt: return "shirt";
        case GarmentSubcategory::Sweater: return "sweater";
        case GarmentSubcategory::Hoodie: return "hoodie";
        case GarmentSubcategory::Sweatshirt: return "sweatshirt";
        case GarmentSubcategory::Jacket: return "jacket";
        case GarmentSubcategory::Coat: return "coat";
        case GarmentSubcategory::Shorts: return "shorts";
        case GarmentSubcategory::Trousers: return "trousers";
        case GarmentSubcategory::Sneakers: return "sneakers";
        case GarmentSubcategory::CasualShoes: return "casual_shoes";
        case GarmentSubcategory::FormalShoes: return "formal_shoes";
        case GarmentSubcategory::Boots: return "boots";
        case GarmentSubcategory::Hat: return "hat";
        case GarmentSubcategory::Cap: return "cap";
        case GarmentSubcategory::Belt: return "belt";
        case GarmentSubcategory::Gloves: return "gloves";
        case GarmentSubcategory::Scarf: return "scarf";
        case GarmentSubcategory::Count: break;
    }
    return "unknown";
}

const char* garmentSubcategoryDisplayName(GarmentSubcategory subcategory) {
    switch (subcategory) {
        case GarmentSubcategory::TShirt: return "T-Shirts";
        case GarmentSubcategory::Shirt: return "Shirts";
        case GarmentSubcategory::Sweater: return "Sweaters";
        case GarmentSubcategory::Hoodie: return "Hoodies";
        case GarmentSubcategory::Sweatshirt: return "Sweatshirts";
        case GarmentSubcategory::Jacket: return "Jackets";
        case GarmentSubcategory::Coat: return "Coats";
        case GarmentSubcategory::Shorts: return "Shorts";
        case GarmentSubcategory::Trousers: return "Trousers";
        case GarmentSubcategory::Sneakers: return "Sneakers";
        case GarmentSubcategory::CasualShoes: return "Casual Shoes";
        case GarmentSubcategory::FormalShoes: return "Formal Shoes";
        case GarmentSubcategory::Boots: return "Boots";
        case GarmentSubcategory::Hat: return "Hats";
        case GarmentSubcategory::Cap: return "Caps";
        case GarmentSubcategory::Belt: return "Belts";
        case GarmentSubcategory::Gloves: return "Gloves";
        case GarmentSubcategory::Scarf: return "Scarves";
        case GarmentSubcategory::Count: break;
    }
    return "Unknown";
}

bool garmentSubcategoryFromKey(const char* key, GarmentSubcategory& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(GarmentSubcategory::Count); ++i) {
        const auto subcategory = static_cast<GarmentSubcategory>(i);
        if (std::strcmp(garmentSubcategoryKey(subcategory), key) == 0) {
            out = subcategory;
            return true;
        }
    }
    return false;
}

GarmentCategory garmentCategoryForSubcategory(GarmentSubcategory subcategory) {
    switch (subcategory) {
        case GarmentSubcategory::TShirt:
        case GarmentSubcategory::Shirt:
        case GarmentSubcategory::Sweater:
        case GarmentSubcategory::Hoodie:
        case GarmentSubcategory::Sweatshirt:
        case GarmentSubcategory::Jacket:
        case GarmentSubcategory::Coat:
            return GarmentCategory::UpperBody;
        case GarmentSubcategory::Shorts:
        case GarmentSubcategory::Trousers:
            return GarmentCategory::LowerBody;
        case GarmentSubcategory::Sneakers:
        case GarmentSubcategory::CasualShoes:
        case GarmentSubcategory::FormalShoes:
        case GarmentSubcategory::Boots:
            return GarmentCategory::Footwear;
        case GarmentSubcategory::Hat:
        case GarmentSubcategory::Cap:
        case GarmentSubcategory::Belt:
        case GarmentSubcategory::Gloves:
        case GarmentSubcategory::Scarf:
            return GarmentCategory::Accessories;
        case GarmentSubcategory::Count: break;
    }
    return GarmentCategory::UpperBody;
}
