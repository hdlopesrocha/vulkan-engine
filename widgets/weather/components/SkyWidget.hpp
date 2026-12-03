#pragma once

#include "../../Widget.hpp"
#include "../../../weather/SkySettings.hpp"

class SkyWidget : public Widget {
private:
    // Reference to centralized settings owned externally (e.g., MyApp)
    SkySettings &settings;

public:
    explicit SkyWidget(SkySettings &settings);

    void render() override;
    // Weather widget Sky tab: the day gradient only. Night, stars and the moon
    // are edited by NightWidget / StarWidget / MoonWidget on their own tabs.
    void renderContent();
};
