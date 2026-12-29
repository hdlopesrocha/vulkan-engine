#pragma once

#include <cstdint>
#include <string>

// Bounded controls for context-dependent coarticulation and transition
// timing. Language-agnostic: English phoneme facts come from the shared
// feature/table layer, not from this config.
struct CoarticulationConfig {
    bool enabled = true;
    uint32_t lookaheadPhonemes = 1u;     // [1, 3] bounded anticipatory lookahead
    float anticipatoryStrength = 0.24f;  // [0, 0.6]
    float carryoverStrength = 0.16f;     // [0, 0.6]
    float vowelToVowelStrength = 0.10f;  // [0, 0.4]
    float consonantAdjustStrength = 0.16f; // [0, 0.4]
    float wordBoundaryScale = 0.72f;     // [0.2, 1.0]
    float nasalSpreadStrength = 0.35f;   // [0, 0.8]
    float vowelTransitionScale = 1.12f;  // [0.4, 2.0]
    float obstruentFormantScale = 0.68f; // [0.3, 1.5]
    float obstruentNoiseScale = 0.52f;   // [0.25, 1.2]

    void sanitize();
    bool valid(std::string* error = nullptr) const;
};
