#version 450

// Fullscreen analytic SDF sphere shell + isolated dark stage. One pure sphere
// d(p) = ||p - c|| - R; no displacement, tessellation or deformation.
//   mode 0 (back pass): dark-green stage background + inner shell receiving the
//                       glyph shadow map; writes sphere far depth for glyph
//                       occlusion; opaque.
//   mode 1 (front pass): translucent emissive shell blended over the glyph
//                        volume; premultiplied alpha, no depth write.
#include "../../includes/matrix/MatrixShadow.glsl"

layout(location = 0) out vec4 outColor;

bool traceSphere(vec3 ro, vec3 rd, out float tNear, out float tFar) {
    vec3 oc = ro - mf.sphereCenterRadius.xyz;
    float b = dot(oc, rd);
    float c = dot(oc, oc) - mf.sphereCenterRadius.w * mf.sphereCenterRadius.w;
    float h = b * b - c;
    if (h < 0.0) {
        tNear = 0.0;
        tFar = 0.0;
        return false;
    }
    float s = sqrt(max(h, 0.0));
    tNear = -b - s;
    tFar = -b + s;
    return true;
}

vec3 rayDirection(vec2 uv) {
    vec2 ndc = uv * 2.0 - 1.0;
    vec4 far = mf.invViewProjection * vec4(ndc, 1.0, 1.0);
    return normalize(far.xyz / far.w - mf.cameraPosTime.xyz);
}

float shadowLit(vec3 p) {
    if (mf.shadowParams1.w < 0.5) return 1.0;
    float vis = matrixShadowVisibility(p, 1.0);
    float attenuation = (1.0 - vis) * clamp(
        mf.shadowParams1.x * mf.shadowParams0.y * mf.shadowParams1.z,
        0.0, 1.0);
    return clamp(1.0 - attenuation, 0.0, 1.0);
}

vec3 stageBackground(vec2 uv) {
    float aspect = mf.viewportSize.x / max(mf.viewportSize.y, 1.0);
    vec2 g = (uv - vec2(0.5)) * vec2(aspect, 1.0);
    float radial = length(g);
    float vignette = 1.0 - smoothstep(0.18, 0.95, radial);
    vec3 base = vec3(0.0004, 0.0010, 0.00055);
    vec3 tint = vec3(0.0014, 0.0058, 0.0026) * (0.18 + 0.82 * vignette);
    return base + tint;
}

void main() {
    vec2 uv = gl_FragCoord.xy * mf.viewportSize.zw;
    vec3 ro = mf.cameraPosTime.xyz;
    vec3 rd = rayDirection(uv);
    float tNear, tFar;
    bool hit = traceSphere(ro, rd, tNear, tFar);

    float radius = max(mf.sphereCenterRadius.w, 0.001);
    vec3 shellBase = mf.sphereBaseParams.rgb;
    vec3 emission = mf.emissionParams.rgb * max(mf.emissionParams.w, 0.0);
    float rimStrength = max(mf.internalParams.y, 0.0);
    float lightPower = max(mf.internalParams.x, 0.0) * max(mf.internalParams.z, 0.0);

    if (mp.mode == 0) {
        vec3 color = stageBackground(uv);
        float depth = 1.0;
        if (hit && tFar > 0.0) {
            vec3 p = ro + rd * tFar;
            vec3 n = normalize(p - mf.sphereCenterRadius.xyz);
            vec3 v = normalize(-rd);
            float facing = abs(dot(n, v));
            float rim = pow(clamp(1.0 - facing, 0.0, 1.0), 3.2);
            float lit = shadowLit(p);
            // Emissive boundary and glass base remain visible in shadow.
            color = shellBase * 0.12;
            color += emission * (0.008 + 0.30 * rim * rimStrength) * 0.50;
            vec3 litColor = (shellBase * 0.70 + emission * 0.105) * lightPower;
            color += litColor * lit * 0.72;
            vec4 clip = mf.viewProjection * vec4(p, 1.0);
            depth = clamp(clip.z / clip.w, 0.0, 1.0);
        }
        gl_FragDepth = depth;
        outColor = vec4(color, 1.0);
        return;
    }

    // Front translucent shell layer.
    if (!hit || tNear <= 0.0) discard;
    gl_FragDepth = 1.0;
    vec3 p = ro + rd * tNear;
    vec3 n = normalize(p - mf.sphereCenterRadius.xyz);
    vec3 v = normalize(-rd);
    float facing = clamp(dot(n, v), 0.0, 1.0);
    float fresnel = pow(clamp(1.0 - facing, 0.0, 1.0), 3.0);
    float lit = shadowLit(p);

    vec3 color = emission * (0.028 + 0.38 * fresnel * rimStrength) * 0.80;
    color += (shellBase * 0.85 + emission * 0.16) * lightPower * lit * 0.52;
    // Restrained glass-like reflective sheen at grazing angles.
    color += (emission * 0.20 + vec3(0.009, 0.022, 0.014)) * fresnel * 0.42;

    float transparency = clamp(mf.sphereBaseParams.w, 0.0, 1.0);
    float alpha = clamp(mix(1.0 - transparency, 0.72, fresnel) * 0.74, 0.0, 0.88);
    outColor = vec4(max(color, vec3(0.0)) * alpha, alpha);
}
