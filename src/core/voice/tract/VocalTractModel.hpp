#pragma once

#include "src/core/voice/formant/FormantPhonemeParams.hpp"
#include "src/core/voice/formant/FormantSynthesisPlan.hpp"
#include "src/core/voice/tract/ArticulatoryTarget.hpp"
#include "src/core/voice/tract/VocalTractConfig.hpp"
#include "src/core/voice/tract/VocalTractDiagnostics.hpp"

// Practical vocal-tract/articulatory acoustic model. Maps normalized
// articulatory targets (tongue/lips/jaw/velum/constriction) to the formant,
// bandwidth, nasal-coupling and noise-shaping parameters consumed by the
// formant synthesizer, preserving source/timing fields from the acoustic
// baseline. Also projects scheduled segments onto their articulatory targets.
class VocalTractModel {
public:
    // Maps one articulatory target (and optional diphthong end target) onto an
    // acoustic baseline, returning bounded formant/bandwidth/nasal/noise
    // parameters. Source/timing fields (closure, burst, voiced, noise,
    // amplitude, duration) are preserved from the baseline.
    static FormantPhonemeParams acousticParamsFor(
        const ArticulatoryTarget& target,
        const FormantPhonemeParams& baseline,
        const VocalTractConfig& config = VocalTractConfig{},
        const ArticulatoryTarget* diphthongEnd = nullptr);

    // Applies articulatory target mapping to every non-silence segment in the
    // plan (once, before coarticulation target blending).
    static void apply(FormantSynthesisPlan& plan,
                      const VocalTractConfig& config = VocalTractConfig{},
                      VocalTractDiagnostics* diagnostics = nullptr);
};
