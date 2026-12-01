#include "TreeWidget.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <random>
#include <utility>

#include "components/ColumnLayout.hpp"
#include "components/ImGuiHelpers.hpp"

namespace {
// Wait for the user to stop moving a slider before rebuilding: a rebuild
// restamps the whole skeleton and tessellates it, so per-frame requests would
// only churn the queue.
constexpr double kLiveDebounceSeconds = 0.18;

} // namespace

TreeWidget::TreeWidget(ApplyCallback onApply, ShapeCallback onSelectShape,
                       PresetCallback onPresetSelected)
    : Widget("Generated Tree", u8"\uf1bb"),
      onApply_(std::move(onApply)),
      onSelectShape_(std::move(onSelectShape)),
      onPresetSelected_(std::move(onPresetSelected)) {
    isOpen = false;
}

void TreeWidget::setParams(const tree::TreeParameters& params) {
    const bool same = previewValid_ && params == previewParams_;
    params_ = params;
    dirty_ = false;
    lastChangeTime_ = -1.0;
    // Regenerated lazily when the preview section is actually drawn: tab
    // switches and non-Test content loads must not spend CPU on a hidden tree.
    if (!same) previewValid_ = false;
}

void TreeWidget::markDirty() {
    dirty_ = true;
    lastChangeTime_ = ImGui::GetTime();
}

void TreeWidget::applyNow() {
    dirty_ = false;
    rebuildPreview();
    if (onApply_) onApply_(params_);
}

void TreeWidget::rebuildPreview() {
    // The preview only needs the skeleton; generating it directly (rather
    // than waiting for the octree stamp) is a few tens of milliseconds and
    // makes the widget respond while the scene is still rebuilding.
    if (previewValid_ && params_ == previewParams_) return;

    tree::TreeGenerator generator;
    generator.params = params_;
    stats_ = generator.generate();
    previewParams_ = params_;

    const auto& nodes = generator.nodes;
    preview_.clear();
    preview_.reserve(nodes.size());
    for (size_t i = 1; i < nodes.size(); ++i) {
        const tree::TreeNode& child = nodes[i];
        if (child.parent < 0) continue;
        const tree::TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
        preview_.push_back({glm::vec2(parent.position.x, parent.position.y),
                            glm::vec2(child.position.x, child.position.y),
                            parent.radius, child.depth});
    }

    previewFoliage_.clear();
    previewFoliage_.reserve(generator.foliage.size());
    const tree::FoliageParameters& f = params_.foliage;
    for (const tree::FoliageCluster& c : generator.foliage) {
        const float ex = std::abs(c.axisX.x) * c.halfX +
                         std::abs(c.axisY.x) * c.halfY +
                         std::abs(c.axisZ.x) * c.halfZ;
        const float ey = std::abs(c.axisX.y) * c.halfX +
                         std::abs(c.axisY.y) * c.halfY +
                         std::abs(c.axisZ.y) * c.halfZ;
        const float blend = glm::clamp(
            0.5f + (c.tint - 0.5f) * f.colorVariation, 0.0f, 1.0f);
        previewFoliage_.push_back({
            glm::vec2(c.center.x, c.center.y),
            std::max(ex, ey),
            glm::mix(f.primaryColor, f.secondaryColor, blend)});
    }
    previewValid_ = true;
}

void TreeWidget::renderPreview() {
    if (!previewValid_) rebuildPreview();

    const float width = std::clamp(ImGui::GetContentRegionAvail().x, 160.0f, 384.0f);
    constexpr float height = 240.0f;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##treeSkeleton", ImVec2(width, height));

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 lo = origin;
    const ImVec2 hi(origin.x + width, origin.y + height);
    draw->AddRectFilled(lo, hi, IM_COL32(16, 18, 22, 255), 4.0f);
    draw->AddRect(lo, hi, IM_COL32(70, 74, 82, 255), 4.0f);

    // Fit the X/Y projection into the canvas, keeping the root on the bottom
    // edge and the tree horizontally centered.
    float minX = 0.0f, maxX = 0.0f, maxY = 0.0f;
    for (const PreviewSegment& seg : preview_) {
        minX = std::min({minX, seg.a.x, seg.b.x});
        maxX = std::max({maxX, seg.a.x, seg.b.x});
        maxY = std::max({maxY, seg.a.y, seg.b.y});
    }
    for (const PreviewLeaf& leaf : previewFoliage_) {
        minX = std::min(minX, leaf.center.x - leaf.radius);
        maxX = std::max(maxX, leaf.center.x + leaf.radius);
        maxY = std::max(maxY, leaf.center.y + leaf.radius);
    }
    constexpr float pad = 14.0f;
    const float spanX = std::max(maxX - minX, 1e-3f);
    const float spanY = std::max(maxY, 1e-3f);
    const float scale = std::min((width - 2.0f * pad) / spanX,
                                 (height - 2.0f * pad) / spanY);
    const float offsetX = lo.x + width * 0.5f -
                          (minX + maxX) * 0.5f * scale;
    const float offsetY = hi.y - pad;
    auto toScreen = [&](const glm::vec2& p) {
        return ImVec2(offsetX + p.x * scale, offsetY - p.y * scale);
    };

    // Foliage first (translucent), then the branch skeleton on top.
    for (const PreviewLeaf& leaf : previewFoliage_) {
        const ImVec2 c = toScreen(leaf.center);
        const ImU32 color = ImGui::GetColorU32(
            ImVec4(leaf.color.r, leaf.color.g, leaf.color.b, 0.42f));
        draw->AddCircleFilled(c, std::max(leaf.radius * scale, 1.5f), color);
    }

    const ImVec2 groundL = toScreen(glm::vec2(minX, 0.0f));
    const ImVec2 groundR = toScreen(glm::vec2(maxX, 0.0f));
    draw->AddLine(groundL, groundR, IM_COL32(60, 64, 72, 180), 1.0f);

    const int maxDepth = std::max(stats_.maxDepth, 1);
    for (const PreviewSegment& seg : preview_) {
        const float t = static_cast<float>(seg.depth) /
                        static_cast<float>(maxDepth);
        const ImU32 color = ImGui::GetColorU32(ImVec4(
            0.42f + 0.28f * t, 0.28f + 0.22f * t, 0.14f + 0.12f * t, 1.0f));
        const float thickness = std::clamp(1.0f + seg.r1 * 40.0f, 1.0f, 4.5f);
        draw->AddLine(toScreen(seg.a), toScreen(seg.b), color, thickness);
    }

    char line[200];
    std::snprintf(line, sizeof(line), "%d branches | %d foliage | seed %d",
                  stats_.segments, stats_.foliageClusters,
                  previewParams_.seed);
    draw->AddText(ImVec2(lo.x + 8.0f, lo.y + 6.0f),
                  IM_COL32(200, 204, 210, 220), line);
    if (stats_.capped) {
        draw->AddText(ImVec2(lo.x + 8.0f, lo.y + 24.0f),
                      IM_COL32(240, 160, 80, 230), "node cap reached");
    }

    ImGui::Dummy(ImVec2(0.0f, 4.0f));
}

void TreeWidget::drawTaperControls(bool& changed) {
    using tree::TaperFunction;
    std::array<const char*, static_cast<size_t>(TaperFunction::Count)> items;
    for (size_t i = 0; i < items.size(); ++i) {
        items[i] = tree::taperFunctionName(static_cast<TaperFunction>(i));
    }
    int function = static_cast<int>(params_.taperFunction);
    ImGuiComponents::FieldLabel(
        "Taper function",
        "Continuous functions depend on segment depth; discrete ones snap at "
        "branch orders; the pipe model derives radii from the child subtrees.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::Combo("##treeTaper", &function, items.data(),
                     static_cast<int>(items.size()))) {
        params_.taperFunction = static_cast<TaperFunction>(function);
        changed = true;
    }

    switch (params_.taperFunction) {
        case TaperFunction::Exponential:
        case TaperFunction::DiscretePerOrder:
            changed |= ImGuiComponents::SliderFloatField(
                "Taper ratio", &params_.taper, 0.85f, 0.995f, "%.3f",
                "Per-segment (exponential) or per-branch-order (discrete) "
                "radius ratio.");
            break;
        case TaperFunction::Linear:
        case TaperFunction::Inverse:
        case TaperFunction::Sigmoid:
            changed |= ImGuiComponents::SliderFloatField(
                "Taper rate", &params_.taperRate, 0.005f, 0.30f, "%.3f",
                "Depth rate of the selected continuous taper function.");
            break;
        case TaperFunction::PipeModel:
            changed |= ImGuiComponents::SliderFloatField(
                "Pipe exponent", &params_.pipeExponent, 1.5f, 4.0f, "%.2f",
                "Parent radius = (sum of child radii^exponent)^(1/exponent).");
            break;
        case TaperFunction::DaVinci:
            ImGui::TextDisabled("Da Vinci model: fixed exponent 2.5.");
            break;
        default:
            break;
    }

    changed |= ImGuiComponents::SliderFloatField(
        "Root radius", &params_.rootRadius, 0.015f, 0.2f, "%.3f",
        "Trunk radius at the root, in normalized units.");
    changed |= ImGuiComponents::SliderFloatField(
        "Minimum radius", &params_.minRadius, 0.005f, 0.08f, "%.3f",
        "Branches never get thinner than this (keeps tips visible at the "
        "2-unit octree leaf size the tree is stamped with).");
}

void TreeWidget::drawFoliageControls(bool& changed) {
    using tree::FoliageShape;
    using tree::FoliageBump;
    tree::FoliageParameters& f = params_.foliage;

    changed |= ImGuiComponents::CheckboxField(
        "Enable foliage", &f.enabled,
        "Stamp leaf clusters around the outer branches. The clusters use the "
        "same octree SDF path as the branches, so they self-shadow and shade.");
    if (!f.enabled) return;

    changed |= ImGuiComponents::SliderFloatField(
        "Density", &f.density, 0.05f, 1.0f, "%.2f",
        "Fraction of eligible outer branch segments that receive a cluster.");
    changed |= ImGuiComponents::SliderFloatField(
        "Min depth", &f.minDepthFraction, 0.0f, 0.9f, "%.2f",
        "Only the outer fraction of the skeleton gets foliage.");
    changed |= ImGuiComponents::SliderFloatField(
        "Cluster size", &f.size, 0.015f, 0.18f, "%.3f",
        "Base half-width of one foliage volume, normalized units.");
    changed |= ImGuiComponents::SliderFloatField(
        "Size jitter", &f.sizeJitter, 0.0f, 0.8f, "%.2f",
        "Random size variation per cluster.");
    changed |= ImGuiComponents::SliderFloatField(
        "Length", &f.lengthScale, 0.4f, 3.0f, "%.2f",
        "Leaf extent along the supporting branch.");
    changed |= ImGuiComponents::SliderFloatField(
        "Width", &f.widthScale, 0.3f, 2.0f, "%.2f",
        "Leaf extent across the branch.");
    changed |= ImGuiComponents::SliderFloatField(
        "Thickness", &f.thickness, 0.15f, 1.2f, "%.2f",
        "Leaf extent out of its plane.");
    changed |= ImGuiComponents::SliderFloatField(
        "Outward offset", &f.outwardOffset, 0.0f, 0.5f, "%.2f",
        "Pushes clusters away from the trunk axis, out of the branch.");
    changed |= ImGuiComponents::SliderIntField(
        "Max clusters", &f.maxClusters, 20, 600, "%d",
        "Hard cap for live regeneration.");
    changed |= ImGuiComponents::CheckboxField(
        "Outer crown only", &f.surfaceOnly,
        "Place clusters only near the crown envelope (the paper's outer "
        "foliage effect).");
    if (f.surfaceOnly) {
        changed |= ImGuiComponents::SliderFloatField(
            "Surface threshold", &f.surfaceThreshold, 0.2f, 0.95f, "%.2f",
            "0.55 keeps the outer ~45% of the crown radius.");
    }

    std::array<const char*, static_cast<size_t>(FoliageShape::Count)> shapes;
    for (size_t i = 0; i < shapes.size(); ++i) {
        shapes[i] = tree::foliageShapeName(static_cast<FoliageShape>(i));
    }
    int shape = static_cast<int>(f.shape);
    ImGuiComponents::FieldLabel(
        "Leaf shape", "Silhouette of a foliage volume. At this octree scale "
        "one volume reads as a leaf cluster.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::Combo("##treeLeafShape", &shape, shapes.data(),
                     static_cast<int>(shapes.size()))) {
        f.shape = static_cast<FoliageShape>(shape);
        changed = true;
    }

    ImGui::Spacing();
    ImGui::TextDisabled("Surface bumps");
    std::array<const char*, static_cast<size_t>(FoliageBump::Count)> bumps;
    for (size_t i = 0; i < bumps.size(); ++i) {
        bumps[i] = tree::foliageBumpName(static_cast<FoliageBump>(i));
    }
    int bump = static_cast<int>(f.bump);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::Combo("##treeFoliageBump", &bump, bumps.data(),
                     static_cast<int>(bumps.size()))) {
        f.bump = static_cast<FoliageBump>(bump);
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Bump frequency", &f.bumpFrequency, 0.5f, 20.0f, "%.2f",
        "Spatial frequency of the selected displacement function.");
    changed |= ImGuiComponents::SliderFloatField(
        "Bump amplitude", &f.bumpAmplitude, 0.0f, 0.8f, "%.2f",
        "Displacement depth as a fraction of the leaf half-thickness. High "
        "values with a high frequency make spikes.");
    changed |= ImGuiComponents::SliderFloatField(
        "Bump rotation", &f.bumpRotationDeg, 0.0f, 360.0f, "%.0f deg",
        "Rotates the bump direction around the supporting branch. 0 bumps "
        "out of the leaf face, 90 out of the leaf edge.");

    ImGui::Spacing();
    ImGui::TextDisabled("Color (HSV-tinted green material)");
    changed |= ImGuiComponents::ColorEdit3Field(
        "Primary", &f.primaryColor.x,
        "Base foliage color; blended with the secondary color by position "
        "noise.");
    changed |= ImGuiComponents::ColorEdit3Field(
        "Secondary", &f.secondaryColor.x,
        "Second foliage color for the organic per-cluster variation.");
    changed |= ImGuiComponents::SliderFloatField(
        "Color noise freq", &f.colorNoiseFrequency, 0.2f, 20.0f, "%.2f",
        "Frequency of the position noise that blends the two colors.");
    changed |= ImGuiComponents::SliderFloatField(
        "Color variation", &f.colorVariation, 0.0f, 1.0f, "%.2f",
        "Amount of primary/secondary blending. 0 uses only the primary.");
    ImGui::TextDisabled("Material: Grass_001 (green), tinted per cluster.");
}

void TreeWidget::render() {
    // The tree inputs are meaningless outside a Test tab; keep the widget
    // hidden and non-interactive there, like the Test Shape dropdown.
    if (!sceneActive_) return;

    // Open next to the Test Scene shape dropdown instead of on top of it.
    ImGui::SetNextWindowPos(ImVec2(348.0f, 48.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(430.0f, 680.0f), ImGuiCond_FirstUseEver);
    ImGuiHelpers::WindowGuard wg(displayTitle().c_str(), &isOpen);
    if (!wg.visible()) return;

    ImGui::TextWrapped(
        "Space-colonization tree. The paper archetypes seed the parameters; "
        "every slider below can still change the skeleton, taper and foliage.");
    ImGui::Spacing();

    if (!treeActive_) {
        ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.28f, 1.0f),
                           "Current Test Shape is not a generated tree.");
        if (ImGui::Button("Show Generated Tree")) {
            if (onPresetSelected_) {
                onPresetSelected_(preset_);
            } else if (onSelectShape_) {
                onSelectShape_(TestShape::GeneratedTree);
            }
        }
        ImGui::TextDisabled(
            "Edits below are kept and used the next time a tree is selected.");
        ImGui::Spacing();
    }

    if (busy_) {
        ImGui::TextColored(ImVec4(0.45f, 0.8f, 1.0f, 1.0f),
                           "Rebuilding scene...");
    } else if (dirty_ && live_) {
        ImGui::TextDisabled("Waiting for the current edit to settle...");
    } else if (!dirty_) {
        ImGui::TextDisabled(live_ ? "Live preview: edits rebuild after release."
                                  : "Manual preview: press Regenerate.");
    }
    ImGui::Spacing();

    if (ImGui::CollapsingHeader("Skeleton + foliage preview",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        renderPreview();
    }

    // Preset selector. This is a shortcut for the Test Shape dropdown; the
    // app seeds the parameters from the chosen paper archetype.
    {
        std::array<const char*, static_cast<size_t>(tree::TreePreset::Count)> items;
        for (size_t i = 0; i < items.size(); ++i) {
            items[i] = tree::treePresetName(static_cast<tree::TreePreset>(i));
        }
        int preset = static_cast<int>(preset_);
        ImGuiComponents::FieldLabel(
            "Paper preset",
            "Archetypes from Runions et al. 2007, Figures 3-9 and 12.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treePreset", &preset, items.data(),
                         static_cast<int>(items.size()))) {
            preset_ = static_cast<tree::TreePreset>(preset);
            if (onPresetSelected_) onPresetSelected_(preset_);
        }
        ImGui::TextDisabled("%s", tree::treePresetSourceParams(preset_));
        ImGui::TextDisabled("Values are adapted to the normalized test space.");
    }

    ImGui::BeginDisabled(busy_);
    bool changed = false;
    if (ImGuiComponents::CheckboxField(
            "Live preview", &live_,
            "Rebuild automatically a moment after a slider is released. "
            "Off keeps edits local until Regenerate is pressed.")) {
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Regenerate")) {
        applyNow();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset")) {
        params_ = defaults_;
        changed = true;
    }

    if (ImGui::CollapsingHeader("Crown (growth volume)",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        using tree::CrownShape;
        using tree::AttractorDistribution;

        std::array<const char*, static_cast<size_t>(CrownShape::Count)> shapes;
        for (size_t i = 0; i < shapes.size(); ++i) {
            shapes[i] = tree::crownShapeName(static_cast<CrownShape>(i));
        }
        int shape = static_cast<int>(params_.crownShape);
        ImGuiComponents::FieldLabel(
            "Crown shape", "Shape of the space that attracts branch growth.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeCrown", &shape, shapes.data(),
                         static_cast<int>(shapes.size()))) {
            params_.crownShape = static_cast<CrownShape>(shape);
            changed = true;
        }

        std::array<const char*, static_cast<size_t>(AttractorDistribution::Count)> dists;
        for (size_t i = 0; i < dists.size(); ++i) {
            dists[i] = tree::attractorDistributionName(
                static_cast<AttractorDistribution>(i));
        }
        int distribution = static_cast<int>(params_.crownDistribution);
        ImGuiComponents::FieldLabel(
            "Attractor distribution",
            "Volume fills the crown; Shell keeps points near the envelope.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeDistribution", &distribution, dists.data(),
                         static_cast<int>(dists.size()))) {
            params_.crownDistribution = static_cast<AttractorDistribution>(distribution);
            changed = true;
        }

        int seed = params_.seed;
        ImGuiComponents::FieldLabel(
            "Seed", "Changes the attractor cloud and therefore the whole tree.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth - 90.0f);
        if (ImGui::InputInt("##treeSeed", &seed)) {
            params_.seed = seed;
            changed = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Random")) {
            std::random_device rd;
            params_.seed = static_cast<int>(rd() % 100000u);
            changed = true;
        }

        changed |= ImGuiComponents::SliderIntField(
            "Attractors", &params_.attractorCount, 100, 5000, "%d",
            "Crown point count. More points make a denser, bushier tree.");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown centre (height)", &params_.crownCenterY, 0.30f, 2.40f, "%.2f",
            "Height of the crown volume above the root.");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown width", &params_.crownRadiusXZ, 0.15f, 1.40f, "%.2f",
            "Lateral crown radius.");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown height", &params_.crownRadiusY, 0.10f, 1.30f, "%.2f",
            "Vertical crown half-height.");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown flatten Z", &params_.crownFlattenZ, 0.02f, 1.0f, "%.2f",
            "Squashes the crown along Z; low values produce a fan-shaped "
            "shrub.");
        if (params_.crownDistribution == AttractorDistribution::Shell) {
            changed |= ImGuiComponents::SliderFloatField(
                "Shell thickness", &params_.crownShellThickness, 0.05f, 0.8f,
                "%.2f", "Fraction of the crown radius kept as an outer band.");
        }
    }

    if (ImGui::CollapsingHeader("Growth (space colonization)",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderFloatField(
            "Influence radius", &params_.influenceRadius, 0.05f, 12.0f, "%.3f",
            "Attractors within this distance pull on the nearest node. "
            "Large values approximate the paper's infinite di.");
        changed |= ImGuiComponents::SliderFloatField(
            "Kill radius", &params_.killRadius, 0.02f, 0.8f, "%.3f",
            "A branch consumes attractors this close to its segment. Larger "
            "values stop growth earlier and give fewer, chunkier branches.");
        changed |= ImGuiComponents::SliderFloatField(
            "Segment length", &params_.segmentLength, 0.02f, 0.4f, "%.3f",
            "Length of one growth step (D in the paper).");
        changed |= ImGuiComponents::SliderFloatField(
            "Upward bias", &params_.upwardBias, -0.30f, 0.30f, "%.3f",
            "Tropism/weight bias. Positive grows upward; negative gives "
            "pendulous, weeping branches.");
        changed |= ImGuiComponents::SliderIntField(
            "Max iterations", &params_.maxIterations, 20, 1200, "%d",
            "Upper bound on growth steps.");
        changed |= ImGuiComponents::SliderIntField(
            "Max nodes", &params_.maxNodes, 100, 3000, "%d",
            "Hard safety cap for live regeneration.");
    }

    if (ImGui::CollapsingHeader("Taper", ImGuiTreeNodeFlags_DefaultOpen)) {
        drawTaperControls(changed);
    }

    if (ImGui::CollapsingHeader("Foliage", ImGuiTreeNodeFlags_DefaultOpen)) {
        drawFoliageControls(changed);
    }

    ImGui::EndDisabled();

    if (changed) markDirty();

    if (live_ && dirty_ && !busy_ &&
        ImGui::GetTime() - lastChangeTime_ >= kLiveDebounceSeconds) {
        applyNow();
    }
}
