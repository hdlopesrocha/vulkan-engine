#pragma once

#include "UniformObject.hpp"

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
void fillLightingUniform(UniformObject& ubo,
                         const lighting::LightCollection& lights);
