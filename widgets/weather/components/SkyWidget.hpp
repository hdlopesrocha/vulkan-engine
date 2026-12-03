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
    // Weather widget tabs: the day/night gradient and the celestial sphere
    // (Milky Way photo + moon) are separate tabs, but both edit this same
    // SkySettings block.
    void renderContent();
    void renderStarsContent();
    const SkySettings& getSettings() const { return settings; }
};
