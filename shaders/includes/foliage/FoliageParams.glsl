#ifndef FOLIAGE_PARAMS_GLSL
#define FOLIAGE_PARAMS_GLSL

// Push-constant block shared by Foliage.vert and Foliage.frag, matching
// FoliageRenderer::FoliagePushConstants (64 bytes, vertex+fragment).
layout(push_constant) uniform FoliagePushConstants {
    // x = time (s), y = wind X, z = wind Z, w = strength.
    vec4 wind;
    // x = flutter amplitude, y = flutter frequency, z = branch sway,
    // w = cull distance (0 disables culling).
    vec4 flutter;
    // x = alpha cutoff; yzw reserved.
    vec4 render;
    // x = first shared card, y = cards in this model, z = first tree
    // transform, w = tree transforms in this draw.
    uvec4 layer;
} pc;

#endif // FOLIAGE_PARAMS_GLSL
