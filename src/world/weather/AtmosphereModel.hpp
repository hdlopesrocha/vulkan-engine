#pragma once

// Master sky-radiance model selection for the shared atmosphere block.
// ArtisticGradient keeps the authored sky.horizonColor/zenithColor gradient
// (pre-Phase 9 baseline); PhysicalScattering evaluates the precomputed
// Rayleigh/Mie/ozone scattering LUTs in shaders/includes/weather/
// AtmosphereLut.glsl and still honours the authored night/stars/moon blocks.
// Mirrored into SkyUniform.atmosphereModel.x.
enum class AtmosphereModel {
    ArtisticGradient = 0,
    PhysicalScattering = 1
};
