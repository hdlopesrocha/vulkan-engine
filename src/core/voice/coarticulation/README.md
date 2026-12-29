# Core Voice --- Coarticulation and Phonetic Transitions

Language-independent context pass over a scheduled `FormantSynthesisPlan`.
Uses `EnglishPhonemeTraits` features and per-phoneme table targets to blend
anticipatory/carryover vowel/consonant targets, assign manner/duration/stress
transition-time scales, preserve stop closure/burst and fricative noise
definitions, spread nasalization, reset across silence and attenuate across
word boundaries. Applied by `ProsodyEngine::applyToFormantPlan` before the
streaming renderer. See [API.md](API.md) and
[docs/real_time_speech_coarticulation.tex](../../../../docs/real_time_speech_coarticulation.tex).

| File | Purpose |
|---|---|
| `CoarticulationConfig.hpp/.cpp` | Bounded strengths/lookahead/transition scales with sanitize/validate. |
| `CoarticulationDiagnostics.hpp` | Optional counters/max/mean formant shift summaries. |
| `CoarticulationModel.hpp/.cpp` | Context evaluation with bounded feature-driven vowel/consonant target blending, diphthong endpoint transitions, nasal spread, word/silence handling, transition scale assignment and hard preservation of closure/burst/voice/noise levels. |
