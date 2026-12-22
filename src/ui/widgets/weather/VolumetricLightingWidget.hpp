#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/world/weather/VolumetricSunlightSettings.hpp"

// Dedicated Volumetric Lighting panel: presets, general illumination/medium
// controls, sun/shadow/crepuscular-shaft controls, Rayleigh/Mie phase and
// colour, height/fog/scale-height/local density, temporal accumulation and
// cloud shadows, plus the volumetric debug-view selector. Edits the live
// VolumetricSunlightSettings block directly (same pattern as the Atmosphere
// and Atmospheric SDF panels).
class VolumetricLightingWidget : public Widget {
public:
    explicit VolumetricLightingWidget(VolumetricSunlightSettings& settings);

    void render() override;
    // Draws the controls without opening a window.
    void renderContent();

    const VolumetricSunlightSettings& currentSettings() const { return settings; }

private:
    VolumetricSunlightSettings& settings;
};
