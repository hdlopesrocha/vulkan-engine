#include "src/ui/widgets/LayersWidget.hpp"
#include "src/render/scene/SceneRenderer.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include <imgui.h>
#include <cmath>
#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

LayersWidget::LayersWidget(Scene* scene, SceneRenderer* renderer,
                         std::function<void()> onLayersChanged,
                         std::function<void(Layer::Id)> onLayerRepopulate)
    : Widget("Scene Layers", WidgetCategory::Scene, u8"\uf0c9"), scene_(scene), renderer_(renderer),
      onLayersChanged_(std::move(onLayersChanged)),
      onLayerRepopulate_(std::move(onLayerRepopulate)) {}

void LayersWidget::render() {
    if (!scene_) return;
    WindowGuard wg(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;

    const size_t n = scene_->layerCount();
    const size_t globalCount = scene_->globalLayerCount();
    size_t sceneLayerCount = 0;
    for (size_t i = 0; i < n; ++i) {
        const Layer* layer = scene_->layerAt(i);
        if (layer && !layer->isGlobal()) ++sceneLayerCount;
    }
    ImGui::Text("Scene layers: %zu", sceneLayerCount);
    if (globalCount > 0) {
        ImGui::SameLine();
        ImGui::TextDisabled("(+%zu global, shared)", globalCount);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Each layer is an independent octree. The renderer column decides which GPU pipeline "
        "its chunks publish into (Solid = opaque, Water = transparent). Global layers are "
        "generated once at startup and shared by every scene tab.");

    // Header
    ImGui::Separator();
    ImGui::Columns(7, "layers_cols", false);
    ImGui::TextDisabled("#"); ImGui::NextColumn();
    ImGui::TextDisabled("Render"); ImGui::NextColumn();
    ImGui::TextDisabled("Name"); ImGui::NextColumn();
    ImGui::TextDisabled("SDF Hue"); ImGui::NextColumn();
    ImGui::TextDisabled("Renderer"); ImGui::NextColumn();
    ImGui::TextDisabled("Impostor"); ImGui::NextColumn();
    ImGui::TextDisabled("Chunks"); ImGui::NextColumn();
    ImGui::Separator();

    static const char* kRendererNames[] = { "Solid", "Water", "Video" };
    for (size_t i = 0; i < n; ++i) {
        Layer* layer = scene_->layerAt(i);
        if (!layer) continue;
        if (layer->isGlobal()) continue; // rendered in the global section below
        const Layer::Id layerId = layer->id();
        ImGui::PushID(static_cast<int>(i));
        ImGui::Text("%zu", i); ImGui::NextColumn();

        // Render gate: chunk-meshed layers free/repopulate their GPU slots.
        // Impostor-backed layers (Lisbon landmarks, optional per-scene tree
        // layers) are raymarched and carry no chunk collectors: only the gate
        // changes and the host decides between real, hand-off and full
        // impostor on the next frame.
        const bool impostorBacked = layer->impostor() != nullptr;
        bool renderEnabled = layer->enabled();
        if (ImGui::Checkbox("##en", &renderEnabled)) {
            if (impostorBacked) {
                layer->setEnabled(renderEnabled);
                if (onLayerRepopulate_) onLayerRepopulate_(layerId);
            } else if (!renderEnabled) {
                // Hiding is immediate (slots freed).
                if (renderer_) renderer_->removeAllLayerMeshes(layerId);
                layer->setEnabled(false);
            } else {
                layer->setEnabled(true);
                // Re-queue the layer's chunks so it renders again without a
                // manual Generate Map.
                if (onLayerRepopulate_) onLayerRepopulate_(layerId);
            }
        }
        ImGuiHelpers::SetTooltipIfHovered(
            "Render: draw the real layer. On an impostor-backed layer, Render "
            "off with Impostor on shows the billboards at every distance.");
        ImGui::NextColumn();

        std::string name = layer->name();
        char buf[64];
        snprintf(buf, sizeof(buf), "%s", name.c_str());
        if (ImGui::InputText("##name", buf, sizeof(buf))) {
            layer->setName(buf);
        }
        ImGui::NextColumn();

        // Same stable golden-ratio hue the octree SDF raymarch debug view
        // derives from Layer::Id, so the per-layer colours in that view can
        // be matched back to this list without a separate legend.
        {
            const float hue = fmodf(static_cast<float>(layerId) * 0.618033988749895f, 1.0f);
            float r = 0.0f, g = 0.0f, b = 0.0f;
            ImGui::ColorConvertHSVtoRGB(hue, 0.68f, 0.95f, r, g, b);
            ImGui::ColorButton("##sdfhue", ImVec4(r, g, b, 1.0f),
                               ImGuiColorEditFlags_NoTooltip |
                               ImGuiColorEditFlags_NoPicker |
                               ImGuiColorEditFlags_NoDragDrop,
                               ImVec2(16.0f, 16.0f));
            ImGuiHelpers::SetTooltipIfHovered(
                "Hue this layer uses in the 'Octree SDF Raymarch (per layer)' debug view.");
        }
        ImGui::NextColumn();

        int cur = static_cast<int>(layer->renderer());
        if (cur < 0 || cur > 2) cur = 0;
        if (ImGui::Combo("##renderer", &cur, kRendererNames, 3)) {
            const auto next = static_cast<LayerRendererType>(cur);
            // Free the layer's slots from the OLD pool before remapping so
            // nothing renders twice, then re-queue into the new pool.
            if (renderer_) renderer_->removeAllLayerMeshes(layerId);
            layer->setRenderer(next);
            if (onLayerRepopulate_) onLayerRepopulate_(layerId);
        }
        ImGui::NextColumn();

        // Impostor: a loader can attach a baked far-distance asset to any
        // layer (the Main scene's hidden Trees layer does). The checkbox gates
        // only the billboard draw; the layer's real geometry is unaffected.
        {
            const std::shared_ptr<const LayerImpostor> impostor = layer->impostor();
            if (impostor && !impostor->instances.empty()) {
                bool impEnabled = layer->impostorEnabled();
                if (ImGui::Checkbox("##imp", &impEnabled)) {
                    layer->setImpostorEnabled(impEnabled);
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("Draw the baked impostor billboards for "
                                      "this layer (%zu instances). With Render "
                                      "on this is the far hand-off; with Render "
                                      "off it covers every distance.",
                                      impostor->instances.size());
                }
                ImGui::SameLine();
                ImGui::TextDisabled("%zu", impostor->instances.size());
            } else {
                ImGui::TextDisabled("-");
            }
        }
        ImGui::NextColumn();

        const size_t chunks = renderer_ ? renderer_->getLayerModelCount(layerId) : 0;
        ImGui::Text("%zu", chunks);
        ImGui::NextColumn();
        ImGui::PopID();
    }
    ImGui::Columns(1);
    ImGui::Separator();

    renderGlobalLayers();

    ImGui::TextWrapped(
        "Render and Impostor are independent gates. Non-impostor layers use "
        "Render only: disabling frees their GPU meshes immediately; re-enabling "
        "or switching renderers repopulates them automatically (progressively). "
        "Impostor-backed layers use both: Render on + Impostor off keeps the "
        "real geometry at every distance, Render off + Impostor on keeps the "
        "billboards at every distance, and both on use the automatic near/far "
        "hand-off. Removing drops the LAST layer only, keeping earlier indices "
        "stable. Global layers cannot be renamed, removed or switched renderer.");
    ImGui::Spacing();

    if (!allowStructureEdit_) {
        ImGui::TextDisabled("Add/remove disabled in remote mode (server owns the layers).");
        return;
    }
    // Add layer row
    char addBuf[64];
    snprintf(addBuf, sizeof(addBuf), "%s", newLayerName_.c_str());
    ImGui::InputTextWithHint("##newname", "New layer name", addBuf, sizeof(addBuf));
    newLayerName_ = addBuf;
    ImGui::SameLine();
    if (ImGui::Button("+ Add Layer")) {
        std::string nm = newLayerName_.empty()
            ? ("Layer " + std::to_string(n)) : newLayerName_;
        Layer* added = scene_->addLayer(nm, LayerRendererType::Solid);
        newLayerName_.clear();
        if (renderer_ && added) renderer_->ensureLayerStates(static_cast<size_t>(added->id()) + 1);
        if (onLayersChanged_) onLayersChanged_();
    }
    ImGui::SameLine();
    Layer* removable = nullptr;
    for (size_t i = n; i > 0; --i) {
        Layer* candidate = scene_->layerAt(i - 1);
        if (candidate && !candidate->isGlobal()) {
            removable = candidate;
            break;
        }
    }
    const bool canRemove = removable != nullptr;
    if (!canRemove) ImGui::BeginDisabled();
    if (ImGui::Button("- Remove Last")) {
        if (removable) {
            const Layer::Id lastId = removable->id();
            if (renderer_) renderer_->removeAllLayerMeshes(lastId);
            scene_->removeLayer(*removable);
            if (onLayersChanged_) onLayersChanged_();
        }
    }
    if (!canRemove) ImGui::EndDisabled();
}

void LayersWidget::renderGlobalLayers() {
    const size_t count = scene_->globalLayerCount();
    if (count == 0) return;

    ImGui::SeparatorText("Global layers (shared)");
    ImGui::TextDisabled(
        "Generated once during startup and shared by every scene tab. Render "
        "shows the real SDF; Impostor shows the billboards. Both on uses the "
        "near/far hand-off, Render off + Impostor on covers every distance.");

    int lastFamily = -1;
    for (size_t i = 0; i < count; ++i) {
        Layer* layer = scene_->globalLayerAt(i);
        if (!layer) continue;
        const Layer::Id layerId = layer->id();
        const int family = isTreeLayer(layerId)
            ? static_cast<int>(treeFamilyOfLayer(layerId)) : -1;
        if (family != lastFamily) {
            lastFamily = family;
            ImGui::Spacing();
            ImGui::TextUnformatted(
                family >= 0
                    ? treebiome::familyName(static_cast<treebiome::Family>(family))
                    : "Shared");
        }

        ImGui::PushID(static_cast<int>(1000 + i));
        ImGui::Indent();

        bool renderEnabled = layer->enabled();
        if (ImGui::Checkbox("Render##globalen", &renderEnabled)) {
            // Global layers are raymarched: only the gate changes, the host
            // rebuilds the raymarch table and refreshes the billboard assets.
            layer->setEnabled(renderEnabled);
            if (onGlobalLayerChanged_) onGlobalLayerChanged_(layerId);
        }
        ImGuiHelpers::SetTooltipIfHovered(
            "Render: draw the real SDF for this shared layer. With Impostor "
            "off this is the full-real view; with both on the near/far "
            "hand-off applies.");
        ImGui::SameLine();

        const std::shared_ptr<const LayerImpostor> impostor = layer->impostor();
        const bool hasImpostor = impostor && !impostor->instances.empty();
        if (!hasImpostor) ImGui::BeginDisabled();
        bool impEnabled = layer->impostorEnabled();
        if (ImGui::Checkbox("Impostor##globalimp", &impEnabled)) {
            layer->setImpostorEnabled(impEnabled);
            if (onGlobalLayerChanged_) onGlobalLayerChanged_(layerId);
        }
        if (!hasImpostor) ImGui::EndDisabled();
        ImGui::SameLine();

        ImGui::TextUnformatted(layer->name().c_str());
        ImGui::SameLine();
        const std::shared_ptr<const LayerFoliage> foliage = layer->foliage();
        const size_t sharedCards =
            foliage && foliage->cards ? foliage->cards->size() : 0u;
        const size_t renderedCards =
            sharedCards * (foliage ? foliage->transforms.size() : 0u);
        ImGui::TextDisabled("| %zu billboards, %zu cards (%zu shared x %zu)",
                            impostor ? impostor->instances.size() : 0u,
                            renderedCards, sharedCards,
                            foliage ? foliage->transforms.size() : 0u);

        ImGui::Unindent();
        ImGui::PopID();
    }
}
