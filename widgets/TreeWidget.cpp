#include "TreeWidget.hpp"

#include <imgui.h>

#include <algorithm>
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

TreeWidget::TreeWidget(ApplyCallback onApply, ShapeCallback onSelectShape)
    : Widget("Generated Tree", u8"\uf1bb"),
      onApply_(std::move(onApply)),
      onSelectShape_(std::move(onSelectShape)) {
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
    previewValid_ = true;
}

void TreeWidget::renderPreview() {
    if (!previewValid_) rebuildPreview();

    const float width = std::clamp(ImGui::GetContentRegionAvail().x, 160.0f, 384.0f);
    constexpr float height = 210.0f;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##treeSkeleton", ImVec2(width, height));

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 lo = origin;
    const ImVec2 hi(origin.x + width, origin.y + height);
    draw->AddRectFilled(lo, hi, IM_COL32(16, 18, 22, 255), 4.0f);
    draw->AddRect(lo, hi, IM_COL32(70, 74, 82, 255), 4.0f);

    // Fit the X/Y projection of the skeleton into the canvas, keeping the
    // root on the bottom edge and the tree horizontally centered.
    float minX = 0.0f, maxX = 0.0f, maxY = 0.0f;
    for (const PreviewSegment& seg : preview_) {
        minX = std::min({minX, seg.a.x, seg.b.x});
        maxX = std::max({maxX, seg.a.x, seg.b.x});
        maxY = std::max({maxY, seg.a.y, seg.b.y});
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

    // Ground line under the root.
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

    char line[160];
    std::snprintf(line, sizeof(line), "%d branches | %d iters | seed %d",
                  stats_.segments, stats_.iterations, previewParams_.seed);
    draw->AddText(ImVec2(lo.x + 8.0f, lo.y + 6.0f),
                  IM_COL32(200, 204, 210, 220), line);
    if (stats_.capped) {
        draw->AddText(ImVec2(lo.x + 8.0f, lo.y + 24.0f),
                      IM_COL32(240, 160, 80, 230), "node cap reached");
    }

    ImGui::Dummy(ImVec2(0.0f, 4.0f));
}

void TreeWidget::render() {
    // The tree inputs are meaningless outside a Test tab; keep the widget
    // hidden and non-interactive there, like the Test Shape dropdown.
    if (!sceneActive_) return;

    // Open next to the Test Scene shape dropdown instead of on top of it.
    ImGui::SetNextWindowPos(ImVec2(348.0f, 48.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(420.0f, 660.0f), ImGuiCond_FirstUseEver);
    ImGuiHelpers::WindowGuard wg(displayTitle().c_str(), &isOpen);
    if (!wg.visible()) return;

    ImGui::TextWrapped(
        "Space-colonization tree: attractors in the crown steer trunk and "
        "branch growth, then every branch is stamped into the octree as a "
        "tapered capsule.");
    ImGui::Spacing();

    if (!treeActive_) {
        ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.28f, 1.0f),
                           "Current Test Shape is not the Generated Tree.");
        if (ImGui::Button("Show Generated Tree")) {
            if (onSelectShape_) onSelectShape_(TestShape::GeneratedTree);
        }
        ImGui::TextDisabled(
            "Edits below are kept and used the next time the tree is selected.");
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

    // Skeleton preview: immediate feedback while the scene restamp runs on
    // the content thread (or waits for a streaming tab to finish).
    if (ImGui::CollapsingHeader("Skeleton preview",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        renderPreview();
    }

    // Content that is being built owns the octree; editing the snapshot is
    // still safe, but starting another build is not.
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
        params_ = tree::TreeParameters{};
        changed = true;
    }

    if (ImGui::CollapsingHeader("Crown", ImGuiTreeNodeFlags_DefaultOpen)) {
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
            "Attractors", &params_.attractorCount, 150, 4000, "%d",
            "Crown point count. More points make a denser, bushier tree.");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown centre (height)", &params_.crownCenterY, 0.45f, 2.2f, "%.2f",
            "Height of the crown ellipsoid above the root, in normalized units.");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown width", &params_.crownRadiusXZ, 0.2f, 1.4f, "%.2f",
            "Lateral crown radius. Wider crowns spread the branches sideways.");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown depth", &params_.crownRadiusY, 0.15f, 1.2f, "%.2f",
            "Vertical crown radius. Taller crowns pull branches upward.");
    }

    if (ImGui::CollapsingHeader("Growth", ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderFloatField(
            "Influence radius", &params_.influenceRadius, 0.08f, 0.9f, "%.3f",
            "Attractors within this distance pull on the nearest node.");
        changed |= ImGuiComponents::SliderFloatField(
            "Kill radius", &params_.killRadius, 0.03f, 0.4f, "%.3f",
            "A branch consumes attractors this close to its segment. Larger "
            "values stop growth earlier and give fewer, chunkier branches.");
        changed |= ImGuiComponents::SliderFloatField(
            "Segment length", &params_.segmentLength, 0.04f, 0.4f, "%.3f",
            "Length of one growth step. Long steps make a loose, angular tree.");
        changed |= ImGuiComponents::SliderIntField(
            "Max iterations", &params_.maxIterations, 20, 800, "%d",
            "Upper bound on growth steps. Trees usually stop when the crown "
            "runs out of attractors.");
        changed |= ImGuiComponents::SliderFloatField(
            "Upward bias", &params_.upwardBias, 0.0f, 0.3f, "%.3f",
            "Extra upward pull on every branch. 0 lets the crown pull branches "
            "sideways/down; higher values build a more vertical tree.");
    }

    if (ImGui::CollapsingHeader("Branches", ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderFloatField(
            "Root radius", &params_.rootRadius, 0.015f, 0.2f, "%.3f",
            "Trunk radius at the root, in normalized units.");
        changed |= ImGuiComponents::SliderFloatField(
            "Taper", &params_.taper, 0.85f, 0.995f, "%.3f",
            "Radius multiplier per segment. Lower values make branches thin "
            "out faster.");
        changed |= ImGuiComponents::SliderFloatField(
            "Minimum radius", &params_.minRadius, 0.005f, 0.08f, "%.3f",
            "Branches never get thinner than this (keeps tips visible at the "
            "2-unit octree leaf size the tree is stamped with).");
    }

    ImGui::EndDisabled();

    if (changed) markDirty();

    if (live_ && dirty_ && !busy_ &&
        ImGui::GetTime() - lastChangeTime_ >= kLiveDebounceSeconds) {
        applyNow();
    }
}
