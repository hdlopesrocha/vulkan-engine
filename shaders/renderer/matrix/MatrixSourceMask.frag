#version 450

// Sphere-only emissive source mask for the PostProcessRenderer lens flare.
// Glyphs are never part of this attachment, so they can neither become flare
// sources nor paint rectangular flare cards. The mask contains the projected
// sphere emission only; the post shader projects the sphere centre with the
// live camera and consumes this mask for source visibility/intensity.
#include "../../includes/matrix/MatrixRainCommon.glsl"

layout(location = 0) out vec4 outColor;

void main() {
    vec2 uv = gl_FragCoord.xy * mf.viewportSize.zw;
    vec2 ndc = uv * 2.0 - 1.0;
    vec4 farPoint = mf.invViewProjection * vec4(ndc, 1.0, 1.0);
    vec3 ro = mf.cameraPosTime.xyz;
    vec3 rd = normalize(farPoint.xyz / farPoint.w - ro);

    vec3 oc = ro - mf.sphereCenterRadius.xyz;
    float b = dot(oc, rd);
    float c = dot(oc, oc) - mf.sphereCenterRadius.w * mf.sphereCenterRadius.w;
    float h = b * b - c;
    float mask = 0.0;
    if (h >= 0.0) {
        float t = -b - sqrt(max(h, 0.0));
        if (t > 0.0) {
            vec3 p = ro + rd * t;
            vec3 n = normalize(p - mf.sphereCenterRadius.xyz);
            float facing = clamp(dot(n, normalize(-rd)), 0.0, 1.0);
            float fresnel = pow(clamp(1.0 - facing, 0.0, 1.0), 3.0);
            vec3 emission = mf.emissionParams.rgb * max(mf.emissionParams.w, 0.0);
            float luminance = dot(emission, vec3(0.2126, 0.7152, 0.0722));
            mask = clamp(luminance * (0.92 + 0.28 * fresnel) +
                         0.08 * max(mf.internalParams.y, 0.0), 0.0, 1.0);
        }
    }
    outColor = vec4(mask, 0.0, 0.0, 1.0);
}
