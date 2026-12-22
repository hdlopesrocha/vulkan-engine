#ifndef MATRIX_RAIN_COMMON_GLSL
#define MATRIX_RAIN_COMMON_GLSL

#include "../../ubo/MatrixSphereUniform.glsl"
#include "MatrixGlyphs.glsl"

// Set 0 is owned by MatrixSphereRenderer (all Matrix pipelines share it):
//   binding 0: MatrixSphereUniform UBO
//   binding 1: MatrixStream SSBO (one logical stream per entry)
//   binding 2: glyph shadow map sampler2DArray (declared by MatrixShadow.glsl)
layout(std140, set = 0, binding = 0) uniform MatrixFrameBlock {
    MatrixSphereUniform mf;
};

struct MatrixStream {
    vec4 posSpeed; // x, z, initialY, speed
    vec4 timing;   // phase, changeInterval, brightnessScale, trailScale
    vec4 shape;    // lineSpacing, sizeScale, depthBias, wrapHalfHeight
    uvec4 ids;     // seed, streamId, charsPerStream, reserved
};

layout(std430, set = 0, binding = 1) readonly buffer MatrixStreamBlock {
    MatrixStream streams[];
};

layout(push_constant) uniform MatrixPush {
    int mode;       // shell: 0 back, 1 front; glyph: 0 visible, shadow: face
    int faceIndex;  // shadow cube face / glyph mode
    int pad0;
    int pad1;
} mp;

const vec2 MATRIX_QUAD[6] = vec2[](
    vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0),
    vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));

uint matrixTimeIndex(MatrixStream s, float timeSeconds) {
    float interval = max(s.timing.y, 0.001);
    float q = floor((max(timeSeconds, 0.0) + s.timing.x) / interval);
    return uint(max(q, 0.0));
}

uint matrixCharacterIndex(MatrixStream s, uint glyphIndex, float timeSeconds) {
    return matrixGlyphSelect(s.ids.x, s.ids.y, glyphIndex,
                             matrixTimeIndex(s, timeSeconds));
}

float matrixWrap(float value, float halfExtent) {
    float h = max(halfExtent, 0.000001);
    float period = 2.0 * h;
    float w = mod(value + h, period);
    return w - h;
}

vec3 matrixGlyphPosition(MatrixStream s, uint glyphIndex, float timeSeconds) {
    float time = max(timeSeconds, 0.0);
    float y0 = matrixWrap(s.posSpeed.z - s.posSpeed.w * time, s.shape.w);
    float y = y0 + float(glyphIndex) * s.shape.x;
    return mf.sphereCenterRadius.xyz + vec3(s.posSpeed.x, y, s.posSpeed.y);
}

float matrixGlyphContainment(MatrixStream s, vec3 worldPos) {
    float radius = max(mf.sphereCenterRadius.w, 0.001);
    vec3 relative = worldPos - mf.sphereCenterRadius.xyz;
    float insideDistance = radius - length(relative);
    float fadeWidth = max(mf.rainParams.y * s.shape.y * 0.9, 0.02);
    return smoothstep(0.0, fadeWidth, insideDistance);
}

vec3 matrixTrailColor(float glyphIndex, float streamTrailScale,
                      uint streamSeed, uint streamId, uint timeIndex,
                      float globalTrailIntensity) {
    vec3 emission = mf.emissionParams.rgb;
    float chars = max(mf.rainParams.z, 1.0);
    float trailLen = max(1.0, chars * 0.38);
    float trail = exp(-glyphIndex / trailLen);
    float t = clamp(globalTrailIntensity * streamTrailScale, 0.0, 2.0);
    float brightnessFade = mix(1.0, mix(0.24, 1.0, trail), min(t, 1.25));
    vec3 color = emission;
    if (glyphIndex < 0.5) {
        vec3 lime = mix(emission * 1.25, vec3(0.72, 1.0, 0.42), 0.65);
        uint h = matrixHashU32(streamSeed ^ (streamId * 0x9e3779b9u) ^
                               (timeIndex * 0x85ebca6bu) ^ 0x51ed270bu);
        bool nearWhite = (h & 31u) == 0u;
        color = nearWhite ? vec3(0.84, 1.0, 0.88) : lime;
        brightnessFade *= 1.35;
    } else {
        float dim = 1.0 - mix(0.24, 1.0, trail);
        color = mix(emission, emission * vec3(0.30, 0.58, 0.38), dim);
    }
    return color * brightnessFade;
}

#endif // MATRIX_RAIN_COMMON_GLSL
