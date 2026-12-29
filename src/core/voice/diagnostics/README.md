# Core Voice --- Objective Speech Diagnostics

Offline deterministic analysis helpers for synthesized PCM and scheduled
plans; not used in the real-time audio callback. See [API.md](API.md).

| File | Purpose |
|---|---|
| `SpeechAnalysis.hpp` | Objective snapshot: RMS/peak/DC/clipping/non-finite/max steps/block-boundary step, spectral centroid and low/mid/high bands, F0 median/min/max/range, voiced fraction, estimated HNR, and plan timing/class summaries. |
| `SpeechAnalyzer.hpp/.cpp` | `analyzePcm(pcm, sr, blockFrames)`, `analyzePlan(plan)`, and compact text `describe(analysis)`. |
