#include "src/core/animation/MatrixSphereRain.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/math/MatrixGlyphs.hpp"
#include "src/core/math/MatrixSphereMath.hpp"

namespace {

constexpr float kTwoPi = 6.28318530717958647692f;

float hash01(uint32_t x) {
    return static_cast<float>(MatrixGlyphs::hashU32(x) & 0x00ffffffu) /
           static_cast<float>(0x01000000u);
}

float smoothstep01(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0) / std::max(edge1 - edge0, 1.0e-6f),
                               0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

uint32_t mixIndex(uint32_t seed, uint32_t index, uint32_t salt) {
    return MatrixGlyphs::hashU32(seed ^ (index * 0x9e3779b9u) ^
                                 (salt * 0x85ebca6bu));
}

}  // namespace

void MatrixSphereRain::reconfigure(const MatrixSphereSettings& input) {
    MatrixSphereSettings settings = input;
    settings.clamp();

    streams_.clear();
    charsPerStream_ = static_cast<uint32_t>(settings.rainCharsPerStream);
    const int requested = static_cast<int>(std::lround(
        static_cast<float>(settings.rainStreamCount) * settings.rainDensity));
    const uint32_t count = static_cast<uint32_t>(
        std::clamp(requested, 1, 512));
    streams_.reserve(512);

    const float radius = settings.sphereRadius;
    const float maxXZ = radius * 0.94f;
    const float glyphSize = settings.rainGlyphSize;
    const float chars = static_cast<float>(charsPerStream_);
    const uint32_t seed = settings.rainSeed;

    for (uint32_t i = 0; i < count; ++i) {
        const float uRadius = hash01(mixIndex(seed, i, 1u));
        const float uAngle = hash01(mixIndex(seed, i, 2u));
        // 0 (centre-heavy) .. 0.5 (uniform disk) .. 1 (rim/depth-heavy).
        const float exponent = 0.50f + (0.50f - settings.rainDepthDistribution) * 0.8f;
        const float rFraction = std::pow(std::clamp(uRadius, 1.0e-6f, 1.0f),
                                        std::max(exponent, 0.05f));
        const float theta = uAngle * kTwoPi;
        const float x = std::cos(theta) * rFraction * maxXZ;
        const float z = std::sin(theta) * rFraction * maxXZ;

        const float uSpeed = hash01(mixIndex(seed, i, 3u));
        const float speed = std::max(
            0.05f,
            settings.rainSpeed *
                (1.0f + settings.rainSpeedVariation * (uSpeed * 2.0f - 1.0f) * 0.75f));

        const float uInterval = hash01(mixIndex(seed, i, 4u));
        const float interval = std::clamp(
            settings.rainChangeInterval * (0.88f + 0.24f * uInterval),
            0.10f, 0.18f);
        const float phase = hash01(mixIndex(seed, i, 5u)) * interval;

        const float uSize = hash01(mixIndex(seed, i, 6u));
        const float sizeScale = 0.84f + 0.32f * uSize;
        const float streamGlyphSize = glyphSize * sizeScale;

        const float uLength = hash01(mixIndex(seed, i, 7u));
        const float streamLength = settings.rainStreamLength *
                                   (0.82f + 0.36f * uLength);
        const float lineSpacing = std::max(streamGlyphSize * 1.04f,
                                           streamLength / std::max(chars, 1.0f));

        const float uBrightness = hash01(mixIndex(seed, i, 8u));
        const float brightness = 0.74f + 0.52f * uBrightness;

        const float uTrail = hash01(mixIndex(seed, i, 9u));
        const float trailScale = 0.82f + 0.38f * uTrail;

        const float uStart = hash01(mixIndex(seed, i, 10u));
        const float wrapHalf = radius + lineSpacing * (chars - 1.0f) +
                               streamGlyphSize * 1.6f + 0.15f;
        const float initialY = (uStart * 2.0f - 1.0f) * wrapHalf;

        Stream s{};
        s.posSpeed = glm::vec4(x, z, initialY, speed);
        s.timing = glm::vec4(phase, interval, brightness, trailScale);
        s.shape = glm::vec4(lineSpacing, sizeScale, 0.0f, wrapHalf);
        s.ids = glm::uvec4(mixIndex(seed, i, 11u), i, charsPerStream_, 0u);
        streams_.push_back(s);
    }
    ++revision_;
    if (revision_ == 0) revision_ = 1;
}

uint32_t MatrixSphereRain::timeIndex(const Stream& stream, float timeSeconds) {
    const float t = std::max(timeSeconds, 0.0f);
    const float interval = std::max(stream.timing.y, 1.0e-3f);
    const float q = std::floor((t + stream.timing.x) / interval);
    return static_cast<uint32_t>(std::max(q, 0.0f));
}

uint32_t MatrixSphereRain::characterIndex(const Stream& stream,
                                          uint32_t charIndex,
                                          float timeSeconds) {
    return MatrixGlyphs::selectCharacter(
        stream.ids.x, stream.ids.y, charIndex, timeIndex(stream, timeSeconds));
}

float MatrixSphereRain::anchorY(const Stream& stream, float timeSeconds) {
    const float y = stream.posSpeed.z - stream.posSpeed.w * timeSeconds;
    return MatrixSphereMath::wrap(y, stream.shape.w);
}

glm::vec3 MatrixSphereRain::glyphPosition(const Stream& stream,
                                          uint32_t charIndex,
                                          float timeSeconds) {
    const float y = anchorY(stream, timeSeconds) +
                    static_cast<float>(charIndex) * stream.shape.x;
    return glm::vec3(stream.posSpeed.x, y, stream.posSpeed.y);
}

float MatrixSphereRain::containmentFade(const Stream& stream,
                                        uint32_t charIndex,
                                        float timeSeconds,
                                        float sphereRadius,
                                        float baseGlyphSize) {
    const glm::vec3 p = glyphPosition(stream, charIndex, timeSeconds);
    const float insideDistance = sphereRadius - glm::length(p);
    const float fadeWidth = std::max(baseGlyphSize * stream.shape.y * 0.9f, 0.02f);
    return smoothstep01(0.0f, fadeWidth, insideDistance);
}

bool MatrixSphereRain::glyphInside(const Stream& stream, uint32_t charIndex,
                                   float timeSeconds, float sphereRadius,
                                   float baseGlyphSize) {
    const glm::vec3 p = glyphPosition(stream, charIndex, timeSeconds);
    if (glm::length(p) >= sphereRadius) return false;
    return containmentFade(stream, charIndex, timeSeconds, sphereRadius,
                           baseGlyphSize) > 1.0e-4f;
}
