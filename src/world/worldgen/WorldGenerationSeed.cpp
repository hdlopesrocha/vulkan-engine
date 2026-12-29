#include "src/world/worldgen/WorldGenerationSeed.hpp"

#include <cstdint>

std::uint64_t worldGenerationSplitMix64(std::uint64_t value) {
    value += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = value;
    z = (z ^ (z >> 30u)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27u)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31u);
}

std::uint32_t worldGenerationStageSeed(std::uint32_t worldSeed,
                                       WorldGenerationStage stage,
                                       std::uint32_t baseSeed,
                                       std::uint32_t stream) {
    const std::uint64_t stageSalt =
        0x9E3779B97F4A7C15ULL *
        (static_cast<std::uint64_t>(stage) + 1u);
    std::uint64_t x =
        (static_cast<std::uint64_t>(worldSeed) << 32u) ^
        static_cast<std::uint64_t>(baseSeed) ^
        (static_cast<std::uint64_t>(stream) * 0xBF58476D1CE4E5B9ULL) ^
        stageSalt;
    const std::uint64_t a = worldGenerationSplitMix64(x);
    const std::uint64_t b =
        worldGenerationSplitMix64(x ^ 0x94D049BB133111EBULL);
    const std::uint32_t value =
        static_cast<std::uint32_t>(a ^ (a >> 32u) ^ b);
    // Preserve nonzero seeds for fields that reject/avoid degenerate zero
    // noise phases while keeping determinism.
    return value == 0u ? 0x9E3779B9u : value;
}
