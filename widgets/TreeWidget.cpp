#include "TreeWidget.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <random>
#include <utility>

#include "components/ColumnLayout.hpp"
#include "components/ColumnSection.hpp"
#include "components/WindowGuard.hpp"
#include "models/tree/AttractorDistribution.hpp"
#include "models/tree/CrownShape.hpp"
#include "models/tree/FoliageBump.hpp"
#include "models/tree/FoliageCluster.hpp"
#include "models/tree/FoliageParameters.hpp"
#include "models/tree/FoliageShape.hpp"
#include "models/tree/TaperFunction.hpp"
#include "models/tree/TreeGenerator.hpp"
#include "models/tree/TreeParameters.hpp"
#include "models/tree/TreeNode.hpp"

namespace {
// Wait for the user to stop moving a slider before rebuilding: a rebuild
// restamps the whole skeleton and tessellates it, so per-frame requests would
// only churn the queue.
constexpr double kLiveDebounceSeconds = 0.18;

// Visual aspect of each silhouette in the 2D preview. The 3D SDF owns the
// exact profile; this only makes the five shapes distinguishable in the small
// skeleton canvas.
float previewShapeAspect(tree::FoliageShape shape) {
    switch (shape) {
        case tree::FoliageShape::Round:      return 0.90f;
        case tree::FoliageShape::Elliptic:   return 0.58f;
        case tree::FoliageShape::Lanceolate: return 0.32f;
        case tree::FoliageShape::Lobed:      return 0.70f;
        case tree::FoliageShape::Needle:     return 0.14f;
        default:                             return 0.60f;
    }
}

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
    const bool same =
        previewValid_ && params.sameGeometry(previewParams_);
    params_ = params;
    dirty_ = false;
    lastChangeTime_ = -1.0;
    // Regenerated lazily when the preview section is actually drawn: tab
    // switches and non-Test content loads must not spend CPU on a hidden tree.
    if (same) {
        // Geometry unchanged (only light fields differ): keep the preview and
        // refresh the snapshot so the light fields stay current.
        previewParams_ = params_;
    } else {
        previewValid_ = false;
    }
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
    // makes the widget respond while the scene is still rebuilding. Light-only
    // edits reuse the existing skeleton/foliage preview.
    if (previewValid_ && params_.sameGeometry(previewParams_)) {
        previewParams_ = params_;
        return;
    }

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
        const float halfLong = std::max(ex, ey);
        glm::vec2 axis(1.0f, 0.0f);
        const glm::vec2 projected(c.axisX.x, c.axisX.y);
        if (glm::dot(projected, projected) > 0.04f) {
            axis = glm::normalize(projected);
        }
        const float blend = glm::clamp(
            c.tint * f.colorVariation, 0.0f, 1.0f);
        previewFoliage_.push_back({
            glm::vec2(c.center.x, c.center.y),
            axis,
            halfLong,
            halfLong * previewShapeAspect(f.shape),
            glm::mix(f.primaryColor, f.secondaryColor, blend),
            f.shape});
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
        minX = std::min(minX, leaf.center.x - leaf.halfLong);
        maxX = std::max(maxX, leaf.center.x + leaf.halfLong);
        maxY = std::max(maxY, leaf.center.y + leaf.halfLong);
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

    // Foliage first (translucent), then the branch skeleton on top. The glyph
    // keeps the five silhouettes distinguishable even though the 3D SDF is
    // what actually defines the geometry.
    for (const PreviewLeaf& leaf : previewFoliage_) {
        const ImVec2 c = toScreen(leaf.center);
        const ImU32 color = ImGui::GetColorU32(
            ImVec4(leaf.color.r, leaf.color.g, leaf.color.b, 0.42f));
        const float longR = std::max(leaf.halfLong * scale, 1.5f);
        const float shortR = std::max(leaf.halfShort * scale, 1.0f);
        const float rot = std::atan2(leaf.axis.y, leaf.axis.x);

        if (leaf.shape == tree::FoliageShape::Lobed) {
            constexpr int kPoints = 24;
            ImVec2 points[kPoints];
            for (int k = 0; k < kPoints; ++k) {
                const float t = 6.28318530718f * static_cast<float>(k) /
                                static_cast<float>(kPoints);
                const float radial = 0.78f + 0.22f * std::cos(5.0f * t);
                const float px = std::cos(t) * longR * radial;
                const float py = std::sin(t) * shortR * radial;
                points[k] = ImVec2(
                    c.x + px * std::cos(rot) - py * std::sin(rot),
                    c.y + px * std::sin(rot) + py * std::cos(rot));
            }
            draw->AddConcavePolyFilled(points, kPoints, color);
        } else {
            draw->AddEllipseFilled(c, ImVec2(longR, shortR), color, rot, 20);
        }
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
        "Build instanced leaf cards around the outer branches. The tree SDF "
        "carries branches only; the cards are the near foliage.");
    if (!f.enabled) return;

    ImGui::SeparatorText("Shape");

    std::array<const char*, static_cast<size_t>(FoliageShape::Count)> shapes;
    for (size_t i = 0; i < shapes.size(); ++i) {
        shapes[i] = tree::foliageShapeName(static_cast<FoliageShape>(i));
    }
    int shape = static_cast<int>(f.shape);
    ImGuiComponents::FieldLabel(
        "Foliage shape",
        "Volume silhouette: round cluster, broad elliptic leaf, pointed "
        "lanceolate, lobed leaf, or a narrow needle.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::Combo("##treeLeafShape", &shape, shapes.data(),
                     static_cast<int>(shapes.size()))) {
        f.shape = static_cast<FoliageShape>(shape);
        changed = true;
    }

    ImGui::SeparatorText("Placement");
    changed |= ImGuiComponents::SliderFloatField(
        "Density", &f.density, 0.05f, 1.0f, "%.2f",
        "Fraction of eligible outer branch segments that receive a cluster. "
        "The weighted sampler favours fine twigs over thick limbs.");
    changed |= ImGuiComponents::SliderFloatField(
        "Min depth fraction", &f.minDepthFraction, 0.0f, 0.9f, "%.2f",
        "Only the outer fraction of the skeleton gets foliage.");
    changed |= ImGuiComponents::SliderIntField(
        "Min branch order", &f.minBranchOrder, 0, 8, "%d",
        "0 allows the trunk, 1 skips the trunk (default), and higher values "
        "keep foliage on progressively finer lateral branches.");
    changed |= ImGuiComponents::SliderFloatField(
        "Base size", &f.size, 0.015f, 0.18f, "%.3f",
        "Base half-width of one foliage volume, normalized units.");
    changed |= ImGuiComponents::SliderFloatField(
        "Size variation", &f.sizeJitter, 0.0f, 0.8f, "%.2f",
        "Random size variation per cluster.");
    changed |= ImGuiComponents::SliderFloatField(
        "Length scale", &f.lengthScale, 0.4f, 3.0f, "%.2f",
        "Leaf extent along the supporting branch.");
    changed |= ImGuiComponents::SliderFloatField(
        "Width scale", &f.widthScale, 0.3f, 2.0f, "%.2f",
        "Leaf extent across the branch.");
    changed |= ImGuiComponents::SliderFloatField(
        "Thickness", &f.thickness, 0.15f, 1.2f, "%.2f",
        "Leaf extent out of its plane.");
    changed |= ImGuiComponents::SliderFloatField(
        "Outward offset", &f.outwardOffset, 0.0f, 0.5f, "%.2f",
        "Pushes clusters along the crown envelope normal, away from the "
        "supporting branch.");
    changed |= ImGuiComponents::SliderIntField(
        "Max clusters", &f.maxClusters, 20, 600, "%d",
        "Hard cap for live regeneration.");
    changed |= ImGuiComponents::CheckboxField(
        "Surface-only placement", &f.surfaceOnly,
        "Place clusters only near the crown envelope. Off distributes them "
        "through the outer crown volume.");
    if (f.surfaceOnly) {
        changed |= ImGuiComponents::SliderFloatField(
            "Surface threshold", &f.surfaceThreshold, 0.2f, 0.95f, "%.2f",
            "0.55 keeps the outer ~45% of the crown radius.");
    }
    changed |= ImGuiComponents::SliderIntField(
        "Foliage seed", &f.seed, 0, 9999, "%d",
        "Deterministic placement seed; changing it reshuffles the clusters "
        "without touching the branch topology.");

    ImGui::SeparatorText("Surface deformation");
    std::array<const char*, static_cast<size_t>(FoliageBump::Count)> bumps;
    for (size_t i = 0; i < bumps.size(); ++i) {
        bumps[i] = tree::foliageBumpName(static_cast<FoliageBump>(i));
    }
    int bump = static_cast<int>(f.bump);
    ImGuiComponents::FieldLabel(
        "Deformation mode", "Independent of the foliage shape; any mode can "
        "be combined with any shape.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::Combo("##treeFoliageBump", &bump, bumps.data(),
                     static_cast<int>(bumps.size()))) {
        f.bump = static_cast<FoliageBump>(bump);
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Frequency", &f.bumpFrequency, 0.5f, 20.0f, "%.2f",
        "Spatial frequency of the selected displacement function.");
    changed |= ImGuiComponents::SliderFloatField(
        "Amplitude", &f.bumpAmplitude, 0.0f, 0.8f, "%.2f",
        "Displacement depth as a fraction of the leaf half-thickness. The "
        "volume and its bounding sphere stay conservative at this range.");
    changed |= ImGuiComponents::SliderFloatField(
        "Rotation", &f.bumpRotationDeg, 0.0f, 360.0f, "%.0f deg",
        "Rotates the bump direction around the supporting branch. 0 bumps "
        "out of the leaf face, 90 out of the leaf edge.");

    ImGui::SeparatorText("Appearance");
    changed |= ImGuiComponents::ColorEdit3Field(
        "Primary color", &f.primaryColor.x,
        "Base foliage color; blended with the secondary color by position "
        "noise.");
    changed |= ImGuiComponents::ColorEdit3Field(
        "Secondary color", &f.secondaryColor.x,
        "Second foliage color for the organic per-cluster variation.");
    changed |= ImGuiComponents::SliderFloatField(
        "Color noise frequency", &f.colorNoiseFrequency, 0.2f, 20.0f, "%.2f",
        "Frequency of the position noise that blends the two colors.");
    changed |= ImGuiComponents::SliderFloatField(
        "Color variation", &f.colorVariation, 0.0f, 1.0f, "%.2f",
        "Amount of primary/secondary blending. 0 uses only the primary.");
}

void TreeWidget::render() {
    // The tree inputs are meaningless outside a Test tab; keep the widget
    // hidden and non-interactive there, like the Test Shape dropdown.
    if (!sceneActive_) return;

    // Open next to the Test Scene shape dropdown instead of on top of it.
    ImGui::SetNextWindowPos(ImVec2(348.0f, 48.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(440.0f, 780.0f), ImGuiCond_FirstUseEver);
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
            "Tree preset",
            "Paper archetypes from Runions et al. 2007, Figures 3-9 and 12, "
            "plus the cork oak age series.");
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
    if (!(params_ == defaults_)) {
        ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.28f, 1.0f),
                           "Tree modified from the preset defaults.");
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

    if (ImGui::CollapsingHeader("Light emission",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::CheckboxField(
            "Emit light from center", &params_.emitLight,
            "Emit a point light plus a visible halo at the crown center "
            "(0, crownCenterY, 0). Disabled by default; trees outside the "
            "Test scene/shape ignore it.");
        if (params_.emitLight) {
            changed |= ImGuiComponents::ColorEdit3Field(
                "Light color", &params_.lightColor.x,
                "Warm color of the emitted point light and halo.");
            changed |= ImGuiComponents::SliderFloatField(
                "Light intensity", &params_.lightIntensity, 0.0f, 2000.0f,
                "%.1f", "Point-light radiance multiplier.");
            changed |= ImGuiComponents::SliderFloatField(
                "Light range", &params_.lightRange, 0.0f, 3000.0f, "%.0f m",
                "Point-light cutoff in world units (0 = unlimited).");
            changed |= ImGuiComponents::SliderFloatField(
                "Light glow", &params_.lightGlow, 0.0f, 5.0f, "%.2f",
                "Visible halo radiance multiplier (0..5).");
        }
    }

    // Defensive clamps after UI: keep the light fields in valid ranges.
    params_.lightIntensity = std::max(params_.lightIntensity, 0.0f);
    params_.lightRange = std::max(params_.lightRange, 0.0f);
    params_.lightGlow = std::clamp(params_.lightGlow, 0.0f, 5.0f);
    params_.lightColor = glm::max(params_.lightColor, glm::vec3(0.0f));

    ImGui::EndDisabled();

    if (changed) markDirty();

    if (live_ && dirty_ && !busy_ &&
        ImGui::GetTime() - lastChangeTime_ >= kLiveDebounceSeconds) {
        applyNow();
    }
}
