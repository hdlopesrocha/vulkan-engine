#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/world/lighting/LightCollection.hpp"

#include <cstdint>

#include <imgui.h>

// Scene-owned light editor. The widget never owns or copies lights: it edits
// the active scene's LightCollection in place. Scene switches call
// setCollection(); a selection whose id is not in the new collection is
// dropped, so no reference into the previous scene survives.
class LightWidget : public Widget {
public:
    explicit LightWidget(lighting::LightCollection* lights = nullptr);

    // Rebinds to another scene's collection (null is allowed for headless).
    void setCollection(lighting::LightCollection* lights);

    void render() override;
    // Draws the controls without opening a window, for the Weather widget's
    // Lights tab.
    void renderContent();

private:
    void syncSelection();
    void drawLightList();
    void drawSelectedLight();
    void createLight();
    void deleteSelected();
    void duplicateSelected();

    lighting::LightCollection* lights_ = nullptr;
    uint32_t selectedId_ = 0;
    int createType_ = 0;

    // Rename buffer, re-synced whenever the selection changes.
    char nameBuffer_[128] = {};
    uint32_t nameBufferId_ = 0;
};
