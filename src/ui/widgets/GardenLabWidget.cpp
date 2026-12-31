#include "src/ui/widgets/GardenLabWidget.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include <imgui.h>

#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/world/civilizations/GardenStyleCatalog.hpp"

namespace {

bool comboIds(const char* label, std::string& value,
              const std::vector<std::string>& options) {
    bool changed = false;
    const char* preview = value.empty() ? "(default)" : value.c_str();
    if (ImGui::BeginCombo(label, preview)) {
        for (const std::string& option : options) {
            const bool selected = option == value;
            if (ImGui::Selectable(option.c_str(), selected)) {
                value = option;
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
}

std::vector<std::string> idsFrom(const auto& records) {
    std::vector<std::string> out;
    for (const auto& record : records) out.push_back(record.id);
    return out;
}

void toggleId(std::vector<std::string>& ids, const std::string& id, bool on) {
    auto it = std::find(ids.begin(), ids.end(), id);
    if (on && it == ids.end()) ids.push_back(id);
    if (!on && it != ids.end()) ids.erase(it);
}

bool drawPlantGroup(const char* label, std::vector<std::string>& selected,
                    const std::vector<const GardenPlant*>& plants) {
    bool changed = false;
    if (!ImGui::CollapsingHeader(label)) return false;
    ImGui::BeginChild(label, ImVec2(0.0f, 110.0f), false);
    for (const GardenPlant* plant : plants) {
        if (!plant) continue;
        const bool on = std::find(selected.begin(), selected.end(), plant->id) !=
                        selected.end();
        bool value = on;
        ImGui::PushID(plant->id.c_str());
        if (ImGui::Checkbox(plant->id.c_str(), &value)) {
            toggleId(selected, plant->id, value);
            changed = true;
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    return changed;
}

}  // namespace

GardenLabWidget::GardenLabWidget(CivilizationLabController* controller,
                                 RegenerateCallback regenerate,
                                 CameraCallback camera)
    : Widget("Historical Gardens Lab", WidgetCategory::Scene),
      controller_(controller),
      regenerateCallback_(std::move(regenerate)),
      cameraCallback_(std::move(camera)) {
    open_ = false;
}

bool GardenLabWidget::drawEntryEditor() {
    auto* recipe = controller_->gardens();
    if (!recipe || recipe->entries.empty()) return false;
    const size_t count = recipe->entries.size();
    if (controller_->selectedIndex() >= count)
        controller_->setSelectedIndex(count - 1);
    GardenConfig& entry = recipe->entries[controller_->selectedIndex()];
    const HistoricalDatabase& db = controller_->database();
    bool changed = false;

    ImGui::Text("Entries: %zu (side-by-side comparison)", count);
    for (size_t i = 0; i < count; ++i) {
        ImGui::PushID(static_cast<int>(i));
        const auto* diag = controller_->diagnostic(i);
        const auto& e = recipe->entries[i];
        const std::string label = "Entry " + std::to_string(i + 1) + "  " +
            e.regionId + "/" + e.typologyId + "  seed=" +
            std::to_string(e.seed) +
            (diag && diag->valid ? "  [OK]" : "  [CHECK]");
        if (ImGui::Selectable(label.c_str(), i == controller_->selectedIndex()))
            controller_->setSelectedIndex(i);
        ImGui::PopID();
    }
    if (ImGui::Button("Add Comparison (+seed)")) {
        if (controller_->addComparisonEntry()) changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove Entry")) {
        if (controller_->removeSelectedEntry()) changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset Recipe")) {
        if (controller_->resetToInitial()) changed = true;
    }
    ImGui::Separator();

    changed |= comboIds("Region", entry.regionId, idsFrom(db.regions));
    changed |= comboIds("Period", entry.periodId, idsFrom(db.periods));
    changed |= comboIds("Garden Typology", entry.typologyId,
                        GardenStyleCatalog::supportedTypologies());
    std::vector<std::string> influences{"(none)"};
    for (const auto& style : db.styles) influences.push_back(style.id);
    std::string influence = entry.styleId.empty() ? "(none)" : entry.styleId;
    if (comboIds("Architectural Influence", influence, influences)) {
        entry.styleId = influence == "(none)" ? "" : influence;
        changed = true;
    }
    const char* layoutOptions[] = {"(typology default)", "geometric", "axial",
                                   "organic", "terraced", "courtyard"};
    int layoutIndex = 0;
    for (int i = 1; i < 6; ++i)
        if (entry.layoutStyle == layoutOptions[i]) layoutIndex = i;
    if (ImGui::Combo("Layout Style", &layoutIndex, layoutOptions, 6)) {
        entry.layoutStyle = layoutIndex == 0 ? "" : layoutOptions[layoutIndex];
        changed = true;
    }
    if (ImGui::DragFloat("Width (m, 0 = auto)", &entry.width, 0.5f, 0.0f, 300.0f,
                         "%.1f"))
        changed = true;
    if (ImGui::DragFloat("Depth (m, 0 = auto)", &entry.depth, 0.5f, 0.0f, 250.0f,
                         "%.1f"))
        changed = true;
    if (ImGui::SliderFloat("Terrain Slope (deg)", &entry.slopeDeg, 0.0f, 30.0f,
                           "%.1f"))
        changed = true;
    ImGui::Separator();
    ImGui::TextUnformatted("Water configuration");
    changed |= ImGui::Checkbox("Water enabled", &entry.waterEnabled);
    changed |= ImGui::SliderFloat("Water feature density",
                                  &entry.waterFeatureDensity, 0.0f, 1.0f, "%.2f");
    ImGui::Separator();
    changed |= ImGui::SliderFloat("Planting density", &entry.plantingDensity,
                                  0.0f, 1.0f, "%.2f");
    std::vector<const GardenPlant*> trees, shrubs, flowers;
    for (const auto& plant : db.gardenPlants) {
        if (plant.category == "tree") trees.push_back(&plant);
        else if (plant.category == "shrub") shrubs.push_back(&plant);
        else if (plant.category == "flower") flowers.push_back(&plant);
    }
    changed |= drawPlantGroup("Preferred Trees", entry.preferredTrees, trees);
    changed |= drawPlantGroup("Preferred Shrubs", entry.preferredShrubs, shrubs);
    changed |= drawPlantGroup("Preferred Flowers", entry.preferredFlowers, flowers);
    if (ImGui::Button("Clear Preferred Plants")) {
        entry.preferredTrees.clear();
        entry.preferredShrubs.clear();
        entry.preferredFlowers.clear();
        changed = true;
    }
    ImGui::Separator();
    const char* seasons[] = {"spring", "summer", "autumn", "winter"};
    int seasonIndex = 1;
    for (int i = 0; i < 4; ++i)
        if (entry.season == seasons[i]) seasonIndex = i;
    if (ImGui::Combo("Season", &seasonIndex, seasons, 4)) {
        entry.season = seasons[seasonIndex];
        changed = true;
    }
    if (ImGui::SliderInt("Detail Level", &entry.detailLevel, 0, 2))
        changed = true;
    changed |= ImGui::Checkbox("Include architecture", &entry.includeArchitecture);
    if (ImGui::InputScalar("Seed", ImGuiDataType_U64, &entry.seed, nullptr,
                           nullptr, "%llu"))
        changed = true;
    if (ImGui::Button("Reroll Seed (+1)")) {
        ++entry.seed;
        changed = true;
    }
    if (const auto* diag = controller_->selectedDiagnostic()) {
        ImGui::Separator();
        ImGui::Text("Resolved: tradition=%s region=%s period=%s year=%d",
                    diag->resolvedStyleId.c_str(), diag->resolvedRegionId.c_str(),
                    diag->resolvedPeriodId.c_str(), diag->resolvedYear);
        if (diag->valid)
            ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.45f, 1.0f),
                               "Validation: OK (%d primitives, %d warnings)",
                               diag->primitives, diag->warnings);
        else
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f),
                               "Validation: %d errors, %d warnings (%d primitives)",
                               diag->errors, diag->warnings, diag->primitives);
    }
    return changed;
}

void GardenLabWidget::render() {
    WindowGuard guard("Historical Gardens Lab", &openFlag());
    if (!guard.visible()) return;
    if (!controller_ || !controller_->configured() ||
        controller_->kind() != CivilizationLabController::Kind::Gardens) {
        ImGui::TextDisabled(
            "Historical Gardens Lab is not active for this scene.");
        return;
    }
    bool changed = drawEntryEditor();
    if (changed) {
        controller_->markChanged();
        controller_->refreshDiagnostics();
        autoPending_ = true;
    }
    ImGui::Separator();
    ImGui::Checkbox("Auto apply on edit release", &autoApply_);
    ImGui::SameLine();
    const bool pending = controller_->hasPendingEdits();
    if (pending) ImGui::BeginDisabled();
    if (ImGui::Button("Apply & Regenerate")) {
        if (regenerateCallback_) regenerateCallback_();
        autoPending_ = false;
        status_ = "Recipe synchronized with the active scene; live rebuild requested.";
    }
    if (pending) ImGui::EndDisabled();
    if (pending)
        ImGui::SameLine(), ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f),
                                               "Pending edits (revision %llu vs applied %llu)",
                                               static_cast<unsigned long long>(controller_->editRevision()),
                                               static_cast<unsigned long long>(controller_->appliedRevision()));
    if (autoApply_ && autoPending_ && regenerateCallback_ && !ImGui::IsAnyItemActive()) {
        regenerateCallback_();
        autoPending_ = false;
        status_ = "Auto-applied recipe edit; live rebuild requested.";
    }
    if (ImGui::Button("Frame Selected") && cameraCallback_)
        cameraCallback_(0);
    ImGui::SameLine();
    if (ImGui::Button("Frame All") && cameraCallback_)
        cameraCallback_(1);
    if (!status_.empty()) {
        ImGui::Separator();
        ImGui::TextWrapped("%s", status_.c_str());
    }
}
