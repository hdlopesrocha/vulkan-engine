#version 450

#include "../../ubo/UniformObject.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 1) in vec3 inTint;
layout(location = 2) in vec3 inWorldPos;

layout(location = 0) out vec4 outColor;

layout(std140, set = 0, binding = 0) uniform SolidParamsBlock {
    UniformObject ubo;
};

#include "../../includes/weather/Foliage.glsl"

layout(set = 1, binding = 0) uniform sampler2D impostorAtlas;

void main() {
    vec4 texel = texture(impostorAtlas, inUV);
    // The atlas has a hard alpha edge; discard instead of blending so the
    // billboard writes depth and occludes terrain exactly like the SDF tree.
    if (texel.a < 0.45) discard;

    vec3 color = texel.rgb * inTint;
    color = applyFoliageTint(color, 1.0);
    float sun = max(dot(vec3(0.0, 1.0, 0.0), normalize(-ubo.lightDirection)), 0.0);
    color *= mix(0.68, 1.0, sun);
    outColor = vec4(color, 1.0);
}
