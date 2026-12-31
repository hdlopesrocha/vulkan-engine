#pragma once

#include <glm/glm.hpp>

#include "src/render/gpu/ubo/UniformObject.hpp"

namespace lighting {
class LightCollection;
}

// Packs the rendered scene's owned lights into the scene UBO.
//
// - Only enabled lights are uploaded; the counts bound every shader loop.
// - The first enabled directional light also fills the legacy single-sun
//   fields (lightDirection/lightElevation/lightColor) used by the sky, raster,
//   water and diffuse-GI paths, so they always follow the correct scene.
// - With no enabled directional light the single-sun fields become a zero
//   colour and a night-safe direction (0, 1, 0).
// - A non-zero extraPointRadiance appends one unshadowed point light (e.g.
//   the tree emitter) after the scene's point lights when there is a free
//   slot; its fixed attenuation is (1.0, 0.09, 0.032).
void fillLightingUniform(UniformObject& ubo,
                         const lighting::LightCollection& lights,
                         const glm::vec3& extraPointPosition = glm::vec3(0.0f),
                         const glm::vec3& extraPointRadiance = glm::vec3(0.0f),
                         float extraPointRange = 0.0f,
                         float spotLightFactor = 1.0f);
