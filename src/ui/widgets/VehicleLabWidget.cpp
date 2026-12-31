#include "src/ui/widgets/VehicleLabWidget.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <vector>

#include <imgui.h>

#include "src/ui/widgets/components/WindowGuard.hpp"

namespace {

const char* kSections[] = {
    "Overview",
    "Hierarchy",
    "Component & Transform",
    "Materials & Paint",
    "Inspection Modes & Views",
    "Interaction & Animation",
    "Vehicle Library",
    "Vehicle Creator",
    "Component Library",
};

bool inputString(const char* label, char* buffer, size_t capacity) {
    return ImGui::InputText(label, buffer, capacity);
}

} // namespace

VehicleLabWidget::VehicleLabWidget(VehicleLabController* controller,
                                   FocusCallback focusCallback,
                                   ViewCallback viewCallback)
    : Widget("Vehicle Lab", WidgetCategory::Scene, u8"\uf1b9"),
      controller_(controller),
      focusCallback_(std::move(focusCallback)),
      viewCallback_(std::move(viewCallback)) {
    open_ = false;
}

void VehicleLabWidget::setSection(int section) {
    section_ = std::clamp(section, 0, 8);
}

void VehicleLabWidget::render() {
    WindowGuard guard("Vehicle Lab", &openFlag());
    if (!guard.visible()) return;
    if (!controller_ || !controller_->configured()) {
        ImGui::TextDisabled("Vehicle Lab is not active for this scene.");
        return;
    }
    ImGui::Combo("Section", &section_, kSections,
                 static_cast<int>(sizeof(kSections) / sizeof(kSections[0])));
    ImGui::Separator();
    switch (section_) {
        case 0: renderOverview(); break;
        case 1: renderHierarchy(); break;
        case 2: renderComponent(); break;
        case 3: renderMaterials(); break;
        case 4: renderInspection(); break;
        case 5: renderInteraction(); break;
        case 6: renderLibrary(); break;
        case 7: renderCreator(); break;
        case 8: renderParts(); break;
        default: break;
    }
    if (!status_.empty()) {
        ImGui::Separator();
        ImGui::TextWrapped("%s", status_.c_str());
    }
}

void VehicleLabWidget::renderOverview() {
    const auto* active = controller_->activeInstance();
    if (!active) {
        ImGui::TextDisabled("No vehicle instance loaded.");
        return;
    }
    const VehicleAssembly& assembly = active->assembly;
    ImGui::Text("%s", active->label.c_str());
    ImGui::Text("Definition: %s (%s)", assembly.definitionId().c_str(),
                active->definition && active->definition->builtIn ? "built-in"
                                                                  : "user/custom");
    ImGui::Text("Category: %s   Variant: %s", assembly.category().c_str(),
                assembly.variant().c_str());
    ImGui::Text("Components: %zu   Visible leaves: %zu   Materials: %zu",
                assembly.componentCount(), assembly.visibleLeafCount(),
                assembly.materials().size());
    ImGui::Text("Instances: %zu   Active: %zu   Revision: %llu",
                controller_->instanceCount(), controller_->activeInstanceIndex() + 1,
                static_cast<unsigned long long>(controller_->revision()));
    std::string dimensionSummary;
    if (const geojson::Value* dims = VehicleCompatibility::findConfigValue(
            assembly.configuration(), "dimensions");
        dims && dims->isObject()) {
        for (const auto& [name, value] : dims->object) {
            if (value.type != geojson::Value::Type::Number) continue;
            char part[96];
            std::snprintf(part, sizeof(part), "%s%s=%.3g", dimensionSummary.empty() ? "" : "  ",
                          name.c_str(), value.number);
            dimensionSummary += part;
        }
    }
    if (!dimensionSummary.empty())
        ImGui::TextWrapped("Dimensions: %s", dimensionSummary.c_str());
    std::string drive;
    if (VehicleCompatibility::configString(assembly.configuration(),
                                            "driveLayout", drive))
        ImGui::Text("Drivetrain layout: %s", drive.c_str());
    ImGui::Separator();
    if (!controller_->error().empty())
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "Error: %s",
                           controller_->error().c_str());
    ImGui::TextDisabled("Use the sections above to inspect, isolate, animate, "
                        "customize and manage vehicles.");
}

void VehicleLabWidget::renderTree(int parentIndex, int depth) {
    if (!controller_) return;
    const auto* active = controller_->activeInstance();
    if (!active) return;
    const VehicleAssembly& assembly = active->assembly;
    for (int child : assembly.childIndices(parentIndex)) {
        const size_t index = static_cast<size_t>(child);
        const VehicleComponent* component = assembly.component(index);
        if (!component) continue;
        ImGui::PushID(child);
        bool visible = component->visible;
        if (ImGui::Checkbox("##visible", &visible)) {
            controller_->setVisible(index, visible);
        }
        ImGui::SameLine();
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow |
                                   ImGuiTreeNodeFlags_SpanAvailWidth;
        if (controller_->selectedIndex() == child)
            flags |= ImGuiTreeNodeFlags_Selected;
        if (component->isGroup() || assembly.childIndices(child).empty())
            flags |= ImGuiTreeNodeFlags_Leaf;
        const bool open = ImGui::TreeNodeEx(
            "##node", flags, "%s%s%s", component->isGroup() ? "[G] " : "",
            component->name.c_str(),
            assembly.effectiveVisible(index) ? "" : " (hidden)");
        if (ImGui::IsItemClicked()) controller_->select(child);
        if (open) {
            (void)depth;
            renderTree(child, depth + 1);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
}

void VehicleLabWidget::renderHierarchy() {
    const auto* active = controller_->activeInstance();
    if (!active) return;
    if (ImGui::Button("Select First Leaf")) {
        controller_->select(-1);
        for (size_t i = 0; i < active->assembly.componentCount(); ++i) {
            const VehicleComponent* c = active->assembly.component(i);
            if (c && !c->isGroup()) {
                controller_->select(static_cast<int>(i));
                break;
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Isolate Selected")) {
        controller_->setInspectionMode(
            VehicleLabController::InspectionMode::IsolateSelected);
    }
    ImGui::SameLine();
    if (ImGui::Button("Restore Complete")) {
        controller_->restoreCompleteVehicle();
    }
    ImGui::Separator();
    ImGui::BeginChild("vehicle_hierarchy", ImVec2(0.0f, 0.0f), false);
    renderTree(-1, 0);
    ImGui::EndChild();
}

void VehicleLabWidget::renderComponent() {
    auto* active = controller_->activeInstance();
    if (!active) return;
    const int selected = controller_->selectedIndex();
    const VehicleComponent* component =
        selected >= 0 ? active->assembly.component(static_cast<size_t>(selected))
                      : nullptr;
    if (!component) {
        ImGui::TextDisabled("Select a component in the Hierarchy section.");
        return;
    }
    VehicleComponent* editable =
        active->assembly.component(static_cast<size_t>(selected));
    ImGui::Text("%s", component->name.c_str());
    ImGui::TextDisabled("id: %s", component->id.c_str());
    ImGui::Text("Category: %s   Parent: %s",
                vehicleComponentCategoryName(component->category),
                component->parent.empty() ? "(vehicle)" : component->parent.c_str());
    ImGui::TextWrapped("Path: %s", active->assembly.componentPath(
                                       static_cast<size_t>(selected)).c_str());
    if (!component->part.empty())
        ImGui::Text("Part definition: %s", component->part.c_str());
    if (!component->slot.empty())
        ImGui::Text("Socket: %s", component->slot.c_str());
    bool visible = component->visible;
    if (ImGui::Checkbox("Visible", &visible))
        controller_->setVisible(static_cast<size_t>(selected), visible);
    ImGui::SameLine();
    bool enabled = component->enabled;
    if (ImGui::Checkbox("Enabled", &enabled))
        controller_->setEnabled(static_cast<size_t>(selected), enabled);
    ImGui::Text("Geometry: %s   Tile: %.3f m", component->geometry.summary().c_str(),
                component->tile);
    if (!component->isGroup()) {
        ImGui::Separator();
        glm::vec3 position = editable->position;
        if (ImGui::DragFloat3("Local Position", &position.x, 0.005f, -20.0f, 20.0f,
                              "%.3f"))
            controller_->setPosition(static_cast<size_t>(selected), position);
        glm::vec3 rotation = editable->rotationDeg;
        if (ImGui::DragFloat3("Local Rotation (deg)", &rotation.x, 0.25f, -360.0f,
                              360.0f, "%.2f"))
            controller_->setRotationDeg(static_cast<size_t>(selected), rotation);
        glm::vec3 scale = editable->scale;
        if (ImGui::DragFloat3("Local Scale", &scale.x, 0.005f, 0.01f, 10.0f, "%.3f"))
            controller_->setScale(static_cast<size_t>(selected), scale);
        const glm::vec3 worldPos =
            active->assembly.worldPosition(static_cast<size_t>(selected));
        ImGui::Text("World Position: %.3f, %.3f, %.3f", worldPos.x, worldPos.y,
                    worldPos.z);
        if (!component->anchors.empty()) {
            ImGui::Separator();
            ImGui::Text("Anchors:");
            for (const auto& [name, anchor] : component->anchors) {
                ImGui::BulletText("%s: %.3f, %.3f, %.3f", name.c_str(), anchor.x,
                                  anchor.y, anchor.z);
            }
        }
        if (component->hasPivot) {
            ImGui::Text("Pivot: %.3f, %.3f, %.3f  Axis: %.2f, %.2f, %.2f",
                        component->pivot.x, component->pivot.y, component->pivot.z,
                        component->pivotAxis.x, component->pivotAxis.y,
                        component->pivotAxis.z);
        }
        std::vector<const char*> materialNames;
        for (const VehicleMaterial& material : active->assembly.materials())
            materialNames.push_back(material.name.c_str());
        int currentMaterial = 0;
        for (size_t i = 0; i < active->assembly.materials().size(); ++i)
            if (active->assembly.materials()[i].name == component->material)
                currentMaterial = static_cast<int>(i);
        if (ImGui::Combo("Material Role", &currentMaterial, materialNames.data(),
                         static_cast<int>(materialNames.size()))) {
            controller_->setMaterial(
                static_cast<size_t>(selected),
                active->assembly.materials()[static_cast<size_t>(currentMaterial)]
                    .name);
        }
    }
    ImGui::Separator();
    if (ImGui::Button("Focus Selected") && focusCallback_) {
        glm::vec3 center(0.0f);
        float radius = 1.0f;
        if (controller_->componentBounds(static_cast<size_t>(selected), center,
                                         radius))
            focusCallback_(center, radius);
    }
    ImGui::SameLine();
    if (ImGui::Button("Isolate Selected")) {
        controller_->setInspectionMode(
            VehicleLabController::InspectionMode::IsolateSelected);
    }
}

void VehicleLabWidget::renderMaterials() {
    auto* active = controller_->activeInstance();
    if (!active) return;
    VehicleAssembly& assembly = active->assembly;
    VehicleMaterial* paint = assembly.material(assembly.paintMaterial());
    if (!paint) {
        ImGui::TextDisabled("No paint material.");
        return;
    }
    ImGui::Text("Paint role: %s", paint->name.c_str());
    glm::vec3 hsv = paint->hsv;
    bool paintChanged = false;
    paintChanged |= ImGui::SliderFloat("Paint Hue (deg)", &hsv.x, 0.0f, 360.0f,
                                       "%.1f");
    paintChanged |= ImGui::SliderFloat("Paint Saturation", &hsv.y, 0.0f, 1.0f,
                                       "%.2f");
    paintChanged |= ImGui::SliderFloat("Paint Value", &hsv.z, 0.0f, 1.0f,
                                       "%.2f");
    if (paintChanged) {
        hsv.x = std::clamp(hsv.x, 0.0f, 360.0f);
        hsv.y = std::clamp(hsv.y, 0.0f, 1.0f);
        hsv.z = std::clamp(hsv.z, 0.0f, 1.0f);
        controller_->setPaintHsv(hsv);
    }
    int base = paint->base;
    if (ImGui::SliderInt("Paint Material Base (0-112)", &base, 0, 112))
        controller_->setPaintBase(base);
    ImGui::Text("Rendering brush: %d %s", paint->brushIndex(),
                paint->procedural ? "(procedural)" : "(loaded)");
    if (ImGui::Button("Reset Paint")) {
        const VehicleMaterial* original = nullptr;
        if (active->definition)
            original = active->definition->findMaterial(assembly.paintMaterial());
        if (original) {
            controller_->setPaintHsv(original->hsv);
            controller_->setPaintBase(original->base);
        }
    }
    ImGui::Separator();
    ImGui::Text("All material roles:");
    for (const VehicleMaterial& material : assembly.materials()) {
        glm::vec3 color = material.hsv;
        ImGui::BulletText("%s  base=%d %s  hsv=(%.1f, %.2f, %.2f)  PBR r=%.2f m=%.2f%s",
                          material.name.c_str(), material.base,
                          material.procedural ? "proc" : "loaded", color.x,
                          color.y, color.z, material.roughness, material.metallic,
                          material.emissive ? " emissive" : "");
    }
}

void VehicleLabWidget::renderInspection() {
    inspectionMode_ = static_cast<int>(controller_->inspectionMode());
    std::vector<const char*> modeLabels;
    for (int i = 0; i < static_cast<int>(VehicleLabController::InspectionMode::Count);
         ++i) {
        modeLabels.push_back(VehicleLabController::inspectionModeName(
            static_cast<VehicleLabController::InspectionMode>(i)));
    }
    if (ImGui::Combo("Inspection Mode", &inspectionMode_, modeLabels.data(),
                     static_cast<int>(modeLabels.size()))) {
        controller_->setInspectionMode(
            static_cast<VehicleLabController::InspectionMode>(inspectionMode_));
    }
    if (ImGui::Button("Restore Complete Vehicle")) {
        controller_->restoreCompleteVehicle();
        inspectionMode_ =
            static_cast<int>(VehicleLabController::InspectionMode::Complete);
    }
    ImGui::Separator();
    ImGui::Text("Camera Viewpoints");
    viewPreset_ = std::clamp(
        viewPreset_, 0,
        static_cast<int>(VehicleLabController::ViewPreset::Count) - 1);
    if (ImGui::BeginCombo("View",
                          VehicleLabController::viewPresetName(
                              static_cast<VehicleLabController::ViewPreset>(
                                  viewPreset_)))) {
        for (int i = 0; i < static_cast<int>(VehicleLabController::ViewPreset::Count);
             ++i) {
            const bool selected = i == viewPreset_;
            if (ImGui::Selectable(
                    VehicleLabController::viewPresetName(
                        static_cast<VehicleLabController::ViewPreset>(i)),
                    selected))
                viewPreset_ = i;
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Go To View") && viewCallback_) {
        glm::vec3 position(0.0f), target(0.0f);
        if (controller_->viewPresetPose(
                static_cast<VehicleLabController::ViewPreset>(viewPreset_),
                position, target))
            viewCallback_(position, target);
    }
    ImGui::SameLine();
    if (ImGui::Button("Focus Selected") && focusCallback_) {
        glm::vec3 center(0.0f);
        float radius = 1.0f;
        if (controller_->focusBounds(center, radius))
            focusCallback_(center, radius);
    }
}

void VehicleLabWidget::renderInteraction() {
    ImGui::Text("Opening Panels");
    for (int i = 0; i < static_cast<int>(VehicleLabController::OpenablePanel::Count);
         ++i) {
        const auto panel = static_cast<VehicleLabController::OpenablePanel>(i);
        bool target = controller_->panelTarget(panel);
        if (ImGui::Checkbox(VehicleLabController::panelName(panel), &target))
            controller_->setPanelTarget(panel, target);
        ImGui::SameLine();
        ImGui::TextDisabled("open %.0f%%",
                            controller_->panelOpen(panel) * 100.0f);
    }
    ImGui::Separator();
    float wheel = controller_->wheelRotationDeg();
    if (ImGui::SliderFloat("Wheel Rotation (deg)", &wheel, -180.0f, 180.0f,
                           "%.1f"))
        controller_->setWheelRotationDeg(wheel);
    if (ImGui::Button("Rotate Wheels +15 deg"))
        controller_->rotateWheels(15.0f);
    ImGui::SameLine();
    if (ImGui::Button("Rotate Wheels -15 deg"))
        controller_->rotateWheels(-15.0f);
    float steer = controller_->steerDeg();
    if (ImGui::SliderFloat("Front Steering (deg)", &steer, -35.0f, 35.0f,
                           "%.1f"))
        controller_->setSteerDeg(steer);
    ImGui::Text("Steering wheel visual rotation: %.1f deg",
                controller_->steeringWheelDeg());
    if (ImGui::Button("Reset Interactions")) {
        controller_->resetInteractions();
    }
    ImGui::TextDisabled("Panel opening animates smoothly in the update loop; "
                        "wheel spin and steering update deterministically from "
                        "the closed baseline transforms.");
}

void VehicleLabWidget::renderLibrary() {
    auto definitions = controller_->vehicleLibrary().definitions();
    ImGui::Text("Vehicle Library (%zu definitions)", definitions.size());
    if (definitions.empty()) {
        ImGui::TextDisabled("No vehicle definitions loaded.");
        return;
    }
    selectedLibrary_ = std::clamp(selectedLibrary_, 0,
                                  static_cast<int>(definitions.size()) - 1);
    const auto& selectedDef = definitions[static_cast<size_t>(selectedLibrary_)];
    if (ImGui::BeginCombo(
            "Vehicle Definition",
            (selectedDef->name + "  [" + selectedDef->variant + "]").c_str())) {
        for (int i = 0; i < static_cast<int>(definitions.size()); ++i) {
            const auto& def = definitions[static_cast<size_t>(i)];
            const std::string label =
                def->name + "  [" + def->variant + "]" +
                (def->builtIn ? "  (built-in)" : "  (user)");
            if (ImGui::Selectable(label.c_str(), i == selectedLibrary_))
                selectedLibrary_ = i;
        }
        ImGui::EndCombo();
    }
    ImGui::Text("id: %s   category: %s   variant: %s",
                selectedDef->id.c_str(), selectedDef->category.c_str(),
                selectedDef->variant.c_str());
    if (!selectedDef->description.empty())
        ImGui::TextWrapped("%s", selectedDef->description.c_str());
    if (ImGui::Button("Load Into Active Instance")) {
        std::string error;
        if (controller_->loadVehicleIntoActive(selectedDef->id, &error))
            status_ = "Loaded " + selectedDef->name;
        else
            status_ = "Load failed: " + error;
        controller_->restoreCompleteVehicle();
    }
    ImGui::SameLine();
    if (ImGui::Button("Add Independent Instance")) {
        std::string error;
        const float xOffset = 2.6f + 2.4f * static_cast<float>(
            controller_->instanceCount() > 0
                ? controller_->instanceCount() - 1
                : 0);
        if (controller_->addInstanceFromLibrary(selectedDef->id,
                                                glm::vec3(xOffset, 0.0f, 0.0f),
                                                0.0f, &error))
            status_ = "Added instance: " + selectedDef->name;
        else
            status_ = "Add failed: " + error;
    }
    if (ImGui::Button("Delete Selected User Vehicle")) {
        std::string error;
        if (controller_->vehicleLibrary().isBuiltIn(selectedDef->id))
            status_ = "Built-in vehicles are protected from deletion.";
        else if (controller_->deleteUserVehicle(selectedDef->id, &error))
            status_ = "Deleted user vehicle " + selectedDef->id;
        else
            status_ = "Delete failed: " + error;
        selectedLibrary_ = 0;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload Libraries")) {
        std::string error;
        status_ = controller_->reloadLibraries(&error)
                      ? "Libraries reloaded."
                      : "Reload failed: " + error;
    }
    ImGui::Separator();
    ImGui::Text("Scene Instances (%zu)", controller_->instanceCount());
    selectedInstance_ = std::clamp(
        selectedInstance_, 0,
        std::max(0, static_cast<int>(controller_->instanceCount()) - 1));
    for (int i = 0; i < static_cast<int>(controller_->instanceCount()); ++i) {
        const auto* instance = controller_->instance(static_cast<size_t>(i));
        if (!instance) continue;
        const std::string label =
            instance->label + "  (" + instance->assembly.definitionId() + ")" +
            (instance->preview ? " [preview]" : "");
        if (ImGui::Selectable(label.c_str(),
                              i == static_cast<int>(controller_->activeInstanceIndex()))) {
            if (!instance->preview) controller_->setActiveInstance(
                static_cast<size_t>(i));
            selectedInstance_ = i;
        }
    }
    if (ImGui::Button("Remove Active Instance") &&
        controller_->instanceCount() > 0) {
        if (controller_->activeInstance()->preview)
            controller_->clearPartPreview();
        else
            controller_->removeActiveInstance();
        controller_->restoreCompleteVehicle();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset Active To Definition")) {
        status_ = controller_->resetActiveToDefinition()
                      ? "Reset active vehicle to its definition."
                      : "Reset failed: no active definition.";
    }
}

void VehicleLabWidget::renderCreator() {
    auto* active = controller_->activeInstance();
    if (!active) return;
    ImGui::Text("Active: %s  (%s)", active->assembly.name().c_str(),
                active->assembly.definitionId().c_str());
    ImGui::TextDisabled("Built-in definitions are never modified in place; "
                        "saving creates or updates a user definition.");
    inputString("Rename Buffer", renameBuffer_, sizeof(renameBuffer_));
    if (ImGui::Button("Rename Active")) {
        if (controller_->renameActive(renameBuffer_))
            status_ = "Renamed active vehicle.";
    }
    ImGui::SameLine();
    if (ImGui::Button("Save Active User Definition")) {
        std::string error;
        status_ = controller_->saveActiveUser(&error)
                      ? "Saved user definition."
                      : "Save failed: " + error;
    }
    ImGui::Separator();
    ImGui::Text("Create / Save As New");
    inputString("New Vehicle Name", newVehicleName_, sizeof(newVehicleName_));
    auto builtins = controller_->vehicleLibrary().builtinDefinitions();
    if (!builtins.empty()) {
        templateVehicle_ = std::clamp(templateVehicle_, 0,
                                      static_cast<int>(builtins.size()) - 1);
        if (ImGui::BeginCombo("Template",
                              builtins[static_cast<size_t>(templateVehicle_)]->name.c_str())) {
            for (int i = 0; i < static_cast<int>(builtins.size()); ++i) {
                const auto& def = builtins[static_cast<size_t>(i)];
                if (ImGui::Selectable(def->name.c_str(), i == templateVehicle_))
                    templateVehicle_ = i;
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("Create Custom Vehicle From Template")) {
            std::string error;
            if (controller_->beginCustomization(
                    builtins[static_cast<size_t>(templateVehicle_)]->id,
                    newVehicleName_, &error)) {
                status_ = "Created editable custom vehicle (not saved yet).";
                controller_->restoreCompleteVehicle();
            } else {
                status_ = "Create failed: " + error;
            }
        }
    }
    if (ImGui::Button("Save Active As New User Vehicle")) {
        std::string error;
        status_ = controller_->saveActiveAsNewUser(newVehicleName_, &error)
                      ? "Saved new user vehicle."
                      : "Save As failed: " + error;
    }
    ImGui::Separator();
    ImGui::Text("Saved User Vehicles: %zu   Built-in Vehicles: %zu",
                controller_->vehicleLibrary().userDefinitions().size(),
                controller_->vehicleLibrary().builtinDefinitions().size());
    if (ImGui::Button("Restore Complete Vehicle Visibility & Interactions")) {
        controller_->restoreCompleteVehicle();
        status_ = "Restored complete vehicle visibility and interactions.";
    }
}

void VehicleLabWidget::renderParts() {
    auto* active = controller_->activeInstance();
    if (!active) return;
    const auto& library = controller_->partLibrary();
    ImGui::Text("Component Library (%zu definitions)", library.parts().size());
    const auto categories = library.categories();
    std::vector<const char*> categoryLabels;
    categoryLabels.push_back("All Categories");
    for (const std::string& category : categories)
        categoryLabels.push_back(category.c_str());
    partCategory_ = std::clamp(partCategory_, 0,
                               static_cast<int>(categoryLabels.size()) - 1);
    if (ImGui::Combo("Category", &partCategory_, categoryLabels.data(),
                     static_cast<int>(categoryLabels.size()))) {
        selectedPart_ = 0;
    }
    inputString("Search", search_, sizeof(search_));
    ImGui::Checkbox("Compatible Only", &compatibleOnly_);
    const std::string category =
        partCategory_ == 0 ? std::string() : categories[static_cast<size_t>(partCategory_ - 1)];
    const auto filtered = library.browse(search_, category, &active->assembly,
                                         compatibleOnly_);
    if (filtered.empty()) {
        ImGui::TextDisabled("No components match the filter.");
        if (ImGui::Button("Reload Part Library")) {
            std::string error;
            status_ = controller_->partLibrary().loadDefault(&error)
                          ? "Part library reloaded."
                          : "Part reload failed: " + error;
        }
        return;
    }
    selectedPart_ = std::clamp(selectedPart_, 0,
                               static_cast<int>(filtered.size()) - 1);
    const VehiclePartDefinition* part = filtered[static_cast<size_t>(selectedPart_)];
    ImGui::BeginChild("part_list", ImVec2(0.0f, 150.0f), true);
    for (int i = 0; i < static_cast<int>(filtered.size()); ++i) {
        const VehiclePartDefinition* candidate = filtered[static_cast<size_t>(i)];
        const VehicleCompatibilityResult compat =
            VehicleCompatibility::check(*candidate, active->assembly);
        const std::string label = candidate->name + "  [" + candidate->category +
                                  (compat.compatible ? "" : " - incompatible") + "]" +
                                  (candidate->builtIn ? " (built-in)" : " (user)");
        if (ImGui::Selectable(label.c_str(), i == selectedPart_))
            selectedPart_ = i;
    }
    ImGui::EndChild();
    ImGui::Text("%s", part->name.c_str());
    ImGui::TextDisabled("id: %s   v%s   %s / %s", part->id.c_str(),
                        part->version.c_str(), part->category.c_str(),
                        part->subcategory.c_str());
    ImGui::TextWrapped("%s", part->description.c_str());
    const VehicleCompatibilityResult compatibility =
        VehicleCompatibility::check(*part, active->assembly);
    if (compatibility.compatible)
        ImGui::TextColored(ImVec4(0.45f, 0.9f, 0.5f, 1.0f),
                           "Compatible with %s", active->assembly.category().c_str());
    else
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "Incompatible: %s",
                           compatibility.reason.c_str());
    ImGui::Text("Slots: %s   Variants: %zu", controller_->partSlotSummary(part->id).c_str(),
                part->variantNames().size());
    const auto variants = part->variantNames();
    std::vector<const char*> variantLabels;
    variantLabels.push_back("Default");
    for (const std::string& variant : variants) variantLabels.push_back(variant.c_str());
    variant_ = std::clamp(variant_, 0,
                          static_cast<int>(variantLabels.size()) - 1);
    ImGui::Combo("Variant", &variant_, variantLabels.data(),
                 static_cast<int>(variantLabels.size()));
    const std::string variantName =
        variant_ == 0 ? std::string() : variants[static_cast<size_t>(variant_ - 1)];
    const auto sockets = controller_->socketNames();
    std::vector<std::string> matchingSockets;
    for (const std::string& socketName : sockets)
        if (part->supportsSlot(socketName)) matchingSockets.push_back(socketName);
    if (!matchingSockets.empty()) {
        socket_ = std::clamp(socket_, 0,
                             static_cast<int>(matchingSockets.size()) - 1);
        std::vector<const char*> socketLabels;
        for (const std::string& socketName : matchingSockets)
            socketLabels.push_back(socketName.c_str());
        ImGui::Combo("Socket", &socket_, socketLabels.data(),
                     static_cast<int>(socketLabels.size()));
        const VehicleCompatibilityResult socketCheck =
            controller_->canApplyPart(
                part->id, matchingSockets[static_cast<size_t>(socket_)]);
        if (!socketCheck.compatible)
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s",
                               socketCheck.reason.c_str());
        if (ImGui::Button("Apply To Socket")) {
            std::string error;
            status_ = controller_->applyPart(
                          part->id, variantName,
                          matchingSockets[static_cast<size_t>(socket_)], &error)
                          ? "Installed " + part->name + " into " +
                                matchingSockets[static_cast<size_t>(socket_)]
                          : "Install failed: " + error;
        }
        ImGui::SameLine();
    }
    if (ImGui::Button("Apply To Matching Sockets")) {
        std::string error;
        status_ = controller_->applyPartToMatchingSockets(part->id, variantName,
                                                          &error)
                      ? "Installed " + part->name + " into matching sockets."
                      : "Install failed: " + error;
    }
    ImGui::SameLine();
    if (ImGui::Button("Preview Part")) {
        std::string error;
        status_ = controller_->previewPart(part->id, variantName, &error)
                      ? "Part preview added beside the active vehicle."
                      : "Preview failed: " + error;
    }
    ImGui::SameLine();
    if (controller_->hasPartPreview() && ImGui::Button("Close Preview"))
        controller_->clearPartPreview();
    ImGui::Separator();
    ImGui::Text("Installed parts on active vehicle:");
    std::set<std::string> installedParts;
    for (const VehicleComponent& c : active->assembly.components())
        if (!c.part.empty()) installedParts.insert(c.part + " @ " + c.slot);
    for (const std::string& installed : installedParts)
        ImGui::BulletText("%s", installed.c_str());
    ImGui::Separator();
    ImGui::Text("Manage Component Definition");
    if (lastPartId_ != part->id) {
        lastPartId_ = part->id;
        std::snprintf(partNameBuffer_, sizeof(partNameBuffer_), "%s",
                      part->name.c_str());
        std::snprintf(partDescriptionBuffer_, sizeof(partDescriptionBuffer_), "%s",
                      part->description.c_str());
    }
    if (!part->builtIn) {
        inputString("Part Name", partNameBuffer_, sizeof(partNameBuffer_));
        inputString("Part Description", partDescriptionBuffer_,
                    sizeof(partDescriptionBuffer_));
        if (ImGui::Button("Save Part Metadata")) {
            VehiclePartDefinition copy = *part;
            copy.name = partNameBuffer_;
            copy.description = partDescriptionBuffer_;
            std::string error;
            status_ = controller_->partLibrary().saveUserPart(copy, nullptr, &error)
                          ? "Saved part metadata."
                          : "Save failed: " + error;
        }
        ImGui::SameLine();
        if (ImGui::Button("Delete User Part")) {
            std::string error;
            status_ = controller_->partLibrary().deleteUserPart(part->id, &error)
                          ? "Deleted user part " + part->id
                          : "Delete failed: " + error;
            lastPartId_.clear();
        }
        ImGui::TextDisabled("User part: %s", part->sourcePath.c_str());
    } else {
        if (ImGui::Button("Duplicate Built-in As User Part")) {
            VehiclePartDefinition copy = *part;
            copy.builtIn = false;
            copy.id = part->id + ".user";
            copy.name = part->name + " (User Copy)";
            copy.sourcePath.clear();
            std::string error;
            status_ = controller_->partLibrary().saveUserPart(copy, nullptr, &error)
                          ? "Duplicated part as " + copy.id
                          : "Duplicate failed: " + error;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Built-in parts are protected from deletion.");
    }
}
