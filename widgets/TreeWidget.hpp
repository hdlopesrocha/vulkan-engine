#pragma once

#include <functional>
#include <vector>

#include <glm/glm.hpp>

#include "Widget.hpp"
#include "models/tree/FoliageShape.hpp"
#include "models/tree/TreeGenerator.hpp"
#include "models/tree/TreeParameters.hpp"
#include "models/tree/TreePresets.hpp"
#include "utils/TestShape.hpp"

// Editor for the procedural Generated Tree test shape. Parameter edits are
// accumulated in the widget and published through the apply callback, which
// snapshots them into the scene tab and asks SceneManager for an in-place
// rebuild. The rebuild itself is deferred/coalesced by SceneManager, so rapid
// slider edits can never overlap a content build.
//
// A small 2D skeleton + foliage preview is regenerated locally, so the tree
// responds as soon as an edit settles even while the (slower) octree restamp
// and tessellation are still running. Light-emission edits are geometry-neutral
// (see TreeParameters::sameGeometry): they update live without rebuilding the
// skeleton preview or restamping the octree.
class TreeWidget : public Widget {
public:
    using ApplyCallback = std::function<void(const tree::TreeParameters&)>;
    using ShapeCallback = std::function<void(TestShape)>;
    using PresetCallback = std::function<void(tree::TreePreset)>;

    TreeWidget(ApplyCallback onApply, ShapeCallback onSelectShape,
               PresetCallback onPresetSelected);

    void render() override;

    // Tab switch / content load finished: adopt that tab's snapshot.
    void setParams(const tree::TreeParameters& params);
    const tree::TreeParameters& params() const { return params_; }

    // Defaults used by the Reset button (the active TestShape's preset).
    void setDefaults(const tree::TreeParameters& defaults) { defaults_ = defaults; }
    void setPreset(tree::TreePreset preset) {
        preset_ = preset == tree::TreePreset::Count ? tree::TreePreset::Generic
                                                    : preset;
    }

    // Only drawn for Test tabs, and the preview controls are only meaningful
    // while a tree TestShape is active.
    void setSceneActive(bool active) { sceneActive_ = active; }
    void setTreeActive(bool active) { treeActive_ = active; }
    void setBusy(bool busy) { busy_ = busy; }

private:
    struct PreviewSegment {
        glm::vec2 a{0.0f};
        glm::vec2 b{0.0f};
        float r1 = 0.0f;
        int depth = 0;
    };
    struct PreviewLeaf {
        glm::vec2 center{0.0f};
        glm::vec2 axis{1.0f, 0.0f}; // long axis in the X/Y preview plane
        float halfLong = 0.0f;
        float halfShort = 0.0f;
        glm::vec3 color{0.0f};
        tree::FoliageShape shape = tree::FoliageShape::Round;
    };

    void applyNow();
    void markDirty();
    void rebuildPreview();
    void renderPreview();
    void drawTaperControls(bool& changed);
    void drawFoliageControls(bool& changed);

    ApplyCallback onApply_;
    ShapeCallback onSelectShape_;
    PresetCallback onPresetSelected_;
    tree::TreeParameters params_;
    tree::TreeParameters previewParams_;
    tree::TreeParameters defaults_;
    tree::TreeGenerator::Stats stats_;
    std::vector<PreviewSegment> preview_;
    std::vector<PreviewLeaf> previewFoliage_;
    bool previewValid_ = false;

    tree::TreePreset preset_ = tree::TreePreset::Generic;
    bool sceneActive_ = false;
    bool treeActive_ = false;
    bool busy_ = false;
    bool live_ = true;
    bool dirty_ = false;
    double lastChangeTime_ = -1.0;
};
