#version 450

#include "../../ubo/UniformObject.glsl"

layout(location = 0) in vec2 inUV0;
layout(location = 1) in vec2 inUV1;
layout(location = 2) in vec2 inUV2;
layout(location = 3) in vec2 inUV3;
layout(location = 4) in vec4 inWeights;
layout(location = 5) in vec3 inTint;
layout(location = 6) in vec3 inWorldPos;

layout(location = 0) out vec4 outColor;

layout(std140, set = 0, binding = 0) uniform SolidParamsBlock {
    UniformObject ubo;
};

#include "../../includes/weather/Foliage.glsl"

layout(set = 1, binding = 0) uniform sampler2D impostorAtlas;

// The solid pass is single-sampled, so alpha-to-coverage is unavailable.
// This ordered-dither threshold is the A2C approximation: coverage keeps the
// pipeline opaque with depth writes, while partially covered leaf edges
// dissipate stochastically instead of ending in a hard staircase.
float bayer4(ivec2 p) {
    const float kernel[16] = float[16](
         0.0,  8.0,  2.0, 10.0,
        12.0,  4.0, 14.0,  6.0,
         3.0, 11.0,  1.0,  9.0,
        15.0,  7.0, 13.0,  5.0);
    return (kernel[(p.y & 3) * 4 + (p.x & 3)] + 0.5) / 16.0;
}

void main() {
    vec4 s0 = texture(impostorAtlas, inUV0);
    vec4 s1 = texture(impostorAtlas, inUV1);
    vec4 s2 = texture(impostorAtlas, inUV2);
    vec4 s3 = texture(impostorAtlas, inUV3);

    // Cross-fade the four cells in premultiplied space so transparent texels
    // of one view cannot darken the neighbouring view's colour.
    float alpha = dot(vec4(s0.a, s1.a, s2.a, s3.a), inWeights);
    vec3 rgb = (s0.rgb * s0.a * inWeights.x +
                s1.rgb * s1.a * inWeights.y +
                s2.rgb * s2.a * inWeights.z +
                s3.rgb * s3.a * inWeights.w) / max(alpha, 1e-4);

    // Soft coverage threshold with a screen-space dither. Opaque cutout: the
    // surviving pixels still write depth like the SDF tree.
    float coverage = smoothstep(0.26, 0.58, alpha);
    if (coverage <= bayer4(ivec2(gl_FragCoord.xy))) discard;

    vec3 color = rgb * inTint;
    color = applyFoliageTint(color, 1.0);

    // Baked leaf cards already carry a view-independent sun/AO term. The
    // runtime adds the live scene light on top, keeping the hand-off from the
    // real SDF tree visually close when the sun or weather changes.
    vec3 lightDir = normalize(-ubo.lightDirection);
    float sun = clamp(dot(vec3(0.0, 1.0, 0.0), lightDir), 0.0, 1.0);
    float horizon = clamp(dot(normalize(vec3(0.35, 0.90, 0.25)), lightDir), 0.0, 1.0);
    float lighting = 0.78 + 0.22 * sun + 0.08 * horizon;
    vec3 sunTint = mix(vec3(1.0), ubo.lightColor, 0.18);
    outColor = vec4(color * lighting * sunTint, 1.0);
}
