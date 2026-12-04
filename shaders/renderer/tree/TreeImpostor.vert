#version 450

// Far-distance tree billboards. The CPU-baked atlas stores kAtlasColumns view
// columns (30 degrees apart) by kAtlasRows pitch rows (6, 22 and 42 degrees).
// The quad always stands on the world +Y axis; only its facing direction
// follows the camera, so a tree does not roll with the view.
//
// The shader blends four atlas cells (two nearest yaw columns x two nearest
// pitch rows) instead of hard-picking one, and sways only the upper vertices
// toward the shared wind direction. The base row stays planted, so the
// impostor-distance hand-off is unchanged.
#include "../../ubo/UniformObject.glsl"

layout(location = 0) in vec2 inPosition; // x in [-0.5, 0.5], y in [0, 1]
layout(location = 1) in vec2 inTexCoord;
layout(location = 2) in vec4 inPositionHeight; // xyz = ground position, w = world height
layout(location = 3) in vec4 inYawAspect;      // x = yaw, y = width / height
layout(location = 4) in vec4 inTint;

layout(location = 0) out vec2 outUV0;
layout(location = 1) out vec2 outUV1;
layout(location = 2) out vec2 outUV2;
layout(location = 3) out vec2 outUV3;
layout(location = 4) out vec4 outWeights;
layout(location = 5) out vec3 outTint;
layout(location = 6) out vec3 outWorldPos;
// cos/sin of the instance yaw: the fragment rotates the captured tree-space
// normal into world space with the same transform that stamped the SDF tree.
layout(location = 7) flat out vec2 outYawCosSin;

layout(std140, set = 0, binding = 0) uniform SolidParamsBlock {
    UniformObject ubo;
};

layout(push_constant) uniform PushConstants {
    // x = impostor distance, y = atlas columns, z = atlas rows, w = tile size
    vec4 params;
    // x/y/z = baked pitch row elevations (radians), w unused
    vec4 rowPitch;
    // xy = horizontal wind direction, z = strength, w = seconds since start
    vec4 wind;
};

void main() {
    vec3 ground = inPositionHeight.xyz;
    float height = inPositionHeight.w;
    vec3 camPos = ubo.viewPosition;
    float dist = distance(ground, camPos);

    // Inside the hand-off range the real SDF tree is revealed by MyApp.
    // Far beyond the scene (or with an invalid height) the quad is degenerate.
    if (params.x <= 0.0 || dist < params.x || dist > 20000.0 || height <= 0.0) {
        outUV0 = outUV1 = outUV2 = outUV3 = vec2(0.0);
        outWeights = vec4(0.0);
        outTint = vec3(0.0);
        outWorldPos = ground;
        outYawCosSin = vec2(1.0, 0.0);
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

    // Conservative wind sway: quadratic height weight keeps the trunk base
    // fixed while the crown leans and flutters a few percent of its height.
    float heightT = clamp(inPosition.y, 0.0, 1.0);
    float bendWeight = heightT * heightT;
    vec3 windDir = vec3(wind.x, 0.0, wind.y);
    float windDirLen = length(windDir);
    windDir = windDirLen > 1e-4 ? windDir / windDirLen : vec3(1.0, 0.0, 0.0);
    float phase = dot(ground.xz, vec2(0.127, 0.173)) + wind.w * 1.35;
    float sway = 0.60 * sin(phase)
               + 0.28 * sin(phase * 2.3 + 1.7)
               + 0.12 * sin(phase * 0.47 + 0.5);
    float amplitude = max(wind.z, 0.0) * height * 0.045 * bendWeight;
    finalPos += windDir * (amplitude * sway);
    finalPos += right * (amplitude * 0.35 * sin(phase * 1.7 + 2.2));

    // Relative camera yaw selects and cross-fades two atlas columns. The
    // tree's stamp rotation is R_y(yaw) (Transformation::getRotation), which
    // maps a local camera azimuth theta to world theta - yaw; the runtime
    // therefore needs local = world + yaw to show the same side of the tree.
    float cameraYaw = atan(toCamera.z, toCamera.x);
    float rel = cameraYaw + inYawAspect.x;
    float turns = rel * 0.15915494309; // 1 / (2*pi)
    turns = turns - floor(turns + 0.5); // nearest signed turn, [-0.5, 0.5]
    int columns = int(params.y);
    float columnF = turns * float(columns);
    float columnBase = floor(columnF);
    float columnFrac = columnF - columnBase;
    int column0 = int(columnBase) % columns;
    if (column0 < 0) column0 += columns;
    int column1 = (column0 + 1) % columns;

    // Camera elevation selects and cross-fades the two nearest pitch rows.
    float cameraPitch = asin(clamp(toCamera.y, -1.0, 1.0));
    int row0;
    float rowFrac;
    if (cameraPitch <= rowPitch.y) {
        row0 = 0;
        rowFrac = clamp((cameraPitch - rowPitch.x) /
                        max(rowPitch.y - rowPitch.x, 1e-4), 0.0, 1.0);
    } else {
        row0 = 1;
        rowFrac = clamp((cameraPitch - rowPitch.y) /
                        max(rowPitch.z - rowPitch.y, 1e-4), 0.0, 1.0);
    }
    int row1 = row0 + 1;

    // Inset by ~1.5 output texels so linear filtering cannot pull the
    // neighbouring cell's transparent gutter into this view.
    vec2 localUV = clamp(inTexCoord, vec2(0.012), vec2(0.988));
    vec2 invCells = 1.0 / vec2(params.y, params.z);
    outUV0 = (vec2(float(column0), float(row0)) + localUV) * invCells;
    outUV1 = (vec2(float(column1), float(row0)) + localUV) * invCells;
    outUV2 = (vec2(float(column0), float(row1)) + localUV) * invCells;
    outUV3 = (vec2(float(column1), float(row1)) + localUV) * invCells;

    outWeights = vec4((1.0 - columnFrac) * (1.0 - rowFrac),
                      columnFrac * (1.0 - rowFrac),
                      (1.0 - columnFrac) * rowFrac,
                      columnFrac * rowFrac);
    outTint = inTint.rgb;
    outWorldPos = finalPos;
    outYawCosSin = vec2(cos(inYawAspect.x), sin(inYawAspect.x));
    gl_Position = ubo.viewProjection * vec4(finalPos, 1.0);
}
