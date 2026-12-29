# Voice Identity Engine API

- `struct VoiceIdentityProfile`
  - `static constexpr uint32_t kCurrentVersion = 1`
  - fields: `version`, `id`, `name`, `baseF0Hz [70,320]`, `pitchRangeSemitones [0,24]`, `pitchVariation [0,1]`, `formantScale [0.75,1.35]`, `formantBandwidthScale [0.5,2.0]`, `overallGain [0,1.5]`, `breathiness [0,1]`, `spectralBrightness [0,1]`, `roughness [0,1]`, `voicingStrength [0,1]`, `speakingRate [0.5,2.0]`
  - `void sanitize()`, `bool valid() const`
  - `geojson::Value toJson() const`, `bool fromJson(const geojson::Value&, std::string* error = nullptr)` (strict: requires version 1, id/name and all numeric fields; rejects invalid ranges/types without mutation)
  - `uint64_t contentHash() const`, `bool saveToFile(...)`, `bool loadFromFile(...)`
  - `FormantVoice toFormantVoice() const` (allocation-free clamp+map)
  - `static VoiceIdentityProfile fromFormantVoice(const FormantVoice&, id, name)`
- `class VoiceIdentityPresets`: `static VoiceIdentityProfile lowerPitched()`, `midRange()`, `higherPitched()`
- `class VoiceIdentityRuntime`
  - `VoiceIdentityRuntime()` (defaults to mid-range preset)
  - `bool setProfile(const VoiceIdentityProfile&, std::string* error = nullptr)`
  - `const VoiceIdentityProfile& profile() const`
  - `FormantVoice formantVoice() const`
  - `bool switchTo(FormantSynthesizer&, const VoiceIdentityProfile&, float transitionSeconds = 0.06f, std::string* error = nullptr)`
  - `bool applyToSynthesizer(FormantSynthesizer&, float transitionSeconds = 0.06f, std::string* error = nullptr) const`
- Related synthesizer extension: `FormantSynthesizer::setVoiceTarget(const FormantVoice&, float transitionSeconds = 0.06f)` and `targetVoice() const`; `setVoiceTarget` is producer/render-thread only, allocation-free, and smooths voice parameters per sample while preserving phase/filter state and the current plan.
