#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"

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
