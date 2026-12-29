# Prosody Engine API

- `enum class ProsodyStyle : uint8_t { Neutral, Question, Emphatic, Calm, Excited, Count }`; `prosodyStyleKey`, `prosodyStyleFromKey`.
- `enum class ProsodyContour : uint8_t { None, Statement, YesNoQuestion, WhQuestion, Exclamation, Continuation, Count }`; `prosodyContourKey`.
- `struct ProsodyConfig { style, speakingRate, pitchRangeScale, intensityScale, pauseScale, emphasis, expressive (ExpressiveConfig); void sanitize(); bool valid(std::string* error=nullptr) const; }`.
- `struct ProsodyPhoneme { phonemeIndex, symbolId, stress, syllableIndex, wordIndex, phraseIndex, startSeconds, durationSeconds, durationScale, stressProminence, pitchStartSemitones, pitchEndSemitones, amplitude, voiced, wordStart, wordEnd, phraseEnd, sentenceEnd; }`.
- `struct ProsodyPause { afterPhonemeIndex, startSeconds, durationSeconds, kind, sentenceEnd; }`.
- `struct ProsodyPhrase { firstPhoneme, phonemeCount, sentenceIndex, startSeconds, durationSeconds, contour, pitchRangeSemitones, declinationSemitones, sentenceEnd; }`.
- `struct ProsodyPlan { sampleRate, totalFrames, totalDurationSeconds, config, expressive (resolved ExpressiveParams), cues (ExpressiveCues), cuesApplied, phonemes, pauses, phrases; bool valid() const; uint64_t framesAt(int sampleRate) const; }`.
- `class ProsodyEngine`
  - `static bool build(const EnglishPronunciationPlan&, const FormantVoice&, const ProsodyConfig&, ProsodyPlan&, std::string* error=nullptr)`
  - `static bool build(const EnglishPronunciationPlan&, const FormantVoice&, ProsodyPlan&, std::string* error=nullptr)`
  - `static bool applyToFormantPlan(const ProsodyPlan&, const EnglishPronunciationPlan&, const FormantVoice&, const FormantSynthConfig&, FormantSynthesisPlan&, std::string* error=nullptr)`
  - `static bool buildSynthesisPlan(const EnglishPronunciationPlan&, const FormantVoice&, const FormantSynthConfig&, const ProsodyConfig&, FormantSynthesisPlan&, std::string* error=nullptr)`
  - `static std::string describePlan(const ProsodyPlan&)`

`EnglishFormantPlanner::build` overloads delegate to `ProsodyEngine` (default
neutral config or explicit `ProsodyConfig`). Prosody build resolves expressive
parameters (presets/strength/optional cues), folds pitch/rate/duration/stress/
amplitude/pause/final controls into prosodic instructions, and the bridge
applies `ExpressiveDeliveryModel::applyToPlan` after vocal-tract and
coarticulation passes. `FormantSynthesisPlan` carries duration, pitch,
amplitude, expression metadata and segment expressive weights into
`FormantSynthesizer`.
