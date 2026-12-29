#pragma once

#include <string>

#include "src/core/voice/expressive/ExpressiveConfig.hpp"
#include "src/core/voice/expressive/ExpressiveCues.hpp"
#include "src/core/voice/expressive/ExpressiveDiagnostics.hpp"
#include "src/core/voice/expressive/ExpressiveParams.hpp"
#include "src/core/voice/formant/FormantSynthesisPlan.hpp"
#include "src/core/voice/formant/FormantVoice.hpp"

// Expressive delivery resolution and plan modulation. Keeps emotion/style
// parameter targets separate from voice identity and linguistic prosody:
// resolve() combines bounded presets/strength and optional punctuation cues;
// applyToPlan() records the resolved expression on the synthesis plan and
// applies bounded time-varying articulation/expression weights without
// changing phoneme identity, source/timing landmarks, or the identity voice.
class ExpressiveDeliveryModel {
public:
    static ExpressiveParams resolve(const ExpressiveConfig& config,
                                    const ExpressiveCues* cues = nullptr,
                                    ExpressiveDiagnostics* diagnostics = nullptr);
    static FormantVoice voiceQuality(const FormantVoice& identityVoice,
                                    const ExpressiveParams& params);
    static void applyToPlan(FormantSynthesisPlan& plan,
                            const ExpressiveParams& params,
                            ExpressiveDiagnostics* diagnostics = nullptr);
    static std::string describe(const ExpressiveConfig& config);
};
