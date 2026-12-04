#version 450

// Instanced leaf cards. The unit quad (binding 0) is expanded around each
// world-space card instance (binding 1). Wind is evaluated here from the live
// time/direction/strength push constants and the per-card stiffness/phase.
#include "../../ubo/UniformObject.glsl"
#include "../../includes/foliage/LeafAtlas.glsl"
#include "../../includes/foliage/Wind.glsl"
#include "../../includes/foliage/FoliageParams.glsl"

layout(location = 0) in vec2 inPosition; // x/y in [-0.5, 0.5]
layout(location = 1) in vec2 inTexCoord;
layout(location = 2) in vec4 inCenterSize;     // xyz = world center, w = size
layout(location = 3) in vec4 inAxisXStiffness; // xyz = card right, w = stiffness
layout(location = 4) in vec4 inAxisYPhase;     // xyz = card up, w = wind phase
layout(location = 5) in vec4 inAxisZCell;      // xyz = card normal, w = atlas cell
layout(location = 6) in vec4 inTintFade;       // rgb = tint, a = fade

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec3 outWorldPos;
layout(location = 2) out vec3 outTangent;
layout(location = 3) out vec3 outBitangent;
layout(location = 4) out vec3 outNormal;
layout(location = 5) out vec3 outTint;
layout(location = 6) flat out uint outCell;

layout(std140, set = 0, binding = 0) uniform SolidParamsBlock {
    UniformObject ubo;
};

void main() {
    const vec3 center = inCenterSize.xyz;
    const float cullDistance = pc.flutter.w;
    const float cameraDistance = distance(center, ubo.viewPosition);

    float size = inCenterSize.w * clamp(inTintFade.a, 0.0, 1.0);
    if (size <= 1e-5 ||
        (cullDistance > 0.0 && cameraDistance >= cullDistance)) {
        outUV = vec2(0.0);
        outWorldPos = center;
        outTangent = vec3(1.0, 0.0, 0.0);
        outBitangent = vec3(0.0, 1.0, 0.0);
        outNormal = vec3(0.0, 0.0, 1.0);
        outTint = vec3(0.0);
        outCell = 0u;
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        return;
    }

    // Fade the final few percent of the cull range by shrinking the card, so
    // the cutout disappears without a hard alpha pop.
    if (cullDistance > 0.0) {
        const float fadeRange = max(cullDistance * 0.08, 1.0);
        size *= clamp((cullDistance - cameraDistance) / fadeRange, 0.0, 1.0);
        if (size <= 1e-5) {
            outUV = vec2(0.0);
            outWorldPos = center;
            outTangent = vec3(1.0, 0.0, 0.0);
            outBitangent = vec3(0.0, 1.0, 0.0);
            outNormal = vec3(0.0, 0.0, 1.0);
            outTint = vec3(0.0);
            outCell = 0u;
            gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
            return;
        }
    }

    const vec3 axisX = foliageSafeNormalize(inAxisXStiffness.xyz,
                                           vec3(1.0, 0.0, 0.0));
    vec3 axisY = foliageSafeNormalize(inAxisYPhase.xyz, vec3(0.0, 1.0, 0.0));
    axisY = foliageSafeNormalize(axisY - axisX * dot(axisY, axisX),
                                 vec3(0.0, 1.0, 0.0));
    vec3 axisZ = foliageSafeNormalize(inAxisZCell.xyz, cross(axisX, axisY));
    axisZ = foliageSafeNormalize(cross(axisX, axisY), axisZ);
    axisY = foliageSafeNormalize(cross(axisZ, axisX), axisY);

    const float stiffness = clamp(inAxisXStiffness.w, 0.0, 1.0);
    const float phase = inAxisYPhase.w;
    const float time = pc.wind.x;
    const float strength = max(pc.wind.w, 0.0);
    const vec3 windDirection = foliageWindDirection(pc.wind.y, pc.wind.z);

    const vec3 sway = foliageSwayOffset(size, stiffness, phase, time,
                                        windDirection, strength, pc.flutter.z);
    const vec3 flutter = foliageFlutterOffset(
        inPosition, size, stiffness, phase, time, pc.flutter.y, pc.flutter.x,
        strength, windDirection, axisX, axisY, axisZ);

    const vec3 displacedCenter = center + sway;
    const vec3 worldPosition = displacedCenter +
                               axisX * (inPosition.x * size) +
                               axisY * (inPosition.y * size) + flutter;

    outUV = foliageCardUV(inTexCoord);
    outWorldPos = worldPosition;
    outTangent = axisX;
    outBitangent = axisY;
    outNormal = axisZ;
    outTint = max(inTintFade.rgb, vec3(0.0));
    outCell = uint(foliageClampCell(int(inAxisZCell.w + 0.5)));
    gl_Position = ubo.viewProjection * vec4(worldPosition, 1.0);
}
