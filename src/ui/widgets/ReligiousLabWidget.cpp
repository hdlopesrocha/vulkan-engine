#include "src/ui/widgets/ReligiousLabWidget.hpp"

#include <string>
#include <vector>

#include <imgui.h>

#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/world/civilizations/ReligiousTradition.hpp"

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

}  // namespace

ReligiousLabWidget::ReligiousLabWidget(CivilizationLabController* controller,
                                       RegenerateCallback regenerate,
                                       CameraCallback camera)
    : Widget("Religious Architecture Lab", WidgetCategory::Scene),
      controller_(controller),
      regenerateCallback_(std::move(regenerate)),
      cameraCallback_(std::move(camera)) {
    open_ = false;
}

bool ReligiousLabWidget::drawEntryEditor() {
    auto* recipe = controller_->religious();
    if (!recipe || recipe->entries.empty()) return false;
    const size_t count = recipe->entries.size();
    if (controller_->selectedIndex() >= count)
        controller_->setSelectedIndex(count - 1);
    ReligiousBuildingConfig& entry = recipe->entries[controller_->selectedIndex()];
    const HistoricalDatabase& db = controller_->database();
    bool changed = false;

    ImGui::Text("Entries: %zu (side-by-side comparison)", count);
    for (size_t i = 0; i < count; ++i) {
        ImGui::PushID(static_cast<int>(i));
        const auto* diag = controller_->diagnostic(i);
        const auto& e = recipe->entries[i];
        const std::string label = "Entry " + std::to_string(i + 1) + "  " +
            e.regionId + "/" + e.styleId + "/" + e.typologyId +
            "  seed=" + std::to_string(e.seed) +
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
    changed |= comboIds("Architectural Style", entry.styleId, idsFrom(db.styles));
    changed |= comboIds("Typology", entry.typologyId, idsFrom(db.typologies));
    std::vector<std::string> traditions;
    for (int i = 0; i < static_cast<int>(ReligiousTradition::Count); ++i)
        traditions.push_back(religiousTraditionName(static_cast<ReligiousTradition>(i)));
    std::string traditionName = religiousTraditionName(entry.tradition);
    if (comboIds("Religious Tradition", traditionName, traditions)) {
        entry.tradition = religiousTraditionFromName(traditionName);
        changed = true;
    }
    ImGui::Separator();
    ImGui::TextUnformatted("Structural configuration");
    if (ImGui::SliderInt("Tower Count (-1 = profile)", &entry.towers, -1, 4))
        changed = true;
    if (ImGui::SliderInt("Nave Bays (0 = profile)", &entry.naveBays, 0, 12))
        changed = true;
    if (ImGui::SliderInt("Aisles (-1 = profile)", &entry.aisles, -1, 2))
        changed = true;
    changed |= ImGui::Checkbox("Transept", &entry.transept);
    changed |= ImGui::Checkbox("Choir", &entry.choir);
    changed |= ImGui::Checkbox("Dome", &entry.dome);
    changed |= ImGui::Checkbox("Monastery complex", &entry.monastery);
    changed |= ImGui::Checkbox("Cloister", &entry.cloister);
    changed |= ImGui::Checkbox("Crypt", &entry.crypt);
    ImGui::Separator();
    ImGui::TextUnformatted("Nave dimensions");
    if (ImGui::DragFloat("Nave Width (m, 0 = auto)", &entry.width, 0.1f, 0.0f,
                         24.0f, "%.2f"))
        changed = true;
    if (ImGui::DragFloat("Nave Length (m, 0 = auto)", &entry.length, 0.2f, 0.0f,
                         120.0f, "%.2f"))
        changed = true;
    if (ImGui::DragFloat("Nave Height (m, 0 = auto)", &entry.naveHeight, 0.1f,
                         0.0f, 40.0f, "%.2f"))
        changed = true;
    if (ImGui::SliderFloat("Decoration Density (-1 = auto)",
                           &entry.decorationDensity, -1.0f, 1.0f, "%.2f"))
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
    ImGui::TextUnformatted("Material & interior configuration");
    changed |= ImGui::Checkbox("Include interior", &entry.includeInterior);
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

void ReligiousLabWidget::render() {
    WindowGuard guard("Religious Architecture Lab", &openFlag());
    if (!guard.visible()) return;
    if (!controller_ || !controller_->configured() ||
        controller_->kind() != CivilizationLabController::Kind::Religious) {
        ImGui::TextDisabled(
            "Religious Architecture Lab is not active for this scene.");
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
    ImGui::Separator();
    if (ImGui::Button("Frame Selected") && cameraCallback_)
        cameraCallback_(0);
    ImGui::SameLine();
    if (ImGui::Button("Frame All") && cameraCallback_)
        cameraCallback_(1);
    ImGui::SameLine();
    if (ImGui::Button("Exterior") && cameraCallback_)
        cameraCallback_(2);
    ImGui::SameLine();
    if (ImGui::Button("Interior") && cameraCallback_)
        cameraCallback_(3);
    if (!status_.empty()) {
        ImGui::Separator();
        ImGui::TextWrapped("%s", status_.c_str());
    }
}
