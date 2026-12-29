# Core Voice --- Prosody Engine

Rule-based real-time General American English prosody layer. Consumes the
English phoneme plan and voice range/rate controls, emits compact prosodic
instructions, and bridges them into `FormantSynthesisPlan` for the streaming
synthesizer. See [API.md](API.md) and
[docs/real_time_speech_engine_prosody.tex](../../../../docs/real_time_speech_engine_prosody.tex).

| File | Purpose |
|---|---|
| `ProsodyStyle.hpp/.cpp` | Delivery style enum (Neutral, Question, Emphatic, Calm, Excited) and key helpers. |
| `ProsodyContour.hpp/.cpp` | Intonational contour classes (Statement, YesNoQuestion, WhQuestion, Exclamation, Continuation). |
| `ProsodyConfig.hpp/.cpp` | Bounded utterance-level prosody controls (style, speakingRate, pitchRangeScale, intensityScale, pauseScale, emphasis, expressive config), sanitize/validate. |
| `ProsodyPhoneme.hpp` | Per-phoneme prosodic instruction (stress, prominence, duration/scale, pitch endpoints, amplitude, phrase/word/sentence flags, voiced gate). |
| `ProsodyPause.hpp` | Timed pause record tied to after-phoneme index and boundary kind. |
| `ProsodyPhrase.hpp` | Phrase span with contour, effective pitch range and declination. |
| `ProsodyPlan.hpp/.cpp` | Complete prosody plan validation and frame conversion. |
| `ProsodyEngine.hpp/.cpp` | Rule engine: prosody build (stress/prominence, durations, phrase grouping, pauses, smooth pitch contours, style + resolved expressive parameters), formant plan bridge (vocal tract, coarticulation, expressive plan modulation), plan description diagnostics. |
