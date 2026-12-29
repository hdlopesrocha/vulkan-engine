#pragma once

#include <cstdint>

// Deterministic SplitMix64 streams for architectural variation. Named streams
// can be derived from one seed so layout/material/detail choices do not
// perturb each other.
class ArchitecturalVariation {
public:
    explicit ArchitecturalVariation(uint64_t seed = 0, uint64_t stream = 0);
    uint64_t nextU64();
    float unit(); // [0,1)
    float range(float lo, float hi);
    int rangeInt(int lo, int hiInclusive);
    bool chance(float probability);
    uint64_t seed() const { return state_; }
    static uint64_t mix(uint64_t a, uint64_t b);
private:
    uint64_t state_ = 0;
};
