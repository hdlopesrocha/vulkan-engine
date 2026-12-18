#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/world/weather/StarSettings.hpp"

// Star-field editor: procedural intensity plus the real Milky-Way photo
// alignment. Moon and night-dome controls live in their own components.
class StarWidget : public Widget {
public:
    explicit StarWidget(StarSettings& settings);

    void render() override;
    // Draws the controls without opening a window (Weather widget Stars tab).
    void renderContent();

private:
    StarSettings& settings;
};
