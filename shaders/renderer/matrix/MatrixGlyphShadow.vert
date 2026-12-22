#version 450

// Glyph shadow-map vertex stage: renders the exact same glyph instances and
// character selection as the visible pass, but billboards each glyph tangent
// to the sphere-local light (facing the sphere centre) so its bitmap projects a
// recognizable alpha-tested silhouette onto the inner shell from a cube face.
#include "../../includes/matrix/MatrixRainCommon.glsl"

layout(location = 0) out vec2 vUv;
layout(location = 1) out vec3 vWorldPos;
layout(location = 2) flat out uint vGlyph;
layout(location = 3) flat out float vInside;

void main() {
    int chars = int(max(mf.rainParams.z, 1.0) + 0.5);
    int streamCount = int(max(mf.rainParams.w, 0.0) + 0.5);
    uint instance = uint(gl_InstanceIndex);
    uint total = uint(max(chars, 1) * max(streamCount, 0));
    if (instance >= total || total == 0u || mf.shadowParams0.x < 0.5) {
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        vUv = vec2(0.0);
        vWorldPos = vec3(0.0);
        vGlyph = 0u;
        vInside = 0.0;
        return;
    }

    uint streamIndex = instance / uint(chars);
    uint glyphIndex = instance % uint(chars);
    MatrixStream s = streams[streamIndex];
    float time = max(mf.cameraPosTime.w, 0.0);
    vec3 center = matrixGlyphPosition(s, glyphIndex, time);
    float inside = matrixGlyphContainment(s, center);
    if (inside <= 0.001) {
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        vUv = vec2(0.0);
        vWorldPos = center;
        vGlyph = 0u;
        vInside = 0.0;
        return;
    }

    vec3 radial = center - mf.sphereCenterRadius.xyz;
    float rl = length(radial);
    radial = rl > 0.0001 ? radial / rl : vec3(0.0, 1.0, 0.0);
    vec3 worldUp = vec3(0.0, 1.0, 0.0);
    vec3 right = cross(worldUp, radial);
    float rightLen = length(right);
    if (rightLen < 0.0001) {
        right = cross(vec3(1.0, 0.0, 0.0), radial);
        rightLen = length(right);
        right = rightLen > 0.0001 ? right / rightLen : vec3(1.0, 0.0, 0.0);
    } else {
        right /= rightLen;
    }
    vec3 up = normalize(cross(radial, right));

    vec2 q = MATRIX_QUAD[gl_VertexIndex % 6];
    float size = max(mf.rainParams.y * s.shape.y, 0.001);
    vec3 world = center + (right * q.x + up * q.y) * (size * 0.5);

    int face = clamp(mp.faceIndex, 0, 5);
    gl_Position = mf.faceViewProjection[face] * vec4(world, 1.0);
    vUv = q * 0.5 + 0.5;
    vWorldPos = world;
    uint tIndex = matrixTimeIndex(s, time);
    vGlyph = matrixGlyphSelect(s.ids.x, s.ids.y, glyphIndex, tIndex);
    vInside = inside;
}
