#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/world/botanical/BotanicalBranchHierarchy.hpp"
#include "src/world/botanical/BotanicalReproductiveProfile.hpp"
#include "src/world/botanical/BotanicalReproductiveStructure.hpp"
#include "src/world/trees/BotanicalFeature.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"

// Deterministic reproductive layer: generates persistent structure sites
// attached to branch hierarchy/foliage nodes (or crown fallback), updates
// their seasonal/developmental stage without regenerating identities, and
// converts visible structures into existing TreeGenerator BotanicalFeature
// proxy records for the SDF/impostor/export pipeline.
class BotanicalReproductiveSystem {
public:
    std::vector<BotanicalReproductiveStructure> structures;

    static BotanicalReproductiveSystem generate(
        const BotanicalReproductiveProfile& profile, std::uint64_t seed,
        tree::TreeAgeStage ageStage,
        const BotanicalBranchHierarchy* branches = nullptr,
        float densityScale = 1.0f);

    void updateSeason(const BotanicalReproductiveProfile& profile,
                      std::uint64_t seed, float yearProgress,
                      float plantMaturity01 = 1.0f);

    std::vector<tree::BotanicalFeature> toBotanicalFeatures(
        const BotanicalReproductiveProfile& profile,
        std::uint64_t seed) const;

    bool validate(std::string* error = nullptr) const;
};
