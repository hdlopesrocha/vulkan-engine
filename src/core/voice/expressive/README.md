# Core Voice --- Expressive Delivery

Controllable, bounded expressive speech delivery for the original local
real-time formant pipeline. Emotional intention, physical/rhetorical delivery
style, stable voice identity and linguistic prosody are separate layers. See
[API.md](API.md) and
[docs/real_time_speech_expressive_delivery.tex](../../../../docs/real_time_speech_expressive_delivery.tex).

| File | Purpose |
|---|---|
| `ExpressiveEmotion.hpp/.cpp` | Emotional/communicative preset enum (Neutral, Happy, Sad, Angry, Curious, Surprised, Confident, Worried) + key/display helpers. |
| `DeliveryStyle.hpp/.cpp` | Delivery style enum (Conversational, Soft, WhisperLike, Narration, Shouting, RoboticFlat) + key/display helpers. Conversational is the neutral baseline. |
| `ExpressiveConfig.hpp/.cpp` | Utterance expressive controls: emotion/style enums, continuous strengths [0,1], optional punctuation cue inference, sanitize/valid/neutral/explicit checks. |
| `ExpressiveParams.hpp/.cpp` | 16 bounded multi-dimensional delivery targets (pitch baseline/range/dynamics, rate, stress duration/amplitude/pitch, amplitude, pauses, final lengthening/pitch, breathiness/roughness/brightness/voicing, articulation contrast) with sanitize/valid/neutral/interpolate. |
| `ExpressivePresets.hpp/.cpp` | Coordinated project-authored emotion and style parameter tables, continuous strength blending, and bounded emotion+style combination. |
| `ExpressiveCues.hpp`, `ExpressiveCueAnalyzer.hpp/.cpp` | Shallow punctuation cue scanner (question/exclamation/ellipsis) over English frontend tokens/boundaries; no semantic understanding. |
| `ExpressiveDiagnostics.hpp` | Resolution/plan diagnostics snapshot (resolved params, cue flags, modulated segment/vowel counts, expressive weight range, max formant shift, identity preservation). |
| `ExpressiveDeliveryModel.hpp/.cpp` | Resolves presets/strength/cues with explicit precedence, provides identity-preserving quality derivation, and applies plan-level expression metadata/time-varying articulation weights. |

`ProsodyEngine` resolves and applies expression controls inside the existing
plan pipeline; `FormantSynthesizer` renders the plan's `expression` on top of
the unmodified identity voice; `SpeechStreamingEngine::updateExpressive` queues
a thread-safe next-block runtime update for an active voice.
