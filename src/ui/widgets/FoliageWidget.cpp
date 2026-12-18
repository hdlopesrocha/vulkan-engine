#include "src/ui/widgets/FoliageWidget.hpp"

#include <algorithm>
#include <cstdint>

#include <imgui.h>

#include "src/core/settings/FoliageLeafType.hpp"
#include "src/world/trees/foliage/FoliageSystem.hpp"
#include "src/render/passes/foliage/FoliageRenderer.hpp"
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

namespace {

const char* const kLeafTypeItems[] = {
    "Family default",
    "Cork leaf spray (left)",
    "Cork leaf spray (right)",
    "Eucalyptus leaf spray (left)",
    "Eucalyptus leaf spray (right)",
    "Pine leaf spray (left)",
    "Pine leaf spray (right)",
};

} // namespace

FoliageWidget::FoliageWidget(FoliageRenderer* renderer,
                             foliage::FoliageSettings* settings,
                             foliage::FoliageSystem* system)
    : Widget("Tree Foliage Settings", WidgetCategory::World, u8"\uf4d8"),
      renderer_(renderer),
      settings_(settings),
      system_(system) {
    open_ = false;
}

void FoliageWidget::render() {
    WindowGuard guard(displayTitle().c_str(), &open_);
    if (!guard.visible()) return;
    renderContent();
}

void FoliageWidget::renderContent() {
    if (!settings_) {
        ImGui::TextDisabled("No foliage settings are attached.");
        return;
    }

    ImGui::TextWrapped(
        "Instanced leaf cards around the generated tree's foliage clusters. "
        "The atlas has three cork, eucalyptus and pine leaf pairs. Cards are "
        "two-sided alpha cutouts and share the solid depth buffer.");
    ImGui::Spacing();

    const uint32_t instances =
        system_ ? static_cast<uint32_t>(system_->instanceCount())
                : (renderer_ ? renderer_->instanceCount() : 0u);
    ImGui::Text("leaf cards: %u", instances);
    ImGui::Spacing();

    drawSettings();
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    drawAtlasPreview();

    ImGui::Spacing();
    if (ImGui::Button("Reset Foliage Defaults")) {
        *settings_ = foliage::FoliageSettings{};
        publishChanges(true);
    }
}

void FoliageWidget::drawSettings() {
    bool changed = false;
    bool rebuildCards = false;

    if (ImGui::CollapsingHeader("Cards", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGuiComponents::CheckboxField(
                "Enable foliage", &settings_->enabled,
                "Master switch for both the CPU card build and the GPU draw.")) {
            changed = true;
            rebuildCards = true;
        }
        if (ImGuiComponents::SliderFloatField(
                "Density", &settings_->density, 0.0f, 1.0f, "%.2f",
                "Fraction of the tree's foliage clusters that receive cards.")) {
            changed = true;
            rebuildCards = true;
        }
        if (ImGuiComponents::SliderFloatField(
                "Size", &settings_->size, 0.05f, 4.0f, "%.2f",
                "Card size relative to the cluster extents.")) {
            changed = true;
            rebuildCards = true;
        }
        if (ImGuiComponents::SliderFloatField(
                "Size jitter", &settings_->sizeJitter, 0.0f, 0.9f, "%.2f",
                "Per-card size variation (+/- fraction).")) {
            changed = true;
            rebuildCards = true;
        }
        if (ImGuiComponents::SliderIntField(
                "Cards / cluster", &settings_->cardsPerCluster, 1, 32, "%d",
                "Leaf cards emitted around each foliage cluster.")) {
            changed = true;
            rebuildCards = true;
        }

        ImGuiComponents::FieldLabel(
            "Leaf type", "Family default follows the tree family; an explicit "
                         "cell pins one atlas leaf pair for every tree.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        int leafSelection = std::clamp(settings_->leafTypeOverride + 1, 0,
                                       IM_ARRAYSIZE(kLeafTypeItems) - 1);
        if (ImGui::Combo("##FoliageLeafType", &leafSelection, kLeafTypeItems,
                         IM_ARRAYSIZE(kLeafTypeItems))) {
            settings_->leafTypeOverride = leafSelection - 1;
            changed = true;
            rebuildCards = true;
        }
    }

    if (ImGui::CollapsingHeader("Wind", ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderFloatField(
            "Wind strength", &settings_->windStrength, 0.0f, 2.0f, "%.2f",
            "Multiplier for the ambient wind strength supplied by update() "
            "each frame.");
        changed |= ImGuiComponents::SliderFloatField(
            "Flutter amplitude", &settings_->flutterAmplitude, 0.0f, 1.0f,
            "%.2f", "Corner displacement as a fraction of the card size.");
        changed |= ImGuiComponents::SliderFloatField(
            "Flutter frequency", &settings_->flutterFrequency, 0.0f, 12.0f,
            "%.1f", "Flutter oscillation rate (radians per second scale).");
        changed |= ImGuiComponents::SliderFloatField(
            "Branch sway", &settings_->branchSway, 0.0f, 1.0f, "%.2f",
            "Height-based card sway as a fraction of card size. The SDF branch "
            "geometry stays static; this moves the leaf cards around it.");
        changed |= ImGuiComponents::SliderFloatField(
            "Cull distance", &settings_->cullDistance, 0.0f, 8000.0f, "%.0f m",
            "Cards fade out and disappear at this camera distance (0 = never). "
            "The impostor hand-off distance is used when it is nearer.");
        changed |= ImGuiComponents::SliderFloatField(
            "Alpha cutoff", &settings_->alphaCutoff, 0.05f, 0.95f, "%.2f",
            "Texels below this alpha are discarded.");
    }

    if (ImGui::CollapsingHeader("Tint")) {
        if (ImGuiComponents::ColorEdit3Field(
                "Leaf tint", &settings_->tint.x,
                "Multiplies the atlas albedo before the shared weather tint.")) {
            changed = true;
            rebuildCards = true;
        }
    }

    if (changed) publishChanges(rebuildCards);
}

void FoliageWidget::drawAtlasPreview() {
    if (!renderer_ || renderer_->atlasPreviewWidth() == 0 ||
        renderer_->atlasPreviewHeight() == 0) {
        ImGui::TextDisabled("Atlas preview unavailable (renderer not initialized).");
        return;
    }

    ImGui::TextUnformatted("Leaf atlas (cells 0-5)");
    ImGuiHelpers::SetTooltipIfHovered(
        "2048x1024 source atlas, 4x2 cells of 512 px. The renderer uploads the "
        "six populated cells as separate mipmapped array layers.");

    const uint32_t previewWidth = renderer_->atlasPreviewWidth();
    const uint32_t previewHeight = renderer_->atlasPreviewHeight();
    const uint32_t cellWidth = previewWidth / foliage::kAtlasColumns;
    const uint32_t cellHeight = previewHeight / foliage::kAtlasRows;
    if (cellWidth == 0 || cellHeight == 0) {
        ImGui::TextDisabled("Atlas preview is too small.");
        return;
    }

    constexpr float kThumb = 70.0f;
    constexpr int kBlocks = 12;
    constexpr float kGap = 10.0f;
    constexpr float kLabel = 18.0f;
    const int columns = 3;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 start = ImGui::GetCursorScreenPos();

    for (int cell = 0; cell < foliage::kLeafTypeCount; ++cell) {
        const int atlasColumn = cell % foliage::kAtlasColumns;
        const int atlasRow = cell / foliage::kAtlasColumns;
        const int displayColumn = cell % columns;
        const int displayRow = cell / columns;
        const ImVec2 origin(start.x + displayColumn * (kThumb + kGap),
                            start.y + displayRow * (kThumb + kLabel + kGap));

        const float blockWidth = kThumb / static_cast<float>(kBlocks);
        const float blockHeight = kThumb / static_cast<float>(kBlocks);
        for (int blockY = 0; blockY < kBlocks; ++blockY) {
            for (int blockX = 0; blockX < kBlocks; ++blockX) {
                const uint32_t sourceX =
                    static_cast<uint32_t>(atlasColumn * cellWidth +
                                          blockX * static_cast<int>(cellWidth) /
                                              kBlocks);
                const uint32_t sourceY =
                    static_cast<uint32_t>(atlasRow * cellHeight +
                                          blockY * static_cast<int>(cellHeight) /
                                              kBlocks);
                const glm::u8vec4 texel =
                    renderer_->atlasPreviewPixel(sourceX, sourceY);
                const ImU32 color =
                    IM_COL32(texel.r, texel.g, texel.b, texel.a);
                const ImVec2 minimum(origin.x + blockX * blockWidth,
                                     origin.y + blockY * blockHeight);
                const ImVec2 maximum(minimum.x + blockWidth + 0.5f,
                                     minimum.y + blockHeight + 0.5f);
                drawList->AddRectFilled(minimum, maximum, color);
            }
        }
        drawList->AddRect(origin, ImVec2(origin.x + kThumb, origin.y + kThumb),
                          IM_COL32(120, 130, 150, 255));
        drawList->AddText(ImVec2(origin.x, origin.y + kThumb + 2.0f),
                          IM_COL32(210, 220, 235, 255),
                          foliage::leafTypeName(static_cast<foliage::LeafType>(cell)));
    }

    const int rows = (foliage::kLeafTypeCount + columns - 1) / columns;
    ImGui::Dummy(ImVec2(columns * (kThumb + kGap),
                        rows * (kThumb + kLabel + kGap)));
}

void FoliageWidget::publishChanges(bool rebuildCards) {
    if (renderer_ && settings_) renderer_->setSettings(*settings_);
    // Wind/draw-only edits do not require a new CPU card vector; builder
    // settings (and the per-instance tint) do.
    if (rebuildCards && onChanged_) onChanged_();
}
