#pragma once

#include "../../Widget.hpp"
#include "../../../weather/MoonSettings.hpp"

// Moon editor: base position, real distance/eccentricity, orbit and surface
// look. Illumination comes from the Light direction, so there is no separate
// moon-phase control; the Orbit Phase slider is the live orbital position.
class MoonWidget : public Widget {
public:
    explicit MoonWidget(MoonSettings& settings);

    void render() override;
    // Draws the controls without opening a window (Weather widget Moon tab).
    void renderContent();

    // Live settings accessor for the Weather look summary (apparent diameter).
    const MoonSettings& settings() const { return moon; }

private:
    MoonSettings& moon;
};
