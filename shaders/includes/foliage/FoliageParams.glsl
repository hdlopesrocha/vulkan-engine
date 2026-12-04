#ifndef FOLIAGE_PARAMS_GLSL
#define FOLIAGE_PARAMS_GLSL

// Push-constant block shared by Foliage.vert and Foliage.frag, matching
// FoliageRenderer::FoliagePushConstants (48 bytes, vertex+fragment).
layout(push_constant) uniform FoliagePushConstants {
    // x = time (s), y = wind X, z = wind Z, w = strength.
    vec4 wind;
    // x = flutter amplitude, y = flutter frequency, z = branch sway,
    // w = cull distance (0 disables culling).
    vec4 flutter;
    // x = alpha cutoff; yzw reserved.
    vec4 render;
} pc;

#endif // FOLIAGE_PARAMS_GLSL
