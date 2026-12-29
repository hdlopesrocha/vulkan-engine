#pragma once

#include "src/core/voice/identity/VoiceIdentityProfile.hpp"

// Neutral descriptive starting presets, differentiated across multiple
// acoustic traits (not pitch alone and not gender labels). Editable/versioned
// profiles can be derived from or replaced by these.
class VoiceIdentityPresets {
public:
    static VoiceIdentityProfile lowerPitched();
    static VoiceIdentityProfile midRange();
    static VoiceIdentityProfile higherPitched();
};
