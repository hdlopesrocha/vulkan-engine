#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/world/weather/NightSettings.hpp"

// Night-dome tint editor (horizon/zenith colours and intensity). Sun direction
// and the day gradient stay on the Light/Sky tabs.
class NightWidget : public Widget {
public:
    explicit NightWidget(NightSettings& settings);

    void render() override;
    // Draws the controls without opening a window (Weather widget Night tab).
    void renderContent();

private:
    NightSettings& settings;
};
