#include "src/core/clothing/GarmentFabricPattern.hpp"

#include <cstring>

const char* garmentFabricPatternKey(GarmentFabricPattern pattern) {
    switch (pattern) {
        case GarmentFabricPattern::PlainWeave: return "plain_weave";
        case GarmentFabricPattern::TwillWeave: return "twill_weave";
        case GarmentFabricPattern::KnitStitch: return "knit_stitch";
        case GarmentFabricPattern::RibKnit: return "rib_knit";
        case GarmentFabricPattern::SyntheticWeave: return "synthetic_weave";
        case GarmentFabricPattern::LeatherGrain: return "leather_grain";
        case GarmentFabricPattern::FibreIrregularity: return "fibre_irregularity";
        case GarmentFabricPattern::Count: break;
    }
    return "unknown";
}

const char* garmentFabricPatternDisplayName(GarmentFabricPattern pattern) {
    switch (pattern) {
        case GarmentFabricPattern::PlainWeave: return "Plain Weave";
        case GarmentFabricPattern::TwillWeave: return "Twill Weave";
        case GarmentFabricPattern::KnitStitch: return "Knit Stitch";
        case GarmentFabricPattern::RibKnit: return "Ribbed Knit";
        case GarmentFabricPattern::SyntheticWeave: return "Synthetic Weave";
        case GarmentFabricPattern::LeatherGrain: return "Leather Grain";
        case GarmentFabricPattern::FibreIrregularity: return "Fibre Irregularity";
        case GarmentFabricPattern::Count: break;
    }
    return "Unknown";
}

bool garmentFabricPatternFromKey(const char* key, GarmentFabricPattern& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(GarmentFabricPattern::Count); ++i) {
        const auto pattern = static_cast<GarmentFabricPattern>(i);
        if (std::strcmp(garmentFabricPatternKey(pattern), key) == 0) {
            out = pattern;
            return true;
        }
    }
    return false;
}
