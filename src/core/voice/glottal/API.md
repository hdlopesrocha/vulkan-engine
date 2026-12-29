# Glottal Source API

- `struct GlottalSourceParams { openQuotient=0.62 (0.35..0.85), closingPhaseRatio=0.45 (0.20..0.75), spectralTilt=0.50 (0..1), voicingStrength=1.0 (0..1), breathiness=0.10 (0..1), jitter=0.05 (0..1), roughness=0.05 (0..1); sanitize(); bool valid() const; static GlottalSourceParams neutral(); static GlottalSourceParams fromVoice(const FormantVoice&); }`
- `class GlottalSourceModel`
  - `GlottalSourceModel()`
  - `void reset(uint32_t seed = 1u)`, `void setSeed(uint32_t seed)`
  - `float next(double f0Hz, double sampleRate, const GlottalSourceParams&, float* aspirationOut = nullptr)`
  - `double phase() const`, `uint64_t cycleCount() const`, `uint32_t seed() const`

`spectralTilt` is 0 = bright (least high-frequency rolloff) to 1 = dark.
`closingPhaseRatio` is the closing share of the open phase (shorter = sharper
negative transition). `next()` is allocation-free/lock-free and preserves
phase/tilt/aspiration/noise state across arbitrary blocks. Aspiration noise is
band-shaped (≈300 Hz high-pass, ≈4.5 kHz low-pass) and conceptually separate
from the periodic voiced derivative; the renderer gates both with phoneme
voicing and voice/coarticulation smoothing. `GlottalSourceParams::fromVoice`
maps existing voice profile controls without adding duplicate identity fields:
`spectralBrightness` -> tilt/open/closing, `roughness` -> jitter/roughness,
`breathiness`, `voicingStrength` pass through.
