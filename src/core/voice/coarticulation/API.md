# Coarticulation API

- `struct CoarticulationConfig { enabled=true, lookaheadPhonemes=1 (1..3), anticipatoryStrength=0.24 (0..0.6), carryoverStrength=0.16 (0..0.6), vowelToVowelStrength=0.10 (0..0.4), consonantAdjustStrength=0.16 (0..0.4), wordBoundaryScale=0.72 (0.2..1), nasalSpreadStrength=0.35 (0..0.8), vowelTransitionScale=1.12 (0.4..2), obstruentFormantScale=0.68 (0.3..1.5), obstruentNoiseScale=0.52 (0.25..1.2); sanitize(); valid(error); }`
- `struct CoarticulationDiagnostics { segmentsVisited, transitionsApplied, vowelTransitions, consonantTransitions, boundariesSkipped, diphthongTransitions, nasalTransitions, maxFormantShiftHz, meanAbsFormantShiftHz; }`
- `class CoarticulationModel { static void apply(FormantSynthesisPlan&, const CoarticulationConfig& = {}, CoarticulationDiagnostics* = nullptr); }`

`FormantSegment` gained `formantTransitionScale` and `noiseTransitionScale`
(default 1.0); `FormantSynthesizer` computes per-segment smoothing coefficients
from these (vowel formants slower, obstruent formants/noise faster, scaled by
duration and stress). `EnglishPhonemeFeatures` gained `glottal` (HH) and Y
dorsal place.
