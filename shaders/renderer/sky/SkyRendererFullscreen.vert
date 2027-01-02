#version 450

// Fullscreen triangle that reconstructs world-space position from clip space.
// The sky fragment shader only needs the view direction, which we reconstruct
// using the inverse view-projection matrix already in the UBO.

#include "../../includes/Locations.glsl"

layout(location = VARY_POSWORLD) out vec3 fragPosWorld;
layout(location = VARY_NORMAL) out vec3 fragNormal;

#include "../../includes/SceneBindings.glsl"

const vec2 POSITIONS[3] = vec2[](
    vec2(-1.0, -1.0),
    vec2( 3.0, -1.0),
    vec2(-1.0,  3.0)
);

void main() {
    vec2 clipPos = POSITIONS[gl_VertexIndex];
    gl_Position = vec4(clipPos, 0.0, 1.0);

    // Reconstruct the sky view direction from the view-projection rotation
    // rows/scales instead of inverse(viewProjection). At planet-scale camera
    // positions the inverse far-plane arithmetic loses the view direction
    // (banded/constant sky gradient); the explicit basis is exact anywhere.
    vec3 row0 = vec3(ubo.viewProjection[0][0], ubo.viewProjection[1][0],
                     ubo.viewProjection[2][0]);
    vec3 row1 = vec3(ubo.viewProjection[0][1], ubo.viewProjection[1][1],
                     ubo.viewProjection[2][1]);
    float sx = length(row0);
    float sy = length(row1);
    vec3 right = sx > 1.0e-8 ? row0 / sx : vec3(1.0, 0.0, 0.0);
    vec3 up = sy > 1.0e-8 ? -row1 / sy : vec3(0.0, 1.0, 0.0);
    right = normalize(right - up * dot(right, up));
    vec3 forward = normalize(cross(up, right));
    float tanX = sx > 1.0e-8 ? 1.0 / sx : 1.0;
    float tanY = sy > 1.0e-8 ? 1.0 / sy : 1.0;
    vec3 viewDir = normalize(forward + right * (clipPos.x * tanX) -
                             up * (clipPos.y * tanY));
    fragPosWorld = ubo.viewPosition + viewDir * 1000.0;
    fragNormal = vec3(0.0, 1.0, 0.0);
}
