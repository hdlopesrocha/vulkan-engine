#include "src/render/gpu/ubo/LightingUpload.hpp"

#include <algorithm>

#include "src/render/gpu/ubo/DirectionalLightUniform.hpp"
#include "src/render/gpu/ubo/PointLightUniform.hpp"
#include "src/world/lighting/DirectionalLight.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/world/lighting/PointLight.hpp"
#include "src/render/gpu/ubo/ProceduralLighting.hpp"

void fillLightingUniform(UniformObject& ubo,
                         const lighting::LightCollection& lights,
                         const glm::vec3& extraPointPosition,
                         const glm::vec3& extraPointRadiance,
                         float extraPointRange,
                         float spotLightFactor) {
    uint32_t directionalCount = 0;
    uint32_t pointCount = 0;

    lights.forEach([&](const lighting::Light& light) {
        if (!light.enabled()) return;
        switch (light.type()) {
            case lighting::LightType::Directional: {
                if (directionalCount >= kMaxDirectionalLights) break;
                const auto& source =
                    static_cast<const lighting::DirectionalLight&>(light);
                DirectionalLightUniform& out =
                    ubo.directionalLights[directionalCount];
                float enabledW = 1.0f;
                if (source.isSpot()) {
                    const float outer = proceduralLighting::outerCosineFromBeamAngleDeg(
                        source.getSpotBeamAngleDeg());
                    enabledW = proceduralLighting::encodedDirectionalEnabledW(outer);
                }
                out.directionEnabled =
                    glm::vec4(source.getDirection(), enabledW);
                const float spotScale = source.isSpot()
                    ? std::clamp(spotLightFactor, 0.0f, 2.0f) *
                          proceduralLighting::kSpotFlatCompatibilityScale
                    : 1.0f;
                out.colorShadow =
                    glm::vec4(source.getColor() * source.getIntensity() *
                                  spotScale,
                              source.castShadows() ? 1.0f : 0.0f);
                if (source.isSpot()) {
                    const glm::vec3 p = source.getSpotPosition();
                    out.params = glm::vec4(source.getIntensity(), p.x, p.y, p.z);
                } else {
                    out.params = glm::vec4(source.getIntensity(), 0.0f, 0.0f, 0.0f);
                }
                if (directionalCount == 0) {
                    // Legacy single-sun consumers: sky disc, raster surfaces,
                    // water reflection lobes and diffuse GI.
                    ubo.lightDirection = source.getDirection();
                    ubo.lightElevation = ubo.lightDirection.y;
                    ubo.lightColor =
                        source.getColor() * source.getIntensity();
                }
                ++directionalCount;
                break;
            }
            case lighting::LightType::Point: {
                if (pointCount >= kMaxPointLights) break;
                const auto& source =
                    static_cast<const lighting::PointLight&>(light);
                PointLightUniform& out = ubo.pointLights[pointCount];
                out.positionRange =
                    glm::vec4(source.getPosition(), source.getRange());
                out.colorShadow =
                    glm::vec4(source.getColor() * source.getIntensity(),
                              source.castShadows() ? 1.0f : 0.0f);
                const glm::vec3 attenuation = source.getAttenuation();
                out.attenuation = glm::vec4(attenuation.x, attenuation.y,
                                            attenuation.z, 1.0f);
                ++pointCount;
                break;
            }
            default:
                break;
        }
    });

    // Optional extra point light (tree emitter). Appended after the scene's
    // own point lights so scene-owned records stay at stable indices; it does
    // not cast shadow rays and uses a fixed inverse-power falloff.
    if (extraPointRadiance.x > 0.0f || extraPointRadiance.y > 0.0f ||
        extraPointRadiance.z > 0.0f) {
        if (pointCount < kMaxPointLights) {
            PointLightUniform& out = ubo.pointLights[pointCount];
            out.positionRange = glm::vec4(extraPointPosition, extraPointRange);
            out.colorShadow = glm::vec4(extraPointRadiance, 0.0f);
            out.attenuation = glm::vec4(1.0f, 0.09f, 0.032f, 1.0f);
            ++pointCount;
        }
    }

    // No enabled directional light: make the legacy day/night test read night
    // (sunElevation = -lightElevation negative) and kill the direct sun colour.
    // Shadow/disc consumers then see a dark key instead of a stale previous
    // scene's sun.
    if (directionalCount == 0) {
        ubo.lightDirection = glm::vec3(0.0f, 1.0f, 0.0f);
        ubo.lightElevation = 1.0f;
        ubo.lightColor = glm::vec3(0.0f);
    }

    ubo.lightCounts = glm::uvec4(directionalCount, pointCount, 0u, 0u);
}
