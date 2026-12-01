#pragma once

#include <functional>
#include <vector>

#include <glm/glm.hpp>

#include "Widget.hpp"
#include "tree/TreeGenerator.hpp"
#include "tree/TreeParameters.hpp"
#include "utils/TestShape.hpp"

// Editor for the procedural Generated Tree test shape. Parameter edits are
// accumulated in the widget and published through the apply callback, which
// snapshots them into the scene tab and asks SceneManager for an in-place
// rebuild. The rebuild itself is deferred/coalesced by SceneManager, so rapid
// slider edits can never overlap a content build.
//
// A small 2D skeleton preview is regenerated locally, so the tree shape
// responds as soon as an edit settles even while the (slower) octree restamp
// and tessellation are still running.
class TreeWidget : public Widget {
public:
    using ApplyCallback = std::function<void(const tree::TreeParameters&)>;
    using ShapeCallback = std::function<void(TestShape)>;

    TreeWidget(ApplyCallback onApply, ShapeCallback onSelectShape);

    void render() override;

    // Tab switch / content load finished: adopt that tab's snapshot.
    void setParams(const tree::TreeParameters& params);
    const tree::TreeParameters& params() const { return params_; }

    // Only drawn for Test tabs, and the preview controls are only meaningful
    // while TestShape::GeneratedTree is the active shape.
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

    void applyNow();
    void markDirty();
    void rebuildPreview();
    void renderPreview();

    ApplyCallback onApply_;
    ShapeCallback onSelectShape_;
    tree::TreeParameters params_;
    tree::TreeParameters previewParams_;
    tree::TreeGenerator::Stats stats_;
    std::vector<PreviewSegment> preview_;
    bool previewValid_ = false;

    bool sceneActive_ = false;
    bool treeActive_ = false;
    bool busy_ = false;
    bool live_ = true;
    bool dirty_ = false;
    double lastChangeTime_ = -1.0;
};
