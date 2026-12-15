#pragma once

#include "../../Widget.hpp"
#include "../../../weather/AuroraSettings.hpp"

// Aurora editor: the IFS-curtain master toggle plus its fold/colour controls.
// Night colours live on the Night tab and the season palette on the Season tab.
class AuroraWidget : public Widget {
public:
    explicit AuroraWidget(AuroraSettings& settings);

    void render() override;
    // Draws the controls without opening a window (Weather widget Aurora tab).
    void renderContent();

private:
    AuroraSettings& settings;
};
