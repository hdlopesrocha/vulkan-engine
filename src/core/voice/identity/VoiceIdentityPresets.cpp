#include "src/core/voice/identity/VoiceIdentityPresets.hpp"

VoiceIdentityProfile VoiceIdentityPresets::lowerPitched() {
    VoiceIdentityProfile p;
    p.id = "voice.identity.lower";
    p.name = "Lower-pitched neutral";
    p.baseF0Hz = 92.0f;
    p.pitchRangeSemitones = 7.0f;
    p.pitchVariation = 0.35f;
    p.formantScale = 0.94f;
    p.formantBandwidthScale = 1.10f;
    p.overallGain = 0.90f;
    p.breathiness = 0.08f;
    p.spectralBrightness = 0.42f;
    p.roughness = 0.08f;
    p.voicingStrength = 1.0f;
    p.speakingRate = 0.98f;
    p.sanitize();
    return p;
}

VoiceIdentityProfile VoiceIdentityPresets::midRange() {
    VoiceIdentityProfile p;
    p.sanitize();
    return p;
}

VoiceIdentityProfile VoiceIdentityPresets::higherPitched() {
    VoiceIdentityProfile p;
    p.id = "voice.identity.higher";
    p.name = "Higher-pitched neutral";
    p.baseF0Hz = 184.0f;
    p.pitchRangeSemitones = 9.0f;
    p.pitchVariation = 0.55f;
    p.formantScale = 1.12f;
    p.formantBandwidthScale = 0.90f;
    p.overallGain = 0.85f;
    p.breathiness = 0.14f;
    p.spectralBrightness = 0.58f;
    p.roughness = 0.04f;
    p.voicingStrength = 1.0f;
    p.speakingRate = 1.03f;
    p.sanitize();
    return p;
}
