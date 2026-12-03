#pragma once

#include "Widget.hpp"
#include "AtmosphereSettings.hpp"

// Atmosphere panel: depth fog, exponential height fog, Rayleigh/Mie
// scattering, cloud-shadow softness and the volumetric quality tier.
// Mirrors CloudWidget's structure (self-contained sections packed into the
// shared column layout).
class AtmosphereWidget : public Widget {
public:
    explicit AtmosphereWidget(AtmosphereSettings& settings);
    void render() override;

private:
    AtmosphereSettings& settings;
};
