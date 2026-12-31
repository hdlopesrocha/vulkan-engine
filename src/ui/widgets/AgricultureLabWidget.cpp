#include "src/ui/widgets/AgricultureLabWidget.hpp"

#include <algorithm>
#include <string>
#include <vector>

#include <imgui.h>

#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/world/civilizations/AgriculturalSystemCatalog.hpp"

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

bool containsId(const std::vector<std::string>& ids, const std::string& id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

bool isOrchardCrop(const std::string& id) {
    return id == "apple" || id == "pear" || id == "fig" || id == "almond" ||
           id == "carob" || id == "citrus-crop";
}

}  // namespace

AgricultureLabWidget::AgricultureLabWidget(
    CivilizationLabController* controller, RegenerateCallback regenerate,
    CameraCallback camera)
    : Widget("Historical Agriculture Lab", WidgetCategory::Scene),
      controller_(controller),
      regenerateCallback_(std::move(regenerate)),
      cameraCallback_(std::move(camera)) {
    open_ = false;
}

bool AgricultureLabWidget::drawEntryEditor() {
    auto* recipe = controller_->agriculture();
    if (!recipe || recipe->entries.empty()) return false;
    const size_t count = recipe->entries.size();
    if (controller_->selectedIndex() >= count)
        controller_->setSelectedIndex(count - 1);
    AgriculturalLandscapeConfig& entry =
        recipe->entries[controller_->selectedIndex()];
    const HistoricalDatabase& db = controller_->database();
    bool changed = false;

    ImGui::Text("Entries: %zu (side-by-side comparison)", count);
    for (size_t i = 0; i < count; ++i) {
        ImGui::PushID(static_cast<int>(i));
        const auto* diag = controller_->diagnostic(i);
        const auto& e = recipe->entries[i];
        const std::string label = "Entry " + std::to_string(i + 1) + "  " +
            (e.tradition.empty() ? e.systemId : e.tradition) + "  " +
            e.regionId + "  seed=" + std::to_string(e.seed) +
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
    changed |= comboIds("Agricultural Tradition", entry.tradition,
                        AgriculturalSystemCatalog::aliases());
    std::vector<std::string> terrains{"(system default)", "hillside", "valley",
                                      "plain", "mountain", "coastal", "volcanic"};
    std::string terrain = entry.terrainType.empty() ? "(system default)"
                                                    : entry.terrainType;
    if (comboIds("Terrain", terrain, terrains)) {
        entry.terrainType = terrain == "(system default)" ? "" : terrain;
        changed = true;
    }
    const char* layouts[] = {"(system default)", "terraces", "irregular", "strip",
                             "open-field", "grid", "alluvial", "montado",
                             "levadas"};
    int layoutIndex = 0;
    for (int i = 1; i < 9; ++i)
        if (entry.fieldLayout == layouts[i]) layoutIndex = i;
    if (ImGui::Combo("Field Layout", &layoutIndex, layouts, 9)) {
        entry.fieldLayout = layoutIndex == 0 ? "" : layouts[layoutIndex];
        changed = true;
    }
    if (ImGui::SliderFloat("Parcel Size Scale", &entry.parcelSizeScale, 0.25f,
                           4.0f, "%.2f"))
        changed = true;
    if (ImGui::SliderFloat("Crop Density", &entry.cropDensity, 0.05f, 1.0f,
                           "%.2f"))
        changed = true;
    if (ImGui::DragFloat("Width (m, 0 = system default)", &entry.width, 1.0f,
                         0.0f, 400.0f, "%.0f"))
        changed = true;
    if (ImGui::DragFloat("Depth (m, 0 = system default)", &entry.depth, 1.0f,
                         0.0f, 400.0f, "%.0f"))
        changed = true;
    if (ImGui::SliderFloat("Slope (deg, -1 = default)", &entry.slopeDeg, -1.0f,
                           30.0f, "%.1f"))
        changed = true;
    ImGui::Separator();
    ImGui::TextUnformatted("Water, orchard, vineyard and livestock");
    changed |= ImGui::Checkbox("Irrigation enabled", &entry.irrigationEnabled);
    changed |= ImGui::Checkbox("Orchard enabled", &entry.orchardEnabled);
    changed |= ImGui::Checkbox("Vineyard enabled", &entry.vineyardEnabled);
    changed |= ImGui::Checkbox("Livestock & pasture enabled",
                               &entry.livestockEnabled);
    ImGui::Separator();
    ImGui::TextUnformatted("Crops (empty = historical system palette)");
    if (ImGui::CollapsingHeader("Select Crops")) {
        ImGui::BeginChild("crop_list", ImVec2(0.0f, 130.0f), false);
        for (const auto& crop : db.crops) {
            bool on = containsId(entry.cropIds, crop.id);
            ImGui::PushID(crop.id.c_str());
            if (ImGui::Checkbox(crop.id.c_str(), &on)) {
                toggleId(entry.cropIds, crop.id, on);
                changed = true;
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    if (ImGui::Button("Clear Crop Selection (profile palette)")) {
        entry.cropIds.clear();
        changed = true;
    }
    if (ImGui::CollapsingHeader("Preferred Orchard Trees")) {
        ImGui::BeginChild("orchard_list", ImVec2(0.0f, 100.0f), false);
        for (const auto& crop : db.crops) {
            if (!isOrchardCrop(crop.id)) continue;
            bool on = containsId(entry.preferredTrees, crop.id);
            ImGui::PushID(("pref-" + crop.id).c_str());
            if (ImGui::Checkbox(crop.id.c_str(), &on)) {
                toggleId(entry.preferredTrees, crop.id, on);
                changed = true;
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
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
    changed |= ImGui::Checkbox("Include farm buildings",
                               &entry.includeFarmBuildings);
    changed |= ImGui::Checkbox("Include residential buildings",
                               &entry.includeResidentialBuildings);
    changed |= ImGui::Checkbox("Include boundaries", &entry.includeBoundaries);
    if (ImGui::InputScalar("Seed", ImGuiDataType_U64, &entry.seed, nullptr,
                           nullptr, "%llu"))
        changed = true;
    if (ImGui::Button("Reroll Seed (+1)")) {
        ++entry.seed;
        changed = true;
    }
    if (const auto* diag = controller_->selectedDiagnostic()) {
        ImGui::Separator();
        ImGui::Text("Resolved: system=%s region=%s period=%s year=%d",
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

void AgricultureLabWidget::render() {
    WindowGuard guard("Historical Agriculture Lab", &openFlag());
    if (!guard.visible()) return;
    if (!controller_ || !controller_->configured() ||
        controller_->kind() != CivilizationLabController::Kind::Agriculture) {
        ImGui::TextDisabled(
            "Historical Agriculture Lab is not active for this scene.");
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
