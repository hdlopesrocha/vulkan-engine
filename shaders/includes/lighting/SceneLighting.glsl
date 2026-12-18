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

#endif // SCENE_LIGHTING_GLSL
