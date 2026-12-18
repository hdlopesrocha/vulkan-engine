#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/world/weather/AtmosphericSdfSettings.hpp"

// Atmospheric SDF editor: repeated brush-style signed distance fields ray
// marched in the post-process pass before the atmosphere. Edits the
// AtmosphereSettings::atmosphericSdf block live; it is an independent
// user-owned mode, not part of the WeatherSystem State or season palettes.
class AtmosphericSdfWidget : public Widget {
public:
    explicit AtmosphericSdfWidget(AtmosphericSdfSettings& settings);

    void render() override;
    // Draws the controls without opening a window (Weather widget Atmospheric
    // SDF tab).
    void renderContent();

    const AtmosphericSdfSettings& currentSettings() const { return settings; }

private:
    AtmosphericSdfSettings& settings;
};
