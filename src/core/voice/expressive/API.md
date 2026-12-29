# Expressive Delivery API

- `enum class ExpressiveEmotion : uint8_t { Neutral, Happy, Sad, Angry, Curious, Surprised, Confident, Worried, Count }`; `expressiveEmotionKey`, `expressiveEmotionDisplayName`, `expressiveEmotionFromKey`.
- `enum class DeliveryStyle : uint8_t { Conversational, Soft, WhisperLike, Narration, Shouting, RoboticFlat, Count }`; `deliveryStyleKey`, `deliveryStyleDisplayName`, `deliveryStyleFromKey`.
- `struct ExpressiveConfig { emotion=Neutral, style=Conversational, emotionStrength=1.0f [0,1], styleStrength=1.0f [0,1], inferFromPunctuation=false; void sanitize(); bool valid(std::string* error=nullptr) const; bool isNeutral() const; bool hasExplicitSelection() const; }`.
- `struct ExpressiveParams { pitchBaselineSemitones [-3,3], pitchRangeScale [0.35,1.8], pitchDynamicsScale [0.25,1.6], rateScale [0.6,1.6], stressDurationScale [0.7,1.4], stressAmplitudeScale [0.7,1.4], stressPitchScale [0.6,1.5], amplitudeScale [0.5,1.5], pauseScale [0.5,1.8], finalLengtheningScale [0.6,1.5], finalPitchScale [0.4,1.8], breathinessAdd [-0.15,0.55], roughnessAdd [-0.10,0.30], brightnessAdd [-0.30,0.30], voicingScale [0.05,1.2], articulationScale [0.80,1.25]; void sanitize(); bool valid(std::string* error=nullptr) const; bool isNeutral() const; static ExpressiveParams neutral(); static ExpressiveParams interpolate(a,b,t); }`.
- `class ExpressivePresets { static ExpressiveParams emotion(ExpressiveEmotion); static ExpressiveParams delivery(DeliveryStyle); static ExpressiveParams blendToNeutral(params, strength); static ExpressiveParams combine(a,b); }`
- `struct ExpressiveCues { question, exclamation, ellipsis, questionCount, exclamationCount, ellipsisCount; }`
- `class ExpressiveCueAnalyzer { static ExpressiveCues analyze(const EnglishPronunciationPlan&); }`
- `struct ExpressiveDiagnostics { resolved, cues, explicitSelection, cuesApplied, segmentsVisited, segmentsModulated, vowelsModulated, articulationAdjustedSegments, minExpressiveWeight, maxExpressiveWeight, maxFormantShiftHz, maxPitchOffsetSemitones, identityParametersUnchanged; }`
- `class ExpressiveDeliveryModel`
  - `static ExpressiveParams resolve(const ExpressiveConfig&, const ExpressiveCues* cues=nullptr, ExpressiveDiagnostics* diagnostics=nullptr)`
  - `static FormantVoice voiceQuality(const FormantVoice& identityVoice, const ExpressiveParams&)`
  - `static void applyToPlan(FormantSynthesisPlan&, const ExpressiveParams&, ExpressiveDiagnostics* diagnostics=nullptr)`
  - `static std::string describe(const ExpressiveConfig&)`

Preset resolution multiplies/blends emotion and style targets, clamps all
fields, and applies punctuation cues only when `inferFromPunctuation` is true:
questions add a weak Curious blend only when no explicit emotion/style is
selected, exclamation adds a bounded emphasis boost only when no explicit
selection is present, and ellipsis marks pause scaling (handled by
`ProsodyEngine`). Explicit non-default emotion/style always wins.
