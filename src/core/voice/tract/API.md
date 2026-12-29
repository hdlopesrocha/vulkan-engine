# Vocal-Tract / Articulatory API

- `struct ArticulatoryTarget { tongueHeight, tongueBackness, tongueTip, tongueBlade, lipRounding, lipProtrusion, jawOpen, velum, constrictionLocation, constrictionDegree, sibilance, lateral, rhotic; sanitize(); bool valid() const; static ArticulatoryTarget interpolate(a,b,t); float distanceTo(other) const; }`
  - All fields normalized `[0,1]`; location convention: 0 glottal, .25 velar, .45 postalveolar/palatal, .60 alveolar, .75 dental, .88 labiodental, 1.0 bilabial. Degree 0 open .. 1 closure.
- `class ArticulatoryTable`: `static ArticulatoryTarget target(EnglishPhoneme)`, `diphthongEnd(EnglishPhoneme)`, `isDiphthong(EnglishPhoneme)`, `validate()`.
- `struct VocalTractConfig { enabled=true, tongueCoupling=1, lipRoundingCoupling=1, nasalCoupling=1, noiseCenterCoupling=1, bandwidthCoupling=1 (each 0..1.5); sanitize(); valid(error); }`
- `struct VocalTractDiagnostics { segmentsVisited, vowelSegments, consonantSegments, diphthongs, nasalSegments, noiseShapedSegments, maxFormantShiftHz, meanAbsFormantShiftHz, maxNoiseCenterShiftHz; }`
- `class VocalTractModel`
  - `static FormantPhonemeParams acousticParamsFor(const ArticulatoryTarget&, const FormantPhonemeParams& baseline, const VocalTractConfig& = {}, const ArticulatoryTarget* diphthongEnd = nullptr)`
  - `static void apply(FormantSynthesisPlan&, const VocalTractConfig& = {}, VocalTractDiagnostics* = nullptr)`

`VocalTractModel::apply` runs in `ProsodyEngine::applyToFormantPlan` before
`CoarticulationModel::apply`. `FormantSynthesizer` implements the nasal pole
branch (≈260 Hz resonator driven by source plus upper-tract attenuation when
`target.nasal > 0`). All formants/bandwidths/noise parameters stay
finite/monotonic and source/timing fields (`closure`, `burst`, `voiced`,
`noise`, `amplitude`, `durationSeconds`) are preserved.
