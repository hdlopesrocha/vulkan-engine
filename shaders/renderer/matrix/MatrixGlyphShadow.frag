#version 450

// Alpha-tested depth-only glyph shadow fragment. Empty billboard pixels are
// discarded so no rectangular card can ever write depth or cast a shadow.
// Depth stores linear radial distance from the sphere-local light normalized
// by shadowFlags.y (shared with MatrixShadow.glsl's receiver compare).
#include "../../includes/matrix/MatrixRainCommon.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec3 vWorldPos;
layout(location = 2) flat in uint vGlyph;
layout(location = 3) flat in float vInside;

void main() {
    if (vInside <= 0.001) discard;
    if (!matrixGlyphMask(vGlyph, vUv)) discard;
    float shadowFar = max(mf.shadowFlags.y, 0.001);
    float dist = length(vWorldPos - mf.sphereCenterRadius.xyz);
    gl_FragDepth = clamp(dist / shadowFar, 0.0, 1.0);
}
