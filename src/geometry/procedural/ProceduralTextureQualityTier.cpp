#include "src/geometry/procedural/ProceduralTextureQualityTier.hpp"

const char* proceduralTextureQualityTierName(ProceduralTextureQualityTier tier) {
    switch (tier) {
        case ProceduralTextureQualityTier::Draft: return "Draft";
        case ProceduralTextureQualityTier::Standard: return "Standard";
        case ProceduralTextureQualityTier::High: return "High";
        default: return "Standard";
    }
}
