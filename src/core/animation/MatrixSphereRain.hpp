#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/settings/MatrixSphereSettings.hpp"

// Deterministic CPU model and GPU stream descriptor generator for the
// three-dimensional Matrix digital rain. Each stream owns a fixed world X/Z
// column, speed, phase, length/spacing, brightness, character-change interval,
// trail factor and seed. Glyph positions are a pure function of absolute time
// and wrap vertically in world space; the actual thousands of glyph billboards
// are expanded on the GPU from these descriptors (no CPU object per glyph).
class MatrixSphereRain {
public:
    // 64-byte GPU stream descriptor layout (std430-compatible; mirrored by
    // shaders/includes/matrix/MatrixRainCommon.glsl).
    struct Stream {
        glm::vec4 posSpeed; // x, z, initialY, speed (world units, s)
        glm::vec4 timing;   // phase, changeInterval, brightnessScale, trailScale
        glm::vec4 shape;    // lineSpacing, sizeScale, depthBias, wrapHalfHeight
        glm::uvec4 ids;     // per-stream seed, streamId, charsPerStream, reserved
    };
    static_assert(sizeof(Stream) == 64u, "MatrixSphereRain::Stream GPU layout");

    void reconfigure(const MatrixSphereSettings& settings);
    const std::vector<Stream>& streams() const { return streams_; }
    uint32_t streamCount() const { return static_cast<uint32_t>(streams_.size()); }
    uint32_t glyphCount() const {
        return streamCount() * charsPerStream_;
    }
    uint32_t charsPerStream() const { return charsPerStream_; }
    uint64_t revision() const { return revision_; }

    static uint32_t timeIndex(const Stream& stream, float timeSeconds);
    static uint32_t characterIndex(const Stream& stream, uint32_t charIndex,
                                   float timeSeconds);
    static float anchorY(const Stream& stream, float timeSeconds);
    static glm::vec3 glyphPosition(const Stream& stream, uint32_t charIndex,
                                   float timeSeconds);
    static float containmentFade(const Stream& stream, uint32_t charIndex,
                                 float timeSeconds, float sphereRadius,
                                 float baseGlyphSize);
    static bool glyphInside(const Stream& stream, uint32_t charIndex,
                            float timeSeconds, float sphereRadius,
                            float baseGlyphSize);
    static float wrapHalfHeight(const Stream& stream) { return stream.shape.w; }

private:
    std::vector<Stream> streams_;
    uint32_t charsPerStream_ = 0;
    uint64_t revision_ = 0;
};
