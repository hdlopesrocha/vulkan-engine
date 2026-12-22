#ifndef MATRIX_SHADOW_GLSL
#define MATRIX_SHADOW_GLSL

#include "MatrixRainCommon.glsl"

layout(set = 0, binding = 2) uniform sampler2DArray matrixShadowMap;

// Picks the same cube face used to build mf.faceViewProjection[] on the CPU.
int matrixShadowFace(vec3 d) {
    vec3 a = abs(d);
    if (a.x >= a.y && a.x >= a.z) return d.x >= 0.0 ? 0 : 1;
    if (a.y >= a.z) return d.y >= 0.0 ? 2 : 3;
    return d.z >= 0.0 ? 4 : 5;
}

// Returns 1.0 where the receiver is lit and 0.0 where it is fully shadowed by
// the alpha-tested glyph depth map. The map stores linear radial distance from
// the sphere-local light normalised by mf.shadowFlags.y; filtering is a small
// deterministic PCF kernel whose radius grows with softness and occluder gap
// (near/sharp, deep/soft) and whose depth compare uses glyphShadowBias.
float matrixShadowVisibility(vec3 worldPos, float softnessScale) {
    if (mf.shadowParams0.x < 0.5) return 1.0;
    vec3 lightPos = mf.sphereCenterRadius.xyz;
    vec3 d = worldPos - lightPos;
    float receiverDist = length(d);
    if (receiverDist < 0.0001) return 1.0;

    int face = matrixShadowFace(d);
    vec4 clip = mf.faceViewProjection[face] * vec4(worldPos, 1.0);
    if (clip.w <= 0.00001) return 1.0;
    vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
    if (uv.x < -0.1 || uv.x > 1.1 || uv.y < -0.1 || uv.y > 1.1) return 1.0;

    float shadowFar = max(mf.shadowFlags.y, 0.001);
    float bias = max(mf.shadowParams0.w, 0.0);
    float softness = max(mf.shadowParams0.z * softnessScale, 0.0);
    float distanceLimit = max(mf.shadowParams1.y, 0.01);
    float resolution = max(mf.shadowFlags.z, 64.0);
    vec2 texel = vec2(1.0 / resolution);

    vec2 cuv = clamp(uv, vec2(0.0), vec2(1.0));
    float storedCenter = texture(matrixShadowMap, vec3(cuv, float(face))).r * shadowFar;
    float centerGap = clamp(receiverDist - storedCenter, 0.0, shadowFar);
    float radiusNorm = max(mf.sphereCenterRadius.w, 0.01);
    float kernel = 1.0 + softness * (2.0 + 10.0 * clamp(centerGap / radiusNorm, 0.0, 1.0));

    float shadow = 0.0;
    float weightSum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            vec2 o = vec2(float(x), float(y));
            vec2 suv = clamp(uv + o * texel * kernel, vec2(0.0), vec2(1.0));
            float stored = texture(matrixShadowMap, vec3(suv, float(face))).r * shadowFar;
            float gap = receiverDist - stored;
            float occluded = (gap > bias && gap <= distanceLimit) ? 1.0 : 0.0;
            float w = exp(-0.35 * dot(o, o));
            shadow += occluded * w;
            weightSum += w;
        }
    }
    shadow /= max(weightSum, 0.0001);
    return clamp(1.0 - shadow, 0.0, 1.0);
}

#endif // MATRIX_SHADOW_GLSL
