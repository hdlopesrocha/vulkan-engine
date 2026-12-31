#pragma once

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

// CPU-side mirrors of the shared physical-lighting formulas used by the
// solid/octree shading headers and validated by the CPU test suite.
//
// Directional spot encoding preserves the fixed 48-byte DirectionalLightData
// record: directionEnabled.w = 1 + cos(outer half-angle) (>1 marks a spot),
// params.yzw = fixture world position, params.x = intensity (unchanged).
// The inner cone uses the fixed 35% softness ratio exposed by SceneLighting.
namespace proceduralLighting {

inline constexpr float kDirectionalSpotSoftness = 0.35f;

// Compatibility path: the flat/baked octree shading module ignores the spot
// encoding and evaluates a spot directional as an ordinary directional light.
// Authoritative spot colour is therefore stored at this fraction in the UBO
// (matching the legacy ~0.22 directional fill at night) while the live
// procedural shading path multiplies by the inverse gain inside the cone.
inline constexpr float kSpotFlatCompatibilityScale = 0.08f;
inline constexpr float kSpotLiveGain = 1.0f / kSpotFlatCompatibilityScale;

inline float outerCosineFromBeamAngleDeg(float beamAngleDeg) {
    const float clamped = std::clamp(beamAngleDeg, 1.0f, 179.0f);
    return std::cos(glm::radians(clamped * 0.5f));
}

inline float encodedDirectionalEnabledW(float outerCosine) {
    return 1.0f + std::clamp(outerCosine, -1.0f, 1.0f);
}

inline bool directionalIsSpot(float enabledW) {
    return enabledW > 1.001f;
}

inline float directionalSpotOuterCosine(float enabledW) {
    return std::clamp(enabledW - 1.0f, 0.0f, 1.0f);
}

inline float directionalSpotInnerCosine(float outerCosine) {
    return glm::mix(glm::clamp(outerCosine, 0.0f, 1.0f), 1.0f,
                    kDirectionalSpotSoftness);
}

// Smoothstage cone weight in [0,1]; cosAngle is measured between the fixture
// aim direction and the vector from fixture to surface.
inline float directionalSpotFactor(float enabledW, float cosAngle) {
    if (!directionalIsSpot(enabledW)) return 1.0f;
    const float outer = directionalSpotOuterCosine(enabledW);
    const float inner = directionalSpotInnerCosine(outer);
    const float t = std::clamp((cosAngle - outer) / std::max(inner - outer, 1.0e-5f),
                               0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float schlickFresnel(float f0, float cosTheta) {
    const float c = std::clamp(cosTheta, 0.0f, 1.0f);
    const float m = 1.0f - c;
    const float m2 = m * m;
    return f0 + (1.0f - f0) * m2 * m2 * m;
}

inline float dielectricFresnel(float cosTheta, float f0 = 0.04f) {
    return schlickFresnel(f0, cosTheta);
}

// Roughness-aware environment reflection weight: blends the material
// reflection strength with physical Fresnel for dielectrics or albedo-tinted
// metal reflectance, with a continuous roughness filter (no abrupt mirror
// switch) and AO/cavity attenuation. Keeps energy bounded in [0,1].
inline float reflectionMix(float reflectionStrength, float metallic,
                           float roughness, float cosTheta, float ao) {
    const float rs = std::clamp(reflectionStrength, 0.0f, 1.0f);
    const float metal = std::clamp(metallic, 0.0f, 1.0f);
    const float rough = std::clamp(roughness, 0.02f, 1.0f);
    const float fresnel = schlickFresnel(glm::mix(0.04f, 0.90f, metal), cosTheta);
    const float roughFilter = glm::mix(1.0f, 0.55f, rough);
    const float weight = glm::mix(rs * roughFilter,
                                  glm::mix(rs, 1.0f, fresnel) * roughFilter,
                                  glm::clamp(metal + rs * 0.5f, 0.0f, 1.0f));
    return std::clamp(weight * glm::clamp(ao, 0.0f, 1.0f), 0.0f, 1.0f);
}

}  // namespace proceduralLighting
