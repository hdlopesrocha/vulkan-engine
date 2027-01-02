#pragma once

#include <cstdint>

// Request-owned deterministic PRNG: SplitMix64 seeding of xoshiro256**.
// No global state, no std::random_device, no time/frame input. Uniform doubles
// use the top 53 bits of a 64-bit output shifted into (0,1) by half an ULP,
// avoiding both 0 and 1. Algorithm/version is documented and pinned by tests.
class DeterministicPrng {
public:
    static constexpr uint32_t kAlgorithmVersion = 1u;
    static constexpr const char* kAlgorithmName =
        "splitmix64-seeded-xoshiro256starstar";

    explicit DeterministicPrng(uint64_t seed);

    uint64_t nextUInt64();
    // Deterministic uniform double in (0,1).
    double nextUniform();

    // Deterministic seed mixing for request/attempt substreams.
    static uint64_t mixSeed(uint64_t base, uint64_t salt);

private:
    uint64_t state_[4] = {0, 0, 0, 0};
};
