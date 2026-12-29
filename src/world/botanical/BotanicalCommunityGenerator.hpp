#pragma once

#include <array>
#include <cstdint>

#include "src/world/botanical/BotanicalBiome.hpp"
#include "src/world/botanical/BotanicalCommunitySample.hpp"
#include "src/world/botanical/BotanicalHabitatSample.hpp"
#include "src/world/botanical/BotanicalSuccessionState.hpp"

// Deterministic procedural ecology: continuous biome classification, species
// suitability/community composition with competition/facilitation, simplified
// succession and disturbance/recovery. The model is bounded and pure; it does
// not simulate per-plant physiology or replace existing ecosystem fields.
class BotanicalCommunityGenerator {
public:
    static std::array<float, kBotanicalBiomeCount> biomeWeights(
        const BotanicalHabitatSample& habitat);
    static BotanicalBiome dominantBiome(const BotanicalHabitatSample& habitat);
    static BotanicalSuccessionState evaluateSuccession(
        const BotanicalHabitatSample& habitat, float yearsSinceDisturbance,
        const BotanicalSuccessionState* previous = nullptr);
    static BotanicalSuccessionState applyDisturbance(
        BotanicalSuccessionState state, const BotanicalHabitatSample& habitat,
        BotanicalDisturbanceType disturbance, float severity);
    static BotanicalCommunitySample sampleCommunity(
        const BotanicalHabitatSample& habitat,
        const BotanicalSuccessionState& succession, float worldX = 0.0f,
        float worldZ = 0.0f, std::uint64_t seed = 1u);
    static void updateSuccession(BotanicalSuccessionState& state,
                                 const BotanicalHabitatSample& habitat,
                                 float yearsDelta);
};
