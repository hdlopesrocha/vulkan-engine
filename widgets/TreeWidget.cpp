#include "TreeWidget.hpp"

#include <imgui.h>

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
    params_ = params;
    dirty_ = false;
    lastChangeTime_ = -1.0;
}

void TreeWidget::markDirty() {
    dirty_ = true;
    lastChangeTime_ = ImGui::GetTime();
}

void TreeWidget::applyNow() {
    dirty_ = false;
    if (onApply_) onApply_(params_);
}

void TreeWidget::render() {
    // The tree inputs are meaningless outside a Test tab; keep the widget
    // hidden and non-interactive there, like the Test Shape dropdown.
    if (!sceneActive_) return;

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
            "chosen mesh detail).");
        changed |= ImGuiComponents::SliderFloatField(
            "Mesh detail", &params_.meshMinSize, 1.0f, 8.0f, "%.1f",
            "Octree leaf size in world units. Smaller is more detailed and "
            "much more expensive to stamp/tessellate.");
    }

    ImGui::EndDisabled();

    if (changed) markDirty();

    if (live_ && dirty_ && !busy_ &&
        ImGui::GetTime() - lastChangeTime_ >= kLiveDebounceSeconds) {
        applyNow();
    }
}
