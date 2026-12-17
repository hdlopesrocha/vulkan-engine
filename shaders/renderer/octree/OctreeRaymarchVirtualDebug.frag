#version 460

// ── Octree SDF raymarcher: SVSO diagnostic view display ───────────────────
// Tiny fullscreen passthrough for the experimental Shared Virtual SDF Octree
// debug views 138..147. The separate virtual trace module writes the debug
// colour into the hit-record position attachment and marks meta.z = 2; this
// shader copies that colour to the solid colour target without touching the
// normal solid/water shading modules (keeping their compiled binaries/cache
// untouched when SVSO is disabled).
#include "../../includes/Locations.glsl"

layout(set = 3, binding = 0) uniform sampler2D hitRecordPosT;
layout(set = 3, binding = 1) uniform sampler2D hitRecordNormalNode;
layout(set = 3, binding = 2) uniform sampler2D hitRecordMeta;

layout(location = FRAG_OUT_COLOR) out vec4 outColor;

void main() {
    ivec2 px = ivec2(gl_FragCoord.xy);
    vec4 meta = texelFetch(hitRecordMeta, px, 0);
    if (meta.z < 1.5) discard;
    vec3 color = texelFetch(hitRecordPosT, px, 0).rgb;
    outColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
