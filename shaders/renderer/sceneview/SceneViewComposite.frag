#version 460

// Final composite for one tiled scene window.
//
// The per-window terrain pass writes a colour target whose alpha is 1 where the
// SDF raymarch hit a surface and 0 on a miss. This pass fills the miss pixels
// with the shared equirectangular sky and outputs a ready-to-display image.
// It deliberately keeps the window path independent of the main post-process
// chain (water/brush/vegetation overlays are single-scene features); the SDF
// terrain, water raymarch and material shading are all already in sceneColor.

#include "../../includes/Locations.glsl"

layout(set = 0, binding = 0) uniform sampler2D sceneColorTex;
layout(set = 0, binding = 1) uniform sampler2D sceneSkyTex;
layout(std140, set = 0, binding = 2) uniform ViewCompositeBlock {
    mat4 invViewProjection;
    vec4 viewPosition;
    vec4 screenSize; // xy = target extent in pixels
} view;

layout(location = FRAG_OUT_COLOR) out vec4 outColor;

const float PI = 3.14159265358979;

vec2 dirToEquirectUV(vec3 dir) {
    vec2 uv;
    uv.x = atan(dir.z, dir.x) / (2.0 * PI) + 0.5;
    uv.y = acos(clamp(dir.y, -1.0, 1.0)) / PI;
    return uv;
}

void main() {
    vec2 uv = gl_FragCoord.xy / max(view.screenSize.xy, vec2(1.0));

    vec4 sceneColor = texture(sceneColorTex, uv);

    // Reconstruct the view ray at the far plane. The sky only needs the
    // direction, so no depth fetch is required.
    vec2 ndc = uv * 2.0 - 1.0;
    vec4 clip = vec4(ndc, 1.0, 1.0);
    vec4 world = view.invViewProjection * clip;
    world /= world.w;
    vec3 viewDir = normalize(world.xyz - view.viewPosition.xyz);

    vec3 skyColor = texture(sceneSkyTex, dirToEquirectUV(viewDir)).rgb;
    float isSolid = clamp(sceneColor.a, 0.0, 1.0);
    vec3 color = mix(skyColor, sceneColor.rgb, isSolid);
    outColor = vec4(color, 1.0);
}
