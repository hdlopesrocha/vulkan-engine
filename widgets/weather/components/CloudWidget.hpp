#pragma once

#include "../../Widget.hpp"
#include "../../../weather/CloudSettings.hpp"

class CloudWidget : public Widget {
public:
    explicit CloudWidget(CloudSettings& settings);
    void render() override;
    // Draws the sections without opening a window (Weather widget Clouds tab).
    void renderContent();

private:
    CloudSettings& settings;
};
