#pragma once

#include <string>

#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/identity/VoiceIdentityProfile.hpp"

// Per-character voice identity owner. Each instance has isolated state (no
// globals/shared mutable profile); profile changes apply to a synthesizer via
// atomic-free producer-thread setVoiceTarget smoothing, preserving phase and
// filter state. Pronunciation and prosody style are not altered.
class VoiceIdentityRuntime {
public:
    VoiceIdentityRuntime();

    bool setProfile(const VoiceIdentityProfile& profile,
                    std::string* error = nullptr);
    const VoiceIdentityProfile& profile() const;
    FormantVoice formantVoice() const;

    // Updates the selected profile and smoothly retargets the synthesizer. Must
    // be called on the producer/render thread between renderBlock calls (never
    // from the audio callback); invalid profiles leave state unchanged.
    bool switchTo(FormantSynthesizer& synth, const VoiceIdentityProfile& profile,
                  float transitionSeconds = 0.06f,
                  std::string* error = nullptr);
    bool applyToSynthesizer(FormantSynthesizer& synth,
                            float transitionSeconds = 0.06f,
                            std::string* error = nullptr) const;

private:
    VoiceIdentityProfile profile_;
};
