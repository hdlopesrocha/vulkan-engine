#pragma once

#include "../../Widget.hpp"
#include "../../../weather/AtmosphereSettings.hpp"

class AtmosphereWidget : public Widget {
public:
    explicit AtmosphereWidget(AtmosphereSettings& settings);
    void render() override;
    // Draws the sections without opening a window (Weather widget Atmosphere
    // tab).
    void renderContent();

private:
    AtmosphereSettings& settings;
};
