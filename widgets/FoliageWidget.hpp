#pragma once

#include <functional>
#include <utility>

#include "Widget.hpp"
#include "../models/tree/foliage/FoliageSettings.hpp"

class FoliageRenderer;
namespace foliage {
class FoliageSystem;
}

// Editor for the instanced leaf-card foliage. It edits the shared
// FoliageSettings in place and mirrors changes into the renderer immediately;
// the optional onChanged callback lets the integrator rebuild the CPU card
// vector (the settings are snapshotted by the builder, never read live while a
// build is running).
//
// The atlas preview is a CPU down-sample exposed by FoliageRenderer, so the
// panel never depends on a separate ImGui texture descriptor.
class FoliageWidget : public Widget {
public:
    using ChangedCallback = std::function<void()>;

    FoliageWidget(FoliageRenderer* renderer,
                  foliage::FoliageSettings* settings,
                  foliage::FoliageSystem* system = nullptr);

    void render() override;
    // Draws the controls without opening a window (for a parent panel tab).
    void renderContent();

    void setOnChanged(ChangedCallback callback) { onChanged_ = std::move(callback); }
    void setSystem(foliage::FoliageSystem* system) { system_ = system; }

private:
    void drawSettings();
    void drawAtlasPreview();
    void publishChanges(bool rebuildCards);

    FoliageRenderer* renderer_ = nullptr;
    foliage::FoliageSettings* settings_ = nullptr;
    foliage::FoliageSystem* system_ = nullptr;
    ChangedCallback onChanged_;
};
