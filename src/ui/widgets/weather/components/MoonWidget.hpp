#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/world/weather/MoonSettings.hpp"

namespace lighting { class LightCollection; }
struct AtmosphereSettings;

// Moon editor: physical position/distance/orbit, artistic Moon Illusion,
// atmospheric refraction/compression/halo, physical Moonlight and presets.
// Illumination direction comes from the scene's live sun geometry; no separate
// moon-phase slider is needed. Real-time readouts use the same CPU MoonRuntime
// calculation as the renderer.
class MoonWidget : public Widget {
public:
    explicit MoonWidget(MoonSettings& settings,
                        lighting::LightCollection* lights = nullptr,
                        const AtmosphereSettings* atmosphere = nullptr);

    void render() override;
    // Draws the controls without opening a window (Weather widget Moon tab).
    void renderContent();

    // Live settings accessor for the Weather look summary (apparent diameter).
    const MoonSettings& settings() const { return moon; }
    // Scene switches replace the light collection; the live settings blocks
    // (sky/atmosphere) keep stable addresses owned by SceneRenderer.
    void setLightCollection(lighting::LightCollection* lights) { lights_ = lights; }
    void setAtmosphereSettings(const AtmosphereSettings* atmosphere) { atmosphere_ = atmosphere; }

private:
    MoonSettings& moon;
    lighting::LightCollection* lights_ = nullptr;
    const AtmosphereSettings* atmosphere_ = nullptr;
};
