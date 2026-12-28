#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "src/ui/widgets/Widget.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"

// Open World-only terrain generation panel. Owns a local draft of the active
// tab's OpenWorldTerrainSettings; the algorithm selector is visible to the user
// only when MyApp marks the active scene type as kOpenWorldType. Applying
// snapshots the draft through the callback, which schedules the existing
// deferred SceneManager rebuild (never constructs terrain during rendering).
class OpenWorldTerrainWidget : public Widget {
public:
    using ApplyCallback =
        std::function<bool(const OpenWorldTerrainSettings&)>;

    explicit OpenWorldTerrainWidget(ApplyCallback onApply = {});

    void render() override;

    void setSceneActive(bool active) { sceneActive_ = active; }
    bool sceneActive() const { return sceneActive_; }
    void setBusy(bool busy) { busy_ = busy; }
    void setStatus(const std::string& status) { status_ = status; }

    // Loads the tab's applied settings, resetting the local draft and dirty
    // state (tab switch / reload / initial activation).
    void loadApplied(const OpenWorldTerrainSettings& applied);

    const OpenWorldTerrainSettings& draft() const { return draft_; }
    const OpenWorldTerrainSettings& applied() const { return applied_; }
    bool dirty() const { return dirty_; }

    // Read-only environmental field built by the active Open World scene, if
    // enabled. Used for the compact diagnostic readout; never mutated by UI.
    void setEnvironmentField(
        std::shared_ptr<const EnvironmentalField> field) {
        if (environmentField_.get() != field.get()) {
            environmentField_ = std::move(field);
            geologicalDebugMapDirty_ = true;
        }
    }
    const std::shared_ptr<const EnvironmentalField>& environmentField() const {
        return environmentField_;
    }

private:
    void drawClassicFbmControls(bool& changed);
    void drawFibonacciControls(bool& changed);
    void drawGeologicalFormationControls(bool& changed);
    void drawEnvironmentFieldControls(bool& changed);
    void refreshGeologicalDebugMap();

    ApplyCallback onApply_;
    OpenWorldTerrainSettings draft_;
    OpenWorldTerrainSettings applied_;
    std::shared_ptr<const EnvironmentalField> environmentField_;
    float debugSampleXZ_[2] = {0.0f, 0.0f};
    int geologicalDebugChannel_ = 0;
    int geologicalDebugResolution_ = 48;
    std::vector<std::uint32_t> geologicalDebugMap_;
    const EnvironmentalField* geologicalDebugField_ = nullptr;
    int geologicalDebugChannelLast_ = -1;
    bool geologicalDebugMapDirty_ = true;
    bool sceneActive_ = false;
    bool busy_ = false;
    bool dirty_ = false;
    std::string status_ =
        "Classic fBM is the default Open World terrain. Press Apply / Regenerate "
        "Terrain after changing the algorithm or parameters.";
};
