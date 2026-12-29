# Real-Time Formant Synthesizer API

- `struct FormantVoice { baseF0Hz, pitchRangeSemitones, pitchVariation, formantScale, formantBandwidthScale, overallGain, breathiness, spectralBrightness, roughness, voicingStrength, speakingRate; void sanitize(); static FormantVoice neutral(); }`
- `struct FormantSynthConfig { sampleRate=48000, blockFrames=480, transitionSeconds=0.022, stopClosureLevel=0.06, burstDecaySeconds=0.010, outputLimit=0.95; void sanitize(); bool valid(std::string* error=nullptr) const; }`
- `struct FormantPhonemeParams { f1..f4, f1End..f3End, bw1..bw4, voiced, noise, noiseCenter, noiseBandwidth, amplitude, closure, burst, nasal, durationSeconds; }`
- `class EnglishFormantTable { static const FormantPhonemeParams& params(EnglishPhoneme); static bool validate(std::string* error=nullptr); }`
- `struct FormantSegment { symbolId, startFrame, frameCount, target, pitchStartSemitones, pitchEndSemitones, amplitude, isSilence, wordStart, sentenceEnd, stress; }`
- `struct FormantSynthesisPlan { sampleRate, seed, totalFrames, segments; bool valid() const; double durationSeconds() const; }`
- `class EnglishFormantPlanner { static bool build(const EnglishPronunciationPlan&, const FormantVoice&, const FormantSynthConfig&, FormantSynthesisPlan&, std::string* error=nullptr); static uint32_t seedForText(const std::string&); }`
- `class FormantSynthesizer`
  - `bool prepare(plan, voice, config, std::string* error=nullptr)` (allocates only here)
  - `void reset()`, `void cancel()`, `bool cancelled() const`, `bool isFinished() const`, `bool prepared() const`
  - `std::size_t renderBlock(float* out, std::size_t frames)` (no allocation/locks/logging; zero-fills at EOS/cancel; returns frames rendered)
  - `plan()`, `voice()`, `config()`, `renderedFrames()`, `totalFrames()`, `plannedSegments()`, `lastBlockFramesRendered()`
- `class FormantBlockRing`
  - `bool configure(uint32_t blockFrames, uint32_t blockCount, std::string* error=nullptr)`
  - `bool configured() const`, `blockFrames()`, `blockCount()`, `reset()`, `availableBlocks()`, `freeBlocks()`
  - `bool tryPush(const float* samples, uint32_t frames, uint64_t generation, bool eos)`
  - `bool tryPop(float* out, uint32_t capacity, uint32_t& outFrames, uint64_t& outGeneration, bool& outEos)`
  - `uint32_t discardOlderGenerations(uint64_t activeGeneration)`
