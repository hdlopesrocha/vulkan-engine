#include "src/ui/widgets/ArchitectureLabWidget.hpp"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include <imgui.h>

#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/world/civilizations/ArchitecturalStyleCatalog.hpp"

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

std::vector<std::string> regionIds(const HistoricalDatabase& db) {
    std::vector<std::string> out;
    for (const auto& r : db.regions) out.push_back(r.id);
    return out;
}
std::vector<std::string> periodIds(const HistoricalDatabase& db) {
    std::vector<std::string> out;
    for (const auto& p : db.periods) out.push_back(p.id);
    return out;
}
std::vector<std::string> styleIds(const HistoricalDatabase& db) {
    (void)db;
    return ArchitecturalStyleCatalog::supportedStyles();
}
std::vector<std::string> typologyIds(const HistoricalDatabase& db) {
    std::vector<std::string> out;
    for (const auto& t : db.typologies) out.push_back(t.id);
    return out;
}

}  // namespace

ArchitectureLabWidget::ArchitectureLabWidget(
    CivilizationLabController* controller, RegenerateCallback regenerate,
    CameraCallback camera)
    : Widget("Architecture Lab", WidgetCategory::Scene),
      controller_(controller),
      regenerateCallback_(std::move(regenerate)),
      cameraCallback_(std::move(camera)) {
    open_ = false;
}

bool ArchitectureLabWidget::drawEntryEditor() {
    auto* recipe = controller_->architecture();
    if (!recipe || recipe->entries.empty()) return false;
    const size_t count = recipe->entries.size();
    if (controller_->selectedIndex() >= count)
        controller_->setSelectedIndex(count - 1);
    ResidentialBuildingConfig& entry = recipe->entries[controller_->selectedIndex()];
    const HistoricalDatabase& db = controller_->database();
    bool changed = false;

    ImGui::Text("Entries: %zu (side-by-side comparison)", count);
    int selected = static_cast<int>(controller_->selectedIndex());
    if (ImGui::SliderInt("Active Entry", &selected, 0,
                         static_cast<int>(count) - 1)) {
        controller_->setSelectedIndex(static_cast<size_t>(selected));
    }
    for (size_t i = 0; i < count; ++i) {
        ImGui::PushID(static_cast<int>(i));
        const auto* diag = controller_->diagnostic(i);
        const auto& e = recipe->entries[i];
        const std::string label = "Entry " + std::to_string(i + 1) +
            "  " + e.regionId + "/" + e.styleId + "/" +
            e.typologyId + "  seed=" + std::to_string(e.seed) +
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

    const auto regions = regionIds(db);
    const auto periods = periodIds(db);
    const auto styles = styleIds(db);
    const auto typologies = typologyIds(db);
    changed |= comboIds("Region", entry.regionId, regions);
    changed |= comboIds("Period", entry.periodId, periods);
    changed |= comboIds("Architectural Style", entry.styleId, styles);
    changed |= comboIds("Building Typology", entry.typologyId, typologies);
    const char* roofOptions[] = {"(style default)", "gable", "hip", "flat", "thatch"};
    int roofIndex = 0;
    for (int i = 1; i < 5; ++i)
        if (entry.roofType == roofOptions[i]) roofIndex = i;
    if (ImGui::Combo("Roof Type", &roofIndex, roofOptions, 5)) {
        entry.roofType = roofIndex == 0 ? "" : roofOptions[roofIndex];
        changed = true;
    }
    if (ImGui::SliderInt("Floors (0 = style default)", &entry.floors, 0, 4))
        changed = true;
    if (ImGui::DragFloat("Width (m, 0 = auto)", &entry.width, 0.1f, 0.0f, 40.0f,
                         "%.2f"))
        changed = true;
    if (ImGui::DragFloat("Depth (m, 0 = auto)", &entry.depth, 0.1f, 0.0f, 40.0f,
                         "%.2f"))
        changed = true;
    if (ImGui::DragFloat("Wall Thickness (m, 0 = auto)", &entry.wallThickness,
                         0.01f, 0.0f, 1.5f, "%.2f"))
        changed = true;
    if (ImGui::SliderFloat("Roof Pitch (deg, -1 = auto)", &entry.roofPitchDeg,
                           -1.0f, 70.0f, "%.1f"))
        changed = true;
    if (ImGui::SliderInt("Detail Level", &entry.detailLevel, 0, 2))
        changed = true;
    if (ImGui::InputScalar("Seed", ImGuiDataType_U64, &entry.seed, nullptr,
                           nullptr, "%llu"))
        changed = true;
    if (ImGui::Button("Reroll Seed (+1)")) {
        ++entry.seed;
        changed = true;
    }
    ImGui::Separator();
    ImGui::TextUnformatted("Material & structure configuration");
    changed |= ImGui::Checkbox("Include interior", &entry.includeInterior);
    changed |= ImGui::Checkbox("Include outbuilding", &entry.includeOutbuilding);
    changed |= ImGui::Checkbox("Allow speculative evidence",
                               &entry.allowSpeculative);
    if (const auto* diag = controller_->selectedDiagnostic()) {
        ImGui::Text("Resolved: style=%s region=%s period=%s year=%d",
                    diag->resolvedStyleId.c_str(), diag->resolvedRegionId.c_str(),
                    diag->resolvedPeriodId.c_str(), diag->resolvedYear);
        std::string materials;
        for (const auto& m : diag->materialIds)
            materials += (materials.empty() ? "" : ", ") + m;
        ImGui::TextWrapped("Resolved material palette: %s",
                           materials.empty() ? "(none)" : materials.c_str());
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

void ArchitectureLabWidget::render() {
    WindowGuard guard("Architecture Lab", &openFlag());
    if (!guard.visible()) return;
    if (!controller_ || !controller_->configured() ||
        controller_->kind() != CivilizationLabController::Kind::Architecture) {
        ImGui::TextDisabled("Architecture Lab is not active for this scene.");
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
