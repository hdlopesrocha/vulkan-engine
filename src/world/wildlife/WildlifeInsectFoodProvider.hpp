#pragma once

#include <string>

// Read/consume interface implemented by the Phase 16 insect/soil ecosystem and
// consumed by WildlifeWorld for explicit food-web resource transfer. The
// provider removes bounded actual insect/soil-organism biomass and returns the
// amount consumed; null preserves legacy wildlife behaviour.
class WildlifeInsectFoodProvider {
public:
    virtual ~WildlifeInsectFoodProvider() = default;
    virtual float availableInsectBiomassKg(
        float x, float z, const std::string& wildlifeSpeciesId) const = 0;
    virtual float consumeInsectBiomassKg(
        float x, float z, const std::string& wildlifeSpeciesId,
        float demandKg) = 0;
};
