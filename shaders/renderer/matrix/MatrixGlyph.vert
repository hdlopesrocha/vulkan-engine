#version 450

// Visible 3D digital-rain glyph billboard. One instanced 6-vertex quad per
// (stream, glyph) pair; the vertex stage expands every glyph from the stream
// SSBO using absolute animation time. World-vertical upright billboards with
// no CPU per-glyph data or draw calls.
#include "../../includes/matrix/MatrixRainCommon.glsl"

layout(location = 0) out vec2 vUv;
layout(location = 1) out vec3 vWorldPos;
layout(location = 2) flat out vec4 vTiming;
layout(location = 3) flat out uint vGlyph;
layout(location = 4) flat out uint vStreamSeed;
layout(location = 5) flat out uint vStreamId;
layout(location = 6) flat out uint vTimeIndex;
layout(location = 7) flat out float vGlyphIndex;
layout(location = 8) flat out float vInside;

void main() {
    int chars = int(max(mf.rainParams.z, 1.0) + 0.5);
    int streamCount = int(max(mf.rainParams.w, 0.0) + 0.5);
    uint instance = uint(gl_InstanceIndex);
    uint total = uint(max(chars, 1) * max(streamCount, 0));
    if (instance >= total || total == 0u) {
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        vUv = vec2(0.0);
        vWorldPos = vec3(0.0);
        vTiming = vec4(0.0);
        vGlyph = 0u;
        vStreamSeed = 0u;
        vStreamId = 0u;
        vTimeIndex = 0u;
        vGlyphIndex = 0.0;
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
        vTiming = vec4(0.0);
        vGlyph = 0u;
        vStreamSeed = 0u;
        vStreamId = 0u;
        vTimeIndex = 0u;
        vGlyphIndex = 0.0;
        vInside = 0.0;
        return;
    }

    // Upright camera-facing billboard: right is horizontal, up is world +Y so
    // glyphs never tilt with sphere curvature or geodesic frames.
    vec3 worldUp = vec3(0.0, 1.0, 0.0);
    vec3 viewDir = mf.cameraPosTime.xyz - center;
    float vd = length(viewDir);
    viewDir = vd > 0.0001 ? viewDir / vd : vec3(0.0, 0.0, 1.0);
    vec3 right = cross(worldUp, viewDir);
    float rl = length(right);
    right = rl > 0.0001 ? right / rl : vec3(1.0, 0.0, 0.0);
    vec3 up = worldUp;

    vec2 q = MATRIX_QUAD[gl_VertexIndex % 6];
    float size = max(mf.rainParams.y * s.shape.y, 0.001);
    vec3 world = center + (right * q.x + up * q.y) * (size * 0.5);

    gl_Position = mf.viewProjection * vec4(world, 1.0);
    vUv = q * 0.5 + 0.5;
    vWorldPos = world;
    vTiming = s.timing;
    uint tIndex = matrixTimeIndex(s, time);
    vGlyph = matrixGlyphSelect(s.ids.x, s.ids.y, glyphIndex, tIndex);
    vStreamSeed = s.ids.x;
    vStreamId = s.ids.y;
    vTimeIndex = tIndex;
    vGlyphIndex = float(glyphIndex);
    vInside = inside;
}
