#include "src/ui/widgets/ImpostorWidget.hpp"

#include <imgui.h>
#include <glm/glm.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "src/render/passes/tree/TreeImpostorRenderer.hpp"

ImpostorWidget::ImpostorWidget(std::shared_ptr<ImpostorService> svc)
    : Widget("Impostor Atlas Viewer", WidgetCategory::Rendering, u8"\uf06e"), impostorService(std::move(svc)) {}

void ImpostorWidget::setTreeImpostorRenderer(TreeImpostorRenderer* renderer) {
    treeImpostorRenderer = renderer;
    if (!treeImpostorRenderer) treeLayerId = -1;
}

void ImpostorWidget::setTreeLayerNameResolver(
        std::function<std::string(Layer::Id)> resolver) {
    treeLayerNameResolver = std::move(resolver);
}

std::string ImpostorWidget::treeLayerLabel(Layer::Id layer) const {
    if (treeLayerNameResolver) {
        std::string name = treeLayerNameResolver(layer);
        if (!name.empty()) return name;
    }
    if (treeImpostorRenderer) return treeImpostorRenderer->layerLabel(layer);
    return "Tree layer " + std::to_string(static_cast<int>(layer));
}

void ImpostorWidget::render() {
    if (!isVisible()) return;

    ImGui::Begin(displayTitle().c_str(), &open_);

    ImGui::TextWrapped("Captured impostors of the bladed grass tufts (3 blade "
                       "variants x 20 Fibonacci views). Tufts beyond Settings > "
                       "Impostor Distance render as these quads.");
    ImGui::Separator();

    renderGrassSection();
    renderTreeSection();

    ImGui::End();
}

void ImpostorWidget::renderGrassSection() {
    const bool srcReady = impostorService && impostorService->isReady();

    if (!srcReady) {
        ImGui::TextColored(ImVec4(1.0f, 0.5f, 0.0f, 1.0f),
                           "Capture bladed tufts first, then open this widget.");
        return;
    }

    // Blade variant selector
    {
        ImGui::Text("Variant:");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(140.0f);
        const char* names[] = { "Meadow (0)", "Lawn (1)", "Dry (2)" };
        const int   nameCount = 3;
        if (selectedBillboard >= nameCount) selectedBillboard = 0;
        ImGui::Combo("##BillboardSel", &selectedBillboard, names, nameCount);
    }

    ImGui::Spacing();

    // Scale
    ImGui::Text("Capture scale:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(120.0f);
    ImGui::DragFloat("##Scale", &captureScale, 0.5f, 1.0f, 200.0f, "%.1f");

    ImGui::Spacing();

    if (ImGui::Button("Capture Impostor Views (All Types)", ImVec2(-1, 0))) {
        impostorService->captureAll(captureScale);
    }

    if (!impostorService->isReady()) {
        ImGui::Spacing();
        ImGui::TextDisabled("No impostor data captured yet.");
        return;
    }

    // ── Preview mode ────────────────────────────────────────────────
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("Captured views (%u, Fibonacci sphere):", ImpostorCapture::NUM_VIEWS);
    ImGui::SameLine();
    const char* modeNames[] = { "Albedo", "Normal", "Depth" };
    ImGui::SetNextItemWidth(100.0f);
    ImGui::Combo("##PreviewMode", &previewMode, modeNames, 3);
    ImGui::Spacing();

    const float thumbSize = 48.0f;
    const int   columns   = 5;
    for (uint32_t i = 0; i < ImpostorCapture::NUM_VIEWS; ++i) {
        if (i % columns != 0) ImGui::SameLine();
        VkDescriptorSet ds = VK_NULL_HANDLE;
        if (previewMode == 0)
            ds = impostorService->getImGuiDescSet(static_cast<uint32_t>(selectedBillboard), i);
        else if (previewMode == 1)
            ds = impostorService->getImGuiNormalDescSet(static_cast<uint32_t>(selectedBillboard), i);
        else
            ds = impostorService->getImGuiDepthDescSet(static_cast<uint32_t>(selectedBillboard), i);
        if (ds != VK_NULL_HANDLE) {
            ImGui::PushID(static_cast<int>(i));
            ImGui::Image((ImTextureID)ds, ImVec2(thumbSize, thumbSize));
            if (ImGui::IsItemHovered()) {
                const glm::vec3& vd = impostorService->getViewDir(i);
                ImGui::SetTooltip("View %u\ndir=(%.2f, %.2f, %.2f)", i, vd.x, vd.y, vd.z);
            }
            ImGui::PopID();
        }
    }

    // ── Rotatable preview ────────────────────────────────────────────
    ImGui::Spacing();
    ImGui::Separator();
    const char* modeLabel = (previewMode == 0) ? "Albedo" : (previewMode == 1) ? "Normals" : "Depth";
    ImGui::Text("Preview  (drag to rotate)  [%s]:", modeLabel);
    ImGui::Spacing();

    const float cosP = std::cos(previewPitch);
    const glm::vec3 previewDir(cosP * std::sin(previewYaw),
                                std::sin(previewPitch),
                                cosP * std::cos(previewYaw));
    const uint32_t closestIdx = impostorService->closestView(glm::normalize(previewDir));

    VkDescriptorSet previewDs = VK_NULL_HANDLE;
    if (previewMode == 0)
        previewDs = impostorService->getImGuiDescSet(static_cast<uint32_t>(selectedBillboard), closestIdx);
    else if (previewMode == 1)
        previewDs = impostorService->getImGuiNormalDescSet(static_cast<uint32_t>(selectedBillboard), closestIdx);
    else
        previewDs = impostorService->getImGuiDepthDescSet(static_cast<uint32_t>(selectedBillboard), closestIdx);
    if (previewDs != VK_NULL_HANDLE) {
        const float previewSize = 256.0f;
        ImGui::Image((ImTextureID)previewDs, ImVec2(previewSize, previewSize));

        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            const ImVec2 delta = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left, 0.0f);
            ImGui::ResetMouseDragDelta(ImGuiMouseButton_Left);
            const float sensitivity = 0.005f;
            previewYaw   += delta.x * sensitivity;
            previewPitch -= delta.y * sensitivity;
            const float kMax = 1.5533f; // ~89°
            if (previewPitch >  kMax) previewPitch =  kMax;
            if (previewPitch < -kMax) previewPitch = -kMax;
        }

        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::Text("Closest view : %u",       closestIdx);
        ImGui::Text("Yaw          : %.1f deg", glm::degrees(previewYaw));
        ImGui::Text("Pitch        : %.1f deg", glm::degrees(previewPitch));
        {
            const glm::vec3& d = impostorService->getViewDir(closestIdx);
            ImGui::Text("Dir          : %.2f  %.2f  %.2f", d.x, d.y, d.z);
        }
        ImGui::EndGroup();
    }
}

void ImpostorWidget::renderTreeSection() {
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextUnformatted("Tree impostors");
    ImGui::TextDisabled("Read-only view of the procedural-tree atlases uploaded by "
                        "TreeImpostorRenderer.");

    if (!treeImpostorRenderer) {
        ImGui::TextWrapped("No tree impostor renderer connected. The integrator "
                           "can call ImpostorWidget::setTreeImpostorRenderer() "
                           "with SceneRenderer::treeImpostorRenderer; this widget "
                           "does not require MyApp.");
        return;
    }

    const std::vector<Layer::Id> layers = treeImpostorRenderer->treeLayers();
    if (layers.empty()) {
        ImGui::TextDisabled("No tree impostor atlas is uploaded yet.");
        return;
    }

    int current = -1;
    for (size_t i = 0; i < layers.size(); ++i) {
        if (layers[i] == treeLayerId) {
            current = static_cast<int>(i);
            break;
        }
    }
    if (current < 0) {
        current = 0;
        treeLayerId = layers[0];
        treeViewIndex = 0;
    }

    ImGui::SetNextItemWidth(240.0f);
    if (ImGui::BeginCombo("Layer", treeLayerLabel(treeLayerId).c_str())) {
        for (size_t i = 0; i < layers.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            const bool selected = layers[i] == treeLayerId;
            if (ImGui::Selectable(treeLayerLabel(layers[i]).c_str(), selected)) {
                treeLayerId = layers[i];
                treeViewIndex = 0;
            }
            if (selected) ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }

    if (!treeImpostorRenderer->hasTreeImpostor(treeLayerId)) {
        ImGui::TextDisabled("The selected layer has no uploaded atlas.");
        return;
    }

    VkDescriptorSet atlas = treeImpostorRenderer->getAtlasImGuiDescSet(treeLayerId);
    if (atlas == VK_NULL_HANDLE) {
        ImGui::TextDisabled("Atlas descriptor is not available.");
        return;
    }

    ImGui::Text("Atlas %ux%u  |  %u yaw x %u pitch views  |  up to %u mips  |  "
                "%.1f + %.2f MiB/layer",
                LayerImpostor::kAtlasWidth, LayerImpostor::kAtlasHeight,
                LayerImpostor::kAtlasColumns, LayerImpostor::kAtlasRows,
                LayerImpostor::kMipLevels,
                static_cast<double>(LayerImpostor::kMipChainBytes) /
                    (1024.0 * 1024.0),
                static_cast<double>(LayerImpostor::kNormalAtlasBytes) /
                    (1024.0 * 1024.0));
    ImGui::TextDisabled("Shading %ux%u: octahedral normal + leaf mask + AO.",
                        LayerImpostor::kNormalAtlasWidth,
                        LayerImpostor::kNormalAtlasHeight);

    // ── Wind (renderer-wide billboard sway) ────────────────────────────────
    {
        const glm::vec2 wind = treeImpostorRenderer->windDirection();
        float windXZ[2] = {wind.x, wind.y};
        float strength = treeImpostorRenderer->windStrength();
        ImGui::SetNextItemWidth(150.0f);
        bool changed = ImGui::DragFloat2("##TreeWindDir", windXZ, 0.01f, -1.0f, 1.0f,
                                         "%.2f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150.0f);
        changed |= ImGui::SliderFloat("##TreeWindStrength", &strength, 0.0f, 1.0f,
                                      "wind %.2f");
        if (changed) {
            treeImpostorRenderer->setWind(glm::vec2(windXZ[0], windXZ[1]), strength);
        }
        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Push-constant wind used by the billboard vertex "
                              "stage. The trunk base stays planted.");
        }
    }

    // ── Atlas grid: click a cell to inspect it ─────────────────────────────
    ImGui::Spacing();
    ImGui::Text("Baked views (click a cell):");
    constexpr int kGridColumns = 6;
    constexpr float kThumb = 40.0f;
    const int columns = static_cast<int>(LayerImpostor::kAtlasColumns);
    const int rows = static_cast<int>(LayerImpostor::kAtlasRows);
    const int viewCount = static_cast<int>(LayerImpostor::kViewCount);
    for (int view = 0; view < viewCount; ++view) {
        if (view % kGridColumns != 0) ImGui::SameLine();
        ImGui::PushID(view);
        const ImVec2 topLeft = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##AtlasCell", ImVec2(kThumb, kThumb));
        const bool hovered = ImGui::IsItemHovered();
        if (ImGui::IsItemClicked()) treeViewIndex = view;

        const int column = view % columns;
        const int row = view / columns;
        const float u0 = static_cast<float>(column) / static_cast<float>(columns);
        const float u1 = static_cast<float>(column + 1) / static_cast<float>(columns);
        const float v0 = static_cast<float>(row) / static_cast<float>(rows);
        const float v1 = static_cast<float>(row + 1) / static_cast<float>(rows);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(topLeft,
                            ImVec2(topLeft.x + kThumb, topLeft.y + kThumb),
                            IM_COL32(18, 18, 22, 255));
        draw->AddImageQuad((ImTextureID)atlas,
                           topLeft,
                           ImVec2(topLeft.x + kThumb, topLeft.y),
                           ImVec2(topLeft.x + kThumb, topLeft.y + kThumb),
                           ImVec2(topLeft.x, topLeft.y + kThumb),
                           ImVec2(u0, v0), ImVec2(u1, v0),
                           ImVec2(u1, v1), ImVec2(u0, v1),
                           IM_COL32_WHITE);

        if (view == treeViewIndex) {
            draw->AddRect(topLeft,
                          ImVec2(topLeft.x + kThumb, topLeft.y + kThumb),
                          IM_COL32(255, 200, 70, 255), 0.0f, 0, 2.0f);
        } else if (hovered) {
            draw->AddRect(topLeft,
                          ImVec2(topLeft.x + kThumb, topLeft.y + kThumb),
                          IM_COL32(230, 230, 230, 200), 0.0f, 0, 1.0f);
        }
        if (hovered) {
            ImGui::SetTooltip("View %d\ncolumn %d (yaw %d deg)\npitch row %d",
                              view, column, column * 360 / columns, row);
        }
        ImGui::PopID();
    }

    // ── Selected cell preview ──────────────────────────────────────────────
    ImGui::Spacing();
    treeViewIndex = std::clamp(treeViewIndex, 0, viewCount - 1);
    ImGui::SetNextItemWidth(220.0f);
    ImGui::SliderInt("View", &treeViewIndex, 0, viewCount - 1);
    ImGui::SetNextItemWidth(220.0f);
    ImGui::SliderFloat("Zoom", &treeZoom, 1.0f, 5.0f, "%.1fx");

    const int column = treeViewIndex % columns;
    const int row = treeViewIndex / columns;
    ImGui::Text("Selected: column %d (yaw %d deg), pitch row %d", column,
                column * 360 / columns, row);

    const float previewSize = std::clamp(160.0f * treeZoom, 120.0f, 640.0f);
    const ImVec2 previewPos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##TreeCellPreview",
                           ImVec2(previewSize, previewSize));
    if (ImGui::IsItemHovered()) {
        const float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f) {
            treeZoom = std::clamp(treeZoom * (1.0f + wheel * 0.15f), 1.0f, 5.0f);
        }
    }

    const float u0 = static_cast<float>(column) / static_cast<float>(columns);
    const float u1 = static_cast<float>(column + 1) / static_cast<float>(columns);
    const float v0 = static_cast<float>(row) / static_cast<float>(rows);
    const float v1 = static_cast<float>(row + 1) / static_cast<float>(rows);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(previewPos,
                        ImVec2(previewPos.x + previewSize,
                               previewPos.y + previewSize),
                        IM_COL32(18, 18, 22, 255));
    draw->AddImageQuad((ImTextureID)atlas,
                       previewPos,
                       ImVec2(previewPos.x + previewSize, previewPos.y),
                       ImVec2(previewPos.x + previewSize,
                              previewPos.y + previewSize),
                       ImVec2(previewPos.x, previewPos.y + previewSize),
                       ImVec2(u0, v0), ImVec2(u1, v0),
                       ImVec2(u1, v1), ImVec2(u0, v1),
                       IM_COL32_WHITE);
    draw->AddRect(previewPos,
                  ImVec2(previewPos.x + previewSize, previewPos.y + previewSize),
                  IM_COL32(90, 90, 100, 255));

    ImGui::TextDisabled("Albedo preview. The runtime cross-fades the two nearest "
                        "columns and pitch rows around this cell.");
}
