#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/render/passes/vegetation/ImpostorService.hpp"
#include "src/world/layers/Layer.hpp"

#include <functional>
#include <memory>
#include <string>

class VegetationRenderer;
class TreeImpostorRenderer;

// Dedicated widget for capturing and inspecting Fibonacci-sphere impostor views
// of bladed grass tufts, plus a read-only browser for the procedural-tree
// impostor atlases owned by TreeImpostorRenderer.
//
// Usage:
//   1. Construct with the shared ImpostorService.
//   2. Optionally attach the scene's TreeImpostorRenderer (not owned) and a
//      layer-name resolver. Without the renderer the grass section still
//      works and the tree section explains how to wire it.
//   3. Call render() for the UI.
class ImpostorWidget : public Widget {
public:
    ImpostorWidget(std::shared_ptr<ImpostorService> impostorService);

    void setVegetationRenderer(VegetationRenderer* renderer)
        { impostorService->setVegetationRenderer(renderer); }

    // Read-only tree impostor preview. `renderer` is not owned; pass nullptr
    // to detach. MyApp should call this once the scene renderer exists.
    void setTreeImpostorRenderer(TreeImpostorRenderer* renderer);
    // Optional display names for tree layer ids. When unset, the renderer's
    // own layer-name resolver (or "Tree layer <id>") is used.
    void setTreeLayerNameResolver(std::function<std::string(Layer::Id)> resolver);

    void render() override;

private:
    void renderGrassSection();
    void renderTreeSection();
    std::string treeLayerLabel(Layer::Id layer) const;

    std::shared_ptr<ImpostorService> impostorService;

    // ── Grass capture state ─────────────────────────────────────────────────
    // Active selection in the combo box.
    int  selectedBillboard  = 0;

    // Scale used for the capture
    float captureScale      = 10.0f;

    // Preview orbit state
    float previewYaw        = 0.0f;
    float previewPitch      = 0.3f;
    int   previewMode       = 0; // 0=albedo, 1=normal, 2=depth

    // ── Tree impostor inspection state ──────────────────────────────────────
    TreeImpostorRenderer* treeImpostorRenderer = nullptr;
    std::function<std::string(Layer::Id)> treeLayerNameResolver;
    Layer::Id treeLayerId = -1;
    int   treeViewIndex   = 0;   // 0 .. kViewCount-1, row-major
    float treeZoom        = 2.0f;
};
