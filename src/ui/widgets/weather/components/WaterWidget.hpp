#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/render/passes/water/WaterRenderer.hpp"
#include "src/core/types/WaterSettings.hpp"
#include <vector>

class WaterWidget : public Widget {
public:
    WaterWidget(WaterRenderer* renderer_, std::vector<WaterSettings>* params_);
    void render() override;
    // Draws the per-layer sections without opening a window (Weather widget
    // Water tab). Also re-uploads the edited layer to the GPU.
    void renderContent();

private:
    WaterRenderer* renderer;
    std::vector<WaterSettings>* params;
    int currentLayer = 0;
    int selectedWaveBand = 0;
};
