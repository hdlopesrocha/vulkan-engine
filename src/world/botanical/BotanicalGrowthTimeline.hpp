#pragma once

#include <cstdint>

#include "src/world/botanical/BotanicalGrowthEnvironment.hpp"
#include "src/world/botanical/BotanicalGrowthProfile.hpp"
#include "src/world/botanical/BotanicalGrowthState.hpp"
#include "src/world/botanical/BotanicalInvalidation.hpp"
#include "src/world/botanical/BotanicalPlant.hpp"
#include "src/world/botanical/BotanicalSpeciesDefinition.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeSeason.hpp"

// Deterministic species growth timeline: arbitrary-time evaluation, layer
// invalidation classification, continuous TreeParameters generation keeping
// the same individual seed/identity, plus access to the shared per-layer
// structural generators with stable identities.
class BotanicalGrowthTimeline {
public:
    BotanicalGrowthTimeline() = default;
    BotanicalGrowthTimeline(const BotanicalGrowthProfile& profile,
                            std::uint64_t seed,
                            BotanicalGrowthEnvironment environment = {});

    void configure(const BotanicalGrowthProfile& profile, std::uint64_t seed,
                   BotanicalGrowthEnvironment environment = {});
    bool configured() const { return configured_; }
    const BotanicalGrowthProfile& profile() const { return profile_; }
    std::uint64_t seed() const { return seed_; }
    const BotanicalGrowthEnvironment& environment() const { return environment_; }
    void setEnvironment(const BotanicalGrowthEnvironment& environment) {
        environment_ = environment;
    }

    float normalizeTime(float previewSeconds) const;
    BotanicalGrowthState evaluateAtDevelopment(float development) const;
    BotanicalGrowthState evaluateAtTime(float previewSeconds) const;

    BotanicalInvalidation changesBetween(const BotanicalGrowthState& previous,
                                         const BotanicalGrowthState& next) const;

    tree::TreeParameters makeTreeParameters(
        const BotanicalGrowthState& state, const BotanicalPlant& plant,
        const BotanicalSpeciesDefinition& species,
        tree::TreeSeason season = tree::TreeSeason::Summer) const;

private:
    BotanicalGrowthProfile profile_;
    std::uint64_t seed_ = 1u;
    BotanicalGrowthEnvironment environment_;
    bool configured_ = false;
};
