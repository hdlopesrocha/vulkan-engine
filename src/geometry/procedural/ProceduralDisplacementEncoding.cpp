#include "src/geometry/procedural/ProceduralDisplacementEncoding.hpp"

#include <algorithm>
#include <cmath>

namespace {

uint32_t encodeGain(float v) {
    v = std::clamp(v, 0.0f, 2.0f);
    return static_cast<uint32_t>(std::lround(v * 7.5f)) & 0xfu;
}

float decodeGain(uint32_t n) {
    return static_cast<float>(n & 0xfu) / 7.5f;
}

uint32_t encodeStrength(float v) {
    v = std::clamp(v, 0.0f, 1.5f);
    return static_cast<uint32_t>(std::lround(v * 10.0f)) & 0xfu;
}

float decodeStrength(uint32_t n) {
    return static_cast<float>(n & 0xfu) / 10.0f;
}

uint32_t encodeDetailScale(float v) {
    v = std::clamp(v, 0.25f, 3.36f);
    const float exponent = std::clamp(std::log2(v), -2.0f, 1.75f);
    return static_cast<uint32_t>(
               std::lround(exponent * 4.0f + 8.0f)) & 0xfu;
}

float decodeDetailScale(uint32_t n) {
    const float exponent = (static_cast<float>(n & 0xfu) - 8.0f) * 0.25f;
    return std::exp2(exponent);
}

uint32_t encodeNoise(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    return static_cast<uint32_t>(std::lround(v * 15.0f)) & 0xfu;
}

float decodeNoise(uint32_t n) {
    return static_cast<float>(n & 0xfu) / 15.0f;
}

uint32_t encodeScaleInfluence(uint32_t scales, float influence) {
    const uint32_t count = std::clamp(scales, 1u, 4u) - 1u;
    const uint32_t infl = static_cast<uint32_t>(
        std::lround(std::clamp(influence, 0.0f, 1.0f) * 3.0f)) & 0x3u;
    return (count & 0x3u) | (infl << 2);
}

}  // namespace

uint32_t packProceduralDisplacementWord(
    const ProceduralDisplacementControls& c) {
    ProceduralDisplacementControls clean = c;
    clean.positiveGain = std::clamp(clean.positiveGain, 0.0f, 2.0f);
    clean.negativeGain = std::clamp(clean.negativeGain, 0.0f, 2.0f);
    clean.strength = std::clamp(clean.strength, 0.0f, 1.5f);
    clean.detailScale = std::clamp(clean.detailScale, 0.25f, 3.36f);
    clean.noiseIntensity = std::clamp(clean.noiseIntensity, 0.0f, 1.0f);
    clean.scales = std::clamp(clean.scales, 1u, 4u);
    clean.influence = std::clamp(clean.influence, 0.0f, 1.0f);
    const uint32_t word =
        encodeGain(clean.positiveGain) |
        (encodeGain(clean.negativeGain) << 4) |
        (encodeStrength(clean.strength) << 8) |
        (encodeDetailScale(clean.detailScale) << 12) |
        (encodeNoise(clean.noiseIntensity) << 16) |
        (encodeScaleInfluence(clean.scales, clean.influence) << 20);
    return word & 0x00ffffffu;
}

ProceduralDisplacementControls unpackProceduralDisplacementWord(uint32_t word) {
    if (word == kProceduralDisplacementWordLegacy) {
        return ProceduralDisplacementControls{};
    }
    ProceduralDisplacementControls c;
    c.positiveGain = decodeGain(word & 0xfu);
    c.negativeGain = decodeGain((word >> 4) & 0xfu);
    c.strength = decodeStrength((word >> 8) & 0xfu);
    c.detailScale = decodeDetailScale((word >> 12) & 0xfu);
    c.noiseIntensity = decodeNoise((word >> 16) & 0xfu);
    const uint32_t si = (word >> 20) & 0xfu;
    c.scales = (si & 0x3u) + 1u;
    c.influence = static_cast<float>((si >> 2) & 0x3u) / 3.0f;
    return c;
}
