# Core Voice --- Real-Time Formant Synthesizer

Original CPU-first streaming formant source-filter synthesizer consuming the
English phoneme frontend's pronunciation plan. Mono float32 48 kHz output;
no audio device code, pretrained models, external samples or third-party TTS.
See [API.md](API.md) and [docs/real_time_formant_synthesizer.tex](../../../../docs/real_time_formant_synthesizer.tex).

| File | Purpose |
|---|---|
| `FormantVoice.hpp/.cpp` | Compact voice control block (F0, pitch range/variation, formant scaling/bandwidth, gain, breathiness, brightness, roughness, voicing strength, rate) with sanitize/defaults. |
| `FormantSynthConfig.hpp/.cpp` | Sample rate, block frames, transition time constant, closure level, burst decay, output limit and validation. |
| `FormantPhonemeParams.hpp` | Editable per-phoneme acoustic target record (formants/diphthong endpoints, bandwidths, source/noise levels, noise band, closure/burst, nasal weight, duration hint). |
| `EnglishFormantTable.hpp/.cpp` | Project-authored initial acoustic table for all 39 GA phonemes + validation. |
| `FormantSegment.hpp`, `FormantSynthesisPlan.hpp/.cpp` | Scheduled language-neutral acoustic segments (frames, targets, pitch/amplitude contours, bounded expressive weight) plus plan-level resolved expressive params and validation. |
| `EnglishFormantPlanner.hpp/.cpp` | Bridges `EnglishPronunciationPlan` to `FormantSynthesisPlan` with deterministic initial duration/pitch/amplitude fallback prosody and pause insertion. |
| `FormantSynthesizer.hpp/.cpp` | Stateful streaming renderer: smooth glottal flow-derivative/LF-inspired source, noise source, four-resonator cascade, dual-resonator noise shaping (primary + higher-band resonator; stop aspiration/burst noise), approximate nasal pole branch, radiation approximation, identity voice + smooth expressive quality/pitch/amplitude modulation, radiation smoothing, fades, soft limiter, persistent state across blocks, atomic cancellation and allocation-free `renderBlock`. |
| `FormantBlockRing.hpp/.cpp` | Bounded SPSC block queue for producer/consumer streaming with generation metadata, wraparound, underrun-empty, discard-older-generation and acquire/release ordering. |
