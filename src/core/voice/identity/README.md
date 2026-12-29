# Core Voice --- Voice Identity Engine

Versioned, language-independent voice identity profiles mapped to actual
formant/prosody/synthesizer controls, neutral starting presets and per-character
runtime switching with smooth parameter transitions. See [API.md](API.md) and
[docs/real_time_speech_voice_identity.tex](../../../../docs/real_time_speech_voice_identity.tex).

| File | Purpose |
|---|---|
| `VoiceIdentityProfile.hpp/.cpp` | Versioned profile data (11 acoustic controls), clamp/sanitize/validate, JSON/file save-load, hash, lossless mapping to/from `FormantVoice`. |
| `VoiceIdentityPresets.hpp/.cpp` | Neutral lower-pitched / mid-range / higher-pitched starting presets differentiated across F0, range, formant scale/bandwidth, breathiness, brightness, roughness and rate (not gender labels). |
| `VoiceIdentityRuntime.hpp/.cpp` | Per-character isolated profile owner; validate/select profile, map to `FormantVoice`, smoothly retarget a `FormantSynthesizer` via `setVoiceTarget` (producer-thread, allocation-free) without altering utterance plan. |
