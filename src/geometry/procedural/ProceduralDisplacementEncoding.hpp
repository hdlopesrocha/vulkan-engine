#pragma once

#include <cstdint>

// Bit-packed displacement controls stored in the reserved lipParams.w float
// of the fixed 288-byte ProceduralTextureParamsGpu record. The word is a
// 24-bit unsigned integer represented exactly in float32 (< 2^24):
//   bits  0.. 3  positive displacement gain  (n/7.5 -> 0..2)
//   bits  4.. 7  negative displacement gain  (n/7.5 -> 0..2)
//   bits  8..11  overall strength            (n/10  -> 0..1.5)
//   bits 12..15  detail-scale multiplier      (2^((n-8)*0.25) -> 0.25..~3.36)
//   bits 16..19  noise/detail intensity      (n/15  -> 0..1)
//   bits 20..21  number of scales - 1        (0..3 -> 1..4)
//   bits 22..23  material-mix influence      (n/3   -> 0..1)
// A zero word is the legacy default (gains 1, strength 1, detail 1, noise 0,
// one scale, influence 0); new packing always writes the explicit controls.
inline constexpr uint32_t kProceduralDisplacementWordLegacy = 0u;

struct ProceduralDisplacementControls {
    float positiveGain = 1.0f;
    float negativeGain = 1.0f;
    float strength = 1.0f;
    float detailScale = 1.0f;
    float noiseIntensity = 0.0f;
    uint32_t scales = 1u;
    float influence = 0.0f;
};

uint32_t packProceduralDisplacementWord(
    const ProceduralDisplacementControls& controls);
ProceduralDisplacementControls unpackProceduralDisplacementWord(uint32_t word);
