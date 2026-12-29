#pragma once

#include "src/core/voice/coarticulation/CoarticulationConfig.hpp"
#include "src/core/voice/coarticulation/CoarticulationDiagnostics.hpp"
#include "src/core/voice/formant/FormantSynthesisPlan.hpp"

// Language-independent context coarticulation pass over a scheduled acoustic
// plan. Uses the shared EnglishPhonemeTraits features and per-phoneme targets
// to blend vowel/consonant targets with bounded anticipatory/carryover
// influence, assign manner/duration-based transition time scales, preserve
// stop closure/burst and fricative noise levels, and skip transitions across
// silence. Apply once per plan before synthesis.
class CoarticulationModel {
public:
    static void apply(FormantSynthesisPlan& plan,
                      const CoarticulationConfig& config = CoarticulationConfig{},
                      CoarticulationDiagnostics* diagnostics = nullptr);
};
