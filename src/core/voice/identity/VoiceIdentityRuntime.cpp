#include "src/core/voice/identity/VoiceIdentityRuntime.hpp"

#include <cmath>

#include "src/core/voice/identity/VoiceIdentityPresets.hpp"

VoiceIdentityRuntime::VoiceIdentityRuntime() {
    profile_ = VoiceIdentityPresets::midRange();
}

bool VoiceIdentityRuntime::setProfile(const VoiceIdentityProfile& profile,
                                      std::string* error) {
    if (!profile.valid()) {
        if (error) *error = "invalid voice identity profile";
        return false;
    }
    profile_ = profile;
    return true;
}

const VoiceIdentityProfile& VoiceIdentityRuntime::profile() const {
    return profile_;
}

FormantVoice VoiceIdentityRuntime::formantVoice() const {
    return profile_.toFormantVoice();
}

bool VoiceIdentityRuntime::switchTo(FormantSynthesizer& synth,
                                    const VoiceIdentityProfile& profile,
                                    float transitionSeconds,
                                    std::string* error) {
    if (!profile.valid()) {
        if (error) *error = "invalid voice identity profile";
        return false;
    }
    if (!std::isfinite(transitionSeconds) || transitionSeconds < 0.0f) {
        if (error) *error = "invalid voice transition time";
        return false;
    }
    profile_ = profile;
    synth.setVoiceTarget(profile_.toFormantVoice(), transitionSeconds);
    return true;
}

bool VoiceIdentityRuntime::applyToSynthesizer(
    FormantSynthesizer& synth, float transitionSeconds,
    std::string* error) const {
    if (!profile_.valid()) {
        if (error) *error = "invalid voice identity profile";
        return false;
    }
    if (!std::isfinite(transitionSeconds) || transitionSeconds < 0.0f) {
        if (error) *error = "invalid voice transition time";
        return false;
    }
    synth.setVoiceTarget(profile_.toFormantVoice(), transitionSeconds);
    return true;
}
