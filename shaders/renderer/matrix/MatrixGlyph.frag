#version 450

// Visible glyph fragment: samples the shared 8x8 bitmap, discards empty
// billboard pixels, applies the green/lime/near-white hierarchy with depth and
// trail brightness, and optionally receives a subtle glyph-to-glyph shadow.
// Output is additive emission (alpha channel untouched so the solid target
// stays opaque); emission remains visible under shadows.
#include "../../includes/matrix/MatrixShadow.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec3 vWorldPos;
layout(location = 2) flat in vec4 vTiming;
layout(location = 3) flat in uint vGlyph;
layout(location = 4) flat in uint vStreamSeed;
layout(location = 5) flat in uint vStreamId;
layout(location = 6) flat in uint vTimeIndex;
layout(location = 7) flat in float vGlyphIndex;
layout(location = 8) flat in float vInside;

layout(location = 0) out vec4 outColor;

void main() {
    if (vInside <= 0.001) discard;
    if (!matrixGlyphMask(vGlyph, vUv)) discard;
    // Keep every visible glyph pixel inside the volume ||p - c|| < R.
    if (length(vWorldPos - mf.sphereCenterRadius.xyz) >= mf.sphereCenterRadius.w)
        discard;

    vec3 color = matrixTrailColor(vGlyphIndex, vTiming.w, vStreamSeed,
                                  vStreamId, vTimeIndex, mf.rainParams.x);
    float brightness = max(mf.internalParams.w, 0.0) * max(vTiming.z, 0.0);

    // Depth-scaled brightness: foreground streams read brighter, rear layers
    // recede; perspective projection supplies the physical size scaling.
    float camDist = length(mf.cameraPosTime.xyz - vWorldPos);
    float refDist = length(mf.cameraPosTime.xyz - mf.sphereCenterRadius.xyz);
    float depthCue = clamp(refDist / max(camDist, 0.001), 0.55, 1.18);
    brightness *= depthCue;

    float lit = 1.0;
    if (mf.shadowParams0.x > 0.5 && mf.shadowFlags.x > 0.5) {
        float visibility = matrixShadowVisibility(vWorldPos, 0.65);
        float w = clamp(mf.shadowParams0.y * mf.shadowParams1.z * 0.35, 0.0, 1.0);
        lit = mix(1.0, visibility, w);
    }

    float fade = clamp(vInside, 0.0, 1.0);
    vec3 finalColor = color * brightness * lit * fade;
    outColor = vec4(max(finalColor, vec3(0.0)), 0.0);
}
