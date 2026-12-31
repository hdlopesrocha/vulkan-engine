#ifndef SCENE_LIGHTING_GLSL
#define SCENE_LIGHTING_GLSL

// Shared scene-light helpers. Light records live in UniformObject
// (shaders/ubo/UniformObject.glsl) and are packed per scene by
// src/render/gpu/ubo/LightingUpload.cpp.

// Physical inverse-power falloff A(d) = 1 / (kc + kl*d + kq*d^2). The epsilon
// keeps d == 0 finite (the caller usually skips the coincident case).
float sceneLightAttenuation(vec3 coefficients, float distanceToLight) {
    float d = max(distanceToLight, 0.0);
    float denominator = coefficients.x + coefficients.y * d +
                        coefficients.z * d * d;
    return 1.0 / max(denominator, 1.0e-4);
}

#ifndef OCTREE_NO_PROCEDURAL_SDF
// Directional stadium floodlight beam approximation. The fixed 48-byte
// DirectionalLightData record reserves params.yzw for the fixture world
// position and uses directionEnabled.w = 1 + cos(outerHalfAngle) (>1 marks a
// spotlight). Returns the smooth angular cone weight and writes the incident
// direction L (from surface toward the light). Non-spot lights return 1.
float sceneDirectionalSpotLiveGain(DirectionalLightData light) {
    return light.directionEnabled.w > 1.001 ? 12.5 : 1.0;
}

float sceneDirectionalSpotFactor(DirectionalLightData light, vec3 worldPos,
                                 out vec3 L) {
    L = -normalize(light.directionEnabled.xyz);
    const float w = light.directionEnabled.w;
    if (w <= 1.001) return 1.0;
    const float outer = clamp(w - 1.0, 0.0, 1.0);
    const float inner = mix(outer, 1.0, 0.35);
    const vec3 delta = light.params.yzw - worldPos;
    const float d2 = dot(delta, delta);
    if (d2 < 1.0e-8) return 0.0;
    L = delta * inversesqrt(d2);
    const vec3 aim = normalize(light.directionEnabled.xyz);
    const float cosAngle = clamp(dot(-L, aim), -1.0, 1.0);
    return smoothstep(outer, inner, cosAngle);
}

// Energy-bounded roughness-aware environment reflection weight (mirrors
// src/render/gpu/ubo/ProceduralLighting.hpp reflectionMix()).
float sceneReflectionMix(float reflectionStrength, float metallic,
                         float roughness, float cosTheta, float ao) {
    const float rs = clamp(reflectionStrength, 0.0, 1.0);
    const float metal = clamp(metallic, 0.0, 1.0);
    const float rough = clamp(roughness, 0.02, 1.0);
    const float f0 = mix(0.04, 0.90, metal);
    const float m = 1.0 - clamp(cosTheta, 0.0, 1.0);
    const float fresnel = f0 + (1.0 - f0) * m * m * m * m * m;
    const float roughFilter = mix(1.0, 0.55, rough);
    const float weight = mix(rs * roughFilter,
                             mix(rs, 1.0, fresnel) * roughFilter,
                             clamp(metal + rs * 0.5, 0.0, 1.0));
    return clamp(weight * clamp(ao, 0.0, 1.0), 0.0, 1.0);
}

#endif // !OCTREE_NO_PROCEDURAL_SDF
#endif // SCENE_LIGHTING_GLSL
