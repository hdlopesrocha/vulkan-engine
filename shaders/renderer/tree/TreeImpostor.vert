#version 450

// Far-distance tree billboards. The CPU-baked atlas stores kAtlasColumns view
// columns (yaw around +Y, 45 degrees apart) by kAtlasRows pitch rows. The
// quad always stands on the world +Y axis; only its facing direction follows
// the camera, so a tree does not roll with the view.
#include "../../ubo/UniformObject.glsl"

layout(location = 0) in vec2 inPosition; // x in [-0.5, 0.5], y in [0, 1]
layout(location = 1) in vec2 inTexCoord;
layout(location = 2) in vec4 inPositionHeight; // xyz = ground position, w = world height
layout(location = 3) in vec4 inYawAspect;      // x = yaw, y = width / height
layout(location = 4) in vec4 inTint;

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec3 outTint;
layout(location = 2) out vec3 outWorldPos;

layout(std140, set = 0, binding = 0) uniform SolidParamsBlock {
    UniformObject ubo;
};

layout(push_constant) uniform PushConstants {
    // x = impostor distance, y = atlas columns, z = atlas rows, w = tile size
    vec4 params;
};

void main() {
    vec3 ground = inPositionHeight.xyz;
    float height = inPositionHeight.w;
    vec3 camPos = ubo.viewPosition;
    float dist = distance(ground, camPos);

    // Inside the hand-off range the real SDF tree is revealed by MyApp.
    // Far beyond the scene (or with an invalid height) the quad is degenerate.
    if (params.x <= 0.0 || dist < params.x || dist > 20000.0 || height <= 0.0) {
        outUV = vec2(0.0);
        outTint = vec3(0.0);
        outWorldPos = ground;
        gl_Position = vec4(0.0, 0.0, 2.0, 1.0);
        return;
    }

    vec3 toCamera = (camPos - ground) / max(dist, 1e-4);
    vec3 worldUp = vec3(0.0, 1.0, 0.0);
    vec3 right = cross(worldUp, toCamera);
    float rightLen = length(right);
    right = rightLen > 1e-4 ? right / rightLen : vec3(1.0, 0.0, 0.0);

    float width = max(0.05, inYawAspect.y) * height;
    vec3 center = ground + worldUp * (height * 0.5);
    vec3 finalPos = center
        + right * (inPosition.x * width)
        + worldUp * ((inPosition.y - 0.5) * height);

    // Relative camera yaw picks the closest baked column.
    float cameraYaw = atan(toCamera.z, toCamera.x);
    float rel = cameraYaw - inYawAspect.x;
    float turns = rel * 0.15915494309; // 1 / (2*pi)
    turns = turns - floor(turns + 0.5); // nearest signed turn, [-0.5, 0.5]
    int columns = int(params.y);
    int column = int(floor(turns * params.y + 0.5));
    column %= columns;
    if (column < 0) column += columns;
    int row = toCamera.y > 0.35 ? 1 : 0;

    // Inset by ~1.5 texels so linear filtering cannot pull the neighbouring
    // cell's transparent gutter into this view.
    vec2 localUV = clamp(inTexCoord, vec2(0.006), vec2(0.994));
    outUV = vec2((float(column) + localUV.x) / params.y,
                 (float(row) + localUV.y) / params.z);
    outTint = inTint.rgb;
    outWorldPos = finalPos;
    gl_Position = ubo.viewProjection * vec4(finalPos, 1.0);
}
