#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/world/weather/AuroraSettings.hpp"

// Aurora editor: pattern selector, master toggle, tuning sliders and colours.
// Night colours live on the Night tab and the season palette on the Season tab.
class AuroraWidget : public Widget {
public:
    explicit AuroraWidget(AuroraSettings& settings);

    void render() override;
    // Draws the controls without opening a window (Weather widget Aurora tab).
    // Returns true when any value changed (the caller syncs the active palette).
    bool renderContent();
    const AuroraSettings& currentSettings() const { return settings; }

private:
    AuroraSettings& settings;
};
