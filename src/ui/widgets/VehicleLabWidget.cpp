#include "src/ui/widgets/VehicleLabWidget.hpp"

#include <algorithm>
#include <cfloat>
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
    ImGui::SetNextItemWidth(-FLT_MIN);
    return ImGui::InputText(label, buffer, capacity);
}

bool wideLayout() {
    // Only pair short controls when there is genuinely room for both; the
    // default 400 px panel content width stacks controls so no label or action
    // is clipped.
    return ImGui::GetContentRegionAvail().x >= 520.0f;
}

void sameLineWhenWide(bool wide) {
    if (wide) ImGui::SameLine();
}

const char* creatorStateLabel(VehicleLabController::CreatorBuildState state) {
    switch (state) {
        case VehicleLabController::CreatorBuildState::Idle: return "Idle";
        case VehicleLabController::CreatorBuildState::Pending: return "Pending";
        case VehicleLabController::CreatorBuildState::Rebuilding: return "Rebuilding";
        case VehicleLabController::CreatorBuildState::Ready: return "Ready";
        case VehicleLabController::CreatorBuildState::Error: return "Error";
    }
    return "Idle";
}

ImVec4 creatorStateColor(VehicleLabController::CreatorBuildState state) {
    switch (state) {
        case VehicleLabController::CreatorBuildState::Ready:
            return ImVec4(0.45f, 0.90f, 0.52f, 1.0f);
        case VehicleLabController::CreatorBuildState::Error:
            return ImVec4(1.0f, 0.42f, 0.34f, 1.0f);
        case VehicleLabController::CreatorBuildState::Pending:
        case VehicleLabController::CreatorBuildState::Rebuilding:
            return ImVec4(0.98f, 0.78f, 0.32f, 1.0f);
        default:
            return ImVec4(0.65f, 0.68f, 0.72f, 1.0f);
    }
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

void VehicleLabWidget::framePreview() {
    if (!controller_ || !viewCallback_) return;
    glm::vec3 position(0.0f), target(0.0f);
    if (controller_->viewPresetPose(
            VehicleLabController::ViewPreset::Preview, position, target))
        viewCallback_(position, target);
}

void VehicleLabWidget::renderStatusFooter() {
    if (status_.empty() && controller_) {
        const auto info = controller_->creatorStatus();
        if (info.state == VehicleLabController::CreatorBuildState::Pending ||
            info.state == VehicleLabController::CreatorBuildState::Rebuilding)
            status_ = info.message;
    }
    if (!status_.empty()) {
        ImGui::Separator();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(status_.c_str());
        ImGui::PopTextWrapPos();
    }
}

void VehicleLabWidget::render() {
    // Responsive, bounded panel: never grows over the viewport and never
    // clips controls; content scrolls inside the section body.
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    const float maxW = std::max(300.0f, std::min(470.0f, display.x - 16.0f));
    const float maxH = std::max(300.0f, std::min(760.0f, display.y - 16.0f));
    ImGui::SetNextWindowSize(
        ImVec2(std::min(400.0f, display.x * 0.42f),
               std::min(640.0f, display.y - 24.0f)),
        ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(std::min(330.0f, maxW), std::min(340.0f, maxH)),
        ImVec2(maxW, maxH));
    WindowGuard guard("Vehicle Lab", &openFlag());
    if (!guard.visible()) return;
    if (!controller_ || !controller_->configured()) {
        ImGui::TextDisabled("Vehicle Lab is not active for this scene.");
        return;
    }
    const ImVec2 available = ImGui::GetContentRegionAvail();
    ImGui::SetNextItemWidth(std::max(180.0f, available.x - 70.0f));
    ImGui::Combo("Section", &section_, kSections,
                 static_cast<int>(sizeof(kSections) / sizeof(kSections[0])));
    if (controller_->creatorBusy()) {
        ImGui::SameLine();
        ImGui::TextColored(creatorStateColor(
                               controller_->creatorStatus().state),
                           "...");
    }
    ImGui::Separator();
    const float footerHeight = status_.empty() ? 8.0f : 46.0f;
    const float bodyHeight = std::max(120.0f, ImGui::GetContentRegionAvail().y -
                                                    footerHeight);
    ImGui::BeginChild("vehicle_lab_section_body",
                      ImVec2(0.0f, bodyHeight), false,
                      ImGuiWindowFlags_AlwaysVerticalScrollbar);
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
    ImGui::EndChild();
    renderStatusFooter();
}

void VehicleLabWidget::renderOverview() {
    const auto* active = controller_->activeInstance();
    if (!active) {
        ImGui::TextDisabled("No vehicle instance loaded.");
        return;
    }
    const VehicleAssembly& assembly = active->assembly;
    const bool builtIn = active->definition && active->definition->builtIn;
    ImGui::TextWrapped("%s", active->label.c_str());
    ImGui::TextWrapped("Definition: %s [%s]%s", assembly.definitionId().c_str(),
                       builtIn ? "built-in (protected)" : "user/custom",
                       controller_->isActiveDirty() ? "  *unsaved*" : "");
    ImGui::TextWrapped("Category: %s   Variant: %s", assembly.category().c_str(),
                       assembly.variant().c_str());
    ImGui::TextWrapped("Components: %zu   Visible leaves: %zu   Materials: %zu",
                       assembly.componentCount(), assembly.visibleLeafCount(),
                       assembly.materials().size());
    ImGui::TextWrapped("Instances: %zu   Active: %zu   Revision: %llu",
                       controller_->instanceCount(),
                       controller_->activeInstanceIndex() + 1,
                       static_cast<unsigned long long>(controller_->revision()));
    glm::vec3 center(0.0f);
    float radius = 0.0f;
    if (controller_->vehicleBounds(center, radius))
        ImGui::TextWrapped("Framed bounds: centre (%.2f, %.2f, %.2f), radius %.2f m",
                           center.x, center.y, center.z, radius);
    VehicleParametricRecipe recipe;
    if (controller_->activeRecipe(recipe)) {
        ImGui::Separator();
        ImGui::TextWrapped("Parametric recipe: L %.2f m  W %.2f m  H %.2f m  WB %.2f m",
                           recipe.length(), recipe.width, recipe.height,
                           recipe.wheelbase);
        ImGui::TextWrapped("Tracks F/R %.2f / %.2f m  clearance %.2f m  wheel R %.2f m  tyre W %.2f m",
                           recipe.frontTrack, recipe.rearTrack,
                           recipe.groundClearance, recipe.wheelRadius,
                           recipe.tireWidth);
    }
    std::string dimensionSummary;
    if (const geojson::Value* dims = VehicleCompatibility::findConfigValue(
            assembly.configuration(), "dimensions");
        dims && dims->isObject()) {
        for (const auto& [name, value] : dims->object) {
            if (value.type != geojson::Value::Type::Number) continue;
            char part[96];
            std::snprintf(part, sizeof(part), "%s%s=%.3g",
                          dimensionSummary.empty() ? "" : "  ",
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
    if (!controller_->activeIncompatibilities().empty()) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.3f, 1.0f),
                           "Part compatibility warnings:");
        for (const std::string& warning : controller_->activeIncompatibilities())
            ImGui::BulletText("%s", warning.c_str());
    }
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
    const bool wide = wideLayout();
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
    sameLineWhenWide(wide);
    if (ImGui::Button("Isolate Selected")) {
        controller_->setInspectionMode(
            VehicleLabController::InspectionMode::IsolateSelected);
    }
    sameLineWhenWide(wide);
    if (ImGui::Button("Restore Complete")) {
        controller_->restoreCompleteVehicle();
    }
    ImGui::Separator();
    ImGui::BeginChild("vehicle_hierarchy", ImVec2(0.0f, 0.0f), true);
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
        ImGui::TextWrapped("Select a component in the Hierarchy section.");
        return;
    }
    VehicleComponent* editable =
        active->assembly.component(static_cast<size_t>(selected));
    ImGui::TextWrapped("%s", component->name.c_str());
    ImGui::TextDisabled("id: %s", component->id.c_str());
    ImGui::TextWrapped("Category: %s   Parent: %s",
                       vehicleComponentCategoryName(component->category),
                       component->parent.empty() ? "(vehicle)"
                                                 : component->parent.c_str());
    ImGui::TextWrapped("Path: %s", active->assembly.componentPath(
                                       static_cast<size_t>(selected)).c_str());
    if (!component->part.empty())
        ImGui::TextWrapped("Part definition: %s", component->part.c_str());
    if (!component->slot.empty())
        ImGui::TextWrapped("Socket: %s", component->slot.c_str());
    bool visible = component->visible;
    if (ImGui::Checkbox("Visible", &visible))
        controller_->setVisible(static_cast<size_t>(selected), visible);
    ImGui::SameLine();
    bool enabled = component->enabled;
    if (ImGui::Checkbox("Enabled", &enabled))
        controller_->setEnabled(static_cast<size_t>(selected), enabled);
    ImGui::TextWrapped("Geometry: %s   Tile: %.3f m",
                       component->geometry.summary().c_str(), component->tile);
    if (!component->isGroup()) {
        ImGui::Separator();
        glm::vec3 position = editable->position;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::DragFloat3("Local Position (m)", &position.x, 0.005f, -20.0f,
                              20.0f, "%.3f"))
            controller_->setPosition(static_cast<size_t>(selected), position);
        glm::vec3 rotation = editable->rotationDeg;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::DragFloat3("Local Rotation (deg)", &rotation.x, 0.25f,
                              -360.0f, 360.0f, "%.2f"))
            controller_->setRotationDeg(static_cast<size_t>(selected), rotation);
        glm::vec3 scale = editable->scale;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::DragFloat3("Local Scale (x)", &scale.x, 0.005f, 0.01f, 10.0f,
                              "%.3f"))
            controller_->setScale(static_cast<size_t>(selected), scale);
        const glm::vec3 worldPos =
            active->assembly.worldPosition(static_cast<size_t>(selected));
        ImGui::TextWrapped("World Position: %.3f, %.3f, %.3f", worldPos.x,
                           worldPos.y, worldPos.z);
        if (!component->anchors.empty()) {
            ImGui::Separator();
            ImGui::Text("Anchors:");
            for (const auto& [name, anchor] : component->anchors)
                ImGui::BulletText("%s: %.3f, %.3f, %.3f", name.c_str(),
                                  anchor.x, anchor.y, anchor.z);
        }
        if (component->hasPivot)
            ImGui::TextWrapped("Pivot: %.3f, %.3f, %.3f  Axis: %.2f, %.2f, %.2f",
                               component->pivot.x, component->pivot.y,
                               component->pivot.z, component->pivotAxis.x,
                               component->pivotAxis.y, component->pivotAxis.z);
        std::vector<const char*> materialNames;
        for (const VehicleMaterial& material : active->assembly.materials())
            materialNames.push_back(material.name.c_str());
        int currentMaterial = 0;
        for (size_t i = 0; i < active->assembly.materials().size(); ++i)
            if (active->assembly.materials()[i].name == component->material)
                currentMaterial = static_cast<int>(i);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::Combo("Material Role", &currentMaterial,
                         materialNames.data(),
                         static_cast<int>(materialNames.size()))) {
            controller_->setMaterial(
                static_cast<size_t>(selected),
                active->assembly.materials()[static_cast<size_t>(currentMaterial)]
                    .name);
        }
    }
    ImGui::Separator();
    const bool wide = wideLayout();
    if (ImGui::Button("Focus Selected") && focusCallback_) {
        glm::vec3 center(0.0f);
        float radius = 1.0f;
        if (controller_->componentBounds(static_cast<size_t>(selected), center,
                                         radius))
            focusCallback_(center, radius);
    }
    sameLineWhenWide(wide);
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
    ImGui::TextWrapped("Paint role: %s", paint->name.c_str());
    ImGui::TextDisabled("Automotive PBR: albedo, metallic base, roughness, "
                        "dielectric clearcoat, IOR/Fresnel, glass transmission.");
    glm::vec3 albedo = paint->albedo;
    if (ImGui::ColorEdit3("Paint Albedo (linear RGB)", &albedo.x)) {
        albedo = glm::clamp(albedo, glm::vec3(0.0f), glm::vec3(1.0f));
        controller_->setPaintColor(albedo);
    }
    glm::vec3 hsv = paint->hsv;
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("Paint Hue (deg)", &hsv.x, 0.0f, 360.0f, "%.1f")) {
        controller_->setPaintHsv(hsv);
    }
    float roughness = paint->roughness;
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("Base Roughness (0-1)", &roughness, 0.02f, 1.0f,
                           "%.2f"))
        controller_->setPaintPbr(roughness, paint->metallic, paint->clearcoat,
                                 paint->clearcoatRoughness);
    float metallic = paint->metallic;
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("Metallic Pigment (0-1)", &metallic, 0.0f, 1.0f,
                           "%.2f"))
        controller_->setPaintPbr(paint->roughness, metallic, paint->clearcoat,
                                 paint->clearcoatRoughness);
    float clearcoat = paint->clearcoat;
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("Clearcoat Weight (0-1)", &clearcoat, 0.0f, 1.0f,
                           "%.2f"))
        controller_->setPaintPbr(paint->roughness, paint->metallic, clearcoat,
                                 paint->clearcoatRoughness);
    float coatRough = paint->clearcoatRoughness;
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("Clearcoat Roughness (0-1)", &coatRough, 0.02f, 1.0f,
                           "%.2f"))
        controller_->setPaintPbr(paint->roughness, paint->metallic,
                                 paint->clearcoat, coatRough);
    ImGui::TextDisabled("Micro variation %.2f · IOR %.2f · F0 %.3f",
                        paint->microVariation, paint->ior,
                        paint->dielectricF0());
    if (ImGui::Button("Reset Paint To Definition")) {
        const VehicleMaterial* original = nullptr;
        if (active->definition)
            original = active->definition->findMaterial(assembly.paintMaterial());
        if (original)
            controller_->setMaterialAppearance(
                paint->name, original->albedo, original->roughness,
                original->metallic, original->clearcoat,
                original->clearcoatRoughness, original->transmission,
                original->ior, original->microVariation);
    }
    ImGui::Separator();
    ImGui::Text("Material Roles (select to edit)");
    const int materialCount = static_cast<int>(assembly.materials().size());
    selectedMaterial_ = std::clamp(selectedMaterial_, 0,
                                   std::max(0, materialCount - 1));
    std::vector<const char*> names;
    for (const VehicleMaterial& m : assembly.materials())
        names.push_back(m.name.c_str());
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::Combo("Role", &selectedMaterial_, names.data(), materialCount);
    if (selectedMaterial_ >= 0 && selectedMaterial_ < materialCount) {
        VehicleMaterial& m = assembly.materials()[static_cast<size_t>(selectedMaterial_)];
        ImGui::TextWrapped("%s: albedo=(%.3f, %.3f, %.3f) rough %.2f metal %.2f "
                           "coat %.2f/%.2f IOR %.2f trans %.2f%s",
                           m.name.c_str(), m.albedo.x, m.albedo.y, m.albedo.z,
                           m.roughness, m.metallic, m.clearcoat,
                           m.clearcoatRoughness, m.ior, m.transmission,
                           m.emissive ? " emissive" : "");
        float transmission = m.transmission;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::SliderFloat("Transmission (0-1)", &transmission, 0.0f, 1.0f,
                               "%.2f")) {
            controller_->setMaterialAppearance(
                m.name, m.albedo, m.roughness, m.metallic, m.clearcoat,
                m.clearcoatRoughness, transmission, m.ior, m.microVariation);
        }
        float roleRough = m.roughness;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::SliderFloat("Role Roughness (0-1)", &roleRough, 0.02f, 1.0f,
                               "%.2f")) {
            controller_->setMaterialAppearance(
                m.name, m.albedo, roleRough, m.metallic, m.clearcoat,
                m.clearcoatRoughness, m.transmission, m.ior, m.microVariation);
        }
        float roleMetal = m.metallic;
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::SliderFloat("Role Metallic (0-1)", &roleMetal, 0.0f, 1.0f,
                               "%.2f")) {
            controller_->setMaterialAppearance(
                m.name, m.albedo, m.roughness, roleMetal, m.clearcoat,
                m.clearcoatRoughness, m.transmission, m.ior, m.microVariation);
        }
    }
    ImGui::TextDisabled("Glass transmission uses the real transparent SDF "
                        "continuation path (tinted layers reveal the cabin).");
}

void VehicleLabWidget::renderInspection() {
    inspectionMode_ = static_cast<int>(controller_->inspectionMode());
    std::vector<const char*> modeLabels;
    for (int i = 0;
         i < static_cast<int>(VehicleLabController::InspectionMode::Count); ++i)
        modeLabels.push_back(VehicleLabController::inspectionModeName(
            static_cast<VehicleLabController::InspectionMode>(i)));
    ImGui::SetNextItemWidth(-FLT_MIN);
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
    ImGui::Text("Camera Viewpoints (bounds-aware framing)");
    viewPreset_ = std::clamp(
        viewPreset_, 0,
        static_cast<int>(VehicleLabController::ViewPreset::Count) - 1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo(
            "View",
            VehicleLabController::viewPresetName(
                static_cast<VehicleLabController::ViewPreset>(viewPreset_)))) {
        for (int i = 0;
             i < static_cast<int>(VehicleLabController::ViewPreset::Count); ++i) {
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
    const bool wide = wideLayout();
    if (ImGui::Button("Go To View") && viewCallback_) {
        glm::vec3 position(0.0f), target(0.0f);
        if (controller_->viewPresetPose(
                static_cast<VehicleLabController::ViewPreset>(viewPreset_),
                position, target))
            viewCallback_(position, target);
    }
    sameLineWhenWide(wide);
    if (ImGui::Button("Focus Selected") && focusCallback_) {
        glm::vec3 center(0.0f);
        float radius = 1.0f;
        if (controller_->focusBounds(center, radius))
            focusCallback_(center, radius);
    }
    sameLineWhenWide(wide);
    if (ImGui::Button("Frame Preview"))
        framePreview();
    ImGui::TextDisabled("Preview view frames the isolated component above the floor.");
}

void VehicleLabWidget::renderInteraction() {
    ImGui::Text("Opening Panels");
    for (int i = 0;
         i < static_cast<int>(VehicleLabController::OpenablePanel::Count); ++i) {
        const auto panel =
            static_cast<VehicleLabController::OpenablePanel>(i);
        bool target = controller_->panelTarget(panel);
        if (ImGui::Checkbox(VehicleLabController::panelName(panel), &target))
            controller_->setPanelTarget(panel, target);
        ImGui::SameLine();
        ImGui::TextDisabled("open %.0f%%", controller_->panelOpen(panel) * 100.0f);
    }
    ImGui::Separator();
    float wheel = controller_->wheelRotationDeg();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("Wheel Rotation (deg)", &wheel, -180.0f, 180.0f,
                           "%.1f"))
        controller_->setWheelRotationDeg(wheel);
    const bool wide = wideLayout();
    if (ImGui::Button("Rotate Wheels +15 deg"))
        controller_->rotateWheels(15.0f);
    sameLineWhenWide(wide);
    if (ImGui::Button("Rotate Wheels -15 deg"))
        controller_->rotateWheels(-15.0f);
    float steer = controller_->steerDeg();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("Front Steering (deg)", &steer, -35.0f, 35.0f,
                           "%.1f"))
        controller_->setSteerDeg(steer);
    ImGui::TextWrapped("Steering wheel visual rotation: %.1f deg",
                       controller_->steeringWheelDeg());
    if (ImGui::Button("Reset Interactions"))
        controller_->resetInteractions();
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
    inputString("Search Vehicles", vehicleSearch_, sizeof(vehicleSearch_));
    std::vector<int> filtered;
    const std::string query = vehicleSearch_;
    for (int i = 0; i < static_cast<int>(definitions.size()); ++i) {
        const auto& def = definitions[static_cast<size_t>(i)];
        if (!query.empty() &&
            def->name.find(query) == std::string::npos &&
            def->id.find(query) == std::string::npos &&
            def->category.find(query) == std::string::npos)
            continue;
        filtered.push_back(i);
    }
    if (filtered.empty()) {
        ImGui::TextDisabled("No vehicles match the search.");
        return;
    }
    selectedLibrary_ = std::clamp(selectedLibrary_, filtered.front(),
                                  filtered.back());
    if (std::find(filtered.begin(), filtered.end(), selectedLibrary_) ==
        filtered.end())
        selectedLibrary_ = filtered.front();
    const auto& selectedDef =
        definitions[static_cast<size_t>(selectedLibrary_)];
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo(
            "Vehicle Definition",
            (selectedDef->name + "  [" + selectedDef->variant + "]").c_str())) {
        for (int i : filtered) {
            const auto& def = definitions[static_cast<size_t>(i)];
            const std::string label =
                def->name + "  [" + def->variant + "]" +
                (def->builtIn ? "  (built-in)" : "  (user)");
            if (ImGui::Selectable(label.c_str(), i == selectedLibrary_))
                selectedLibrary_ = i;
        }
        ImGui::EndCombo();
    }
    ImGui::TextWrapped("id: %s   category: %s   variant: %s",
                       selectedDef->id.c_str(), selectedDef->category.c_str(),
                       selectedDef->variant.c_str());
    if (!selectedDef->description.empty())
        ImGui::TextWrapped("%s", selectedDef->description.c_str());
    const bool wide = wideLayout();
    if (ImGui::Button("Load Into Active")) {
        std::string error;
        if (controller_->loadVehicleIntoActive(selectedDef->id, &error))
            status_ = "Loaded " + selectedDef->name;
        else
            status_ = "Load failed: " + error;
        controller_->restoreCompleteVehicle();
    }
    sameLineWhenWide(wide);
    if (ImGui::Button("Add Independent Instance")) {
        std::string error;
        const float xOffset = 2.6f + 2.4f * static_cast<float>(
            controller_->instanceCount() > 0
                ? controller_->instanceCount() - 1
                : 0);
        if (controller_->addInstanceFromLibrary(
                selectedDef->id, glm::vec3(xOffset, 0.0f, 0.0f), 0.0f, &error))
            status_ = "Added instance: " + selectedDef->name;
        else
            status_ = "Add failed: " + error;
    }
    if (selectedDef->builtIn) {
        ImGui::TextDisabled("Built-in vehicles are protected from deletion.");
    } else if (ImGui::Button("Delete Selected User Vehicle...")) {
        pendingDeleteVehicleId_ = selectedDef->id;
        openedDeleteVehiclePopup_ = true;
    }
    if (openedDeleteVehiclePopup_) {
        ImGui::OpenPopup("Confirm Delete Vehicle");
        openedDeleteVehiclePopup_ = false;
    }
    if (ImGui::BeginPopupModal("Confirm Delete Vehicle", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Delete user vehicle '%s'? This removes the saved "
                           ".vkvehicle file.",
                           pendingDeleteVehicleId_.c_str());
        if (ImGui::Button("Delete")) {
            std::string error;
            if (controller_->deleteUserVehicle(pendingDeleteVehicleId_, &error))
                status_ = "Deleted user vehicle " + pendingDeleteVehicleId_;
            else
                status_ = "Delete failed: " + error;
            selectedLibrary_ = 0;
            pendingDeleteVehicleId_.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            pendingDeleteVehicleId_.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    sameLineWhenWide(wide);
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
            (instance->preview ? " [preview]" : "") +
            (instance->dirty ? " *" : "");
        if (ImGui::Selectable(
                label.c_str(),
                i == static_cast<int>(controller_->activeInstanceIndex()))) {
            if (!instance->preview)
                controller_->setActiveInstance(static_cast<size_t>(i));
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
    sameLineWhenWide(wide);
    if (ImGui::Button("Reset Active To Definition")) {
        status_ = controller_->resetActiveToDefinition()
                      ? "Reset active vehicle to its definition."
                      : "Reset failed: no active definition.";
    }
}

void VehicleLabWidget::renderCreator() {
    auto* active = controller_->activeInstance();
    if (!active) return;
    const bool builtIn = active->definition && active->definition->builtIn;
    ImGui::TextWrapped("Active: %s  (%s)", active->assembly.name().c_str(),
                       active->assembly.definitionId().c_str());
    ImGui::TextWrapped("Asset type: %s   State: %s",
                       builtIn ? "built-in (protected)" : "user/custom",
                       controller_->isActiveDirty() ? "modified *unsaved*"
                                                    : "clean");
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("Built-in definitions are never modified in place; "
                        "saving creates or updates a user definition.");
    ImGui::PopTextWrapPos();
    inputString("Vehicle Name", renameBuffer_, sizeof(renameBuffer_));
    const bool wide = wideLayout();
    if (ImGui::Button("Rename Active")) {
        if (controller_->renameActive(renameBuffer_))
            status_ = "Renamed active vehicle.";
    }
    sameLineWhenWide(wide);
    if (ImGui::Button("Save Active User")) {
        std::string error;
        status_ = controller_->saveActiveUser(&error)
                      ? "Saved user definition."
                      : "Save failed: " + error;
    }
    if (builtIn)
        ImGui::TextDisabled("Saving a built-in creates a new user definition.");
    ImGui::Separator();
    ImGui::Text("Create / Save As New");
    inputString("New Vehicle Name", newVehicleName_, sizeof(newVehicleName_));
    auto builtins = controller_->vehicleLibrary().builtinDefinitions();
    if (!builtins.empty()) {
        templateVehicle_ = std::clamp(templateVehicle_, 0,
                                      static_cast<int>(builtins.size()) - 1);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo(
                "Template",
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
                renameBuffer_[0] = '\0';
                std::snprintf(renameBuffer_, sizeof(renameBuffer_), "%s",
                              newVehicleName_);
            } else {
                status_ = "Create failed: " + error;
            }
        }
    }
    sameLineWhenWide(wide);
    if (ImGui::Button("Save Active As New User Vehicle")) {
        std::string error;
        status_ = controller_->saveActiveAsNewUser(newVehicleName_, &error)
                      ? "Saved new user vehicle."
                      : "Save As failed: " + error;
    }
    ImGui::Separator();
    ImGui::Text("Parametric Dimensions (real geometry regeneration)");
    VehicleParametricRecipe recipe;
    if (!controller_->currentCreatorRecipe(recipe)) {
        ImGui::TextDisabled("Select/Create a user vehicle to edit parameters.");
    } else {
        const auto& specs = VehicleLabController::creatorParameterSpecs();
        for (const auto& spec : specs) {
            float value = 0.0f;
            const std::string key = spec.key;
            if (key == "length") value = recipe.length();
            else if (key == "wheelbase") value = recipe.wheelbase;
            else if (key == "frontOverhang") value = recipe.frontOverhang;
            else if (key == "rearOverhang") value = recipe.rearOverhang;
            else if (key == "width") value = recipe.width;
            else if (key == "height") value = recipe.height;
            else if (key == "hoodLength") value = recipe.hoodLength;
            else if (key == "cabinPosition") value = recipe.cabinPosition;
            else if (key == "roofCurvature") value = recipe.roofCurvature;
            else if (key == "frontSlope") value = recipe.frontSlope;
            else if (key == "rearSlope") value = recipe.rearSlope;
            else if (key == "fenderShape") value = recipe.fenderShape;
            else if (key == "rearBodyArchitecture") value = recipe.rearBodyArchitecture;
            else if (key == "frontTrack") value = recipe.frontTrack;
            else if (key == "rearTrack") value = recipe.rearTrack;
            else if (key == "groundClearance") value = recipe.groundClearance;
            else if (key == "wheelDiameter") value = recipe.wheelRadius * 2.0f;
            else if (key == "tireWidth") value = recipe.tireWidth;
            ImGui::PushID(spec.key);
            char label[128];
            std::snprintf(label, sizeof(label), "%s (%s) [%.2f..%.2f]",
                          spec.label, spec.unit, spec.minValue,
                          spec.maxValue);
            // Stack the descriptive label above the full-width slider so the
            // name/unit/range stay readable at narrow panel widths.
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextUnformatted(label);
            ImGui::PopTextWrapPos();
            ImGui::SetNextItemWidth(-FLT_MIN);
            const char* format = std::string(spec.unit) == "deg" ? "%.1f deg" :
                                 (std::string(spec.unit) == "0..1" ? "%.2f" : "%.3f m");
            if (ImGui::SliderFloat("##value", &value, spec.minValue,
                                   spec.maxValue, format)) {
                std::string error;
                if (!controller_->setCreatorParameter(spec.key, value, &error))
                    status_ = "Parameter rejected: " + error;
                else
                    status_ = "Queued parametric rebuild";
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Range %.2f..%.2f %s. Changes regenerate "
                                  "dependent geometry asynchronously.",
                                  spec.minValue, spec.maxValue, spec.unit);
            ImGui::PopID();
        }
        ImGui::TextWrapped("Category: %s",
                           automotiveBodyCategoryName(recipe.bodyCategory));
        ImGui::TextWrapped("Derived dimensions: length %.3f m, front axle Z %.3f m, "
                           "rear axle Z %.3f m",
                           recipe.length(), recipe.frontAxleZ(),
                           recipe.rearAxleZ());
        const bool wideButtons = wideLayout();
        if (ImGui::Button("Reset Parameters")) {
            std::string error;
            if (controller_->resetCreatorParameters(&error))
                status_ = "Resetting parameters to template defaults...";
            else
                status_ = "Reset failed: " + error;
        }
        sameLineWhenWide(wideButtons);
        ImGui::BeginDisabled(!controller_->canUndoCreator());
        if (ImGui::Button("Undo Parameter")) {
            std::string error;
            if (!controller_->undoCreator(&error))
                status_ = "Undo failed: " + error;
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered() && !controller_->canUndoCreator())
            ImGui::SetTooltip("No completed parametric edit to undo.");
        sameLineWhenWide(wideButtons);
        ImGui::BeginDisabled(!controller_->canRedoCreator());
        if (ImGui::Button("Redo Parameter")) {
            std::string error;
            if (!controller_->redoCreator(&error))
                status_ = "Redo failed: " + error;
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered() && !controller_->canRedoCreator())
            ImGui::SetTooltip("No undone parametric edit to redo.");
        const auto info = controller_->creatorStatus();
        ImGui::TextColored(creatorStateColor(info.state), "Creator rebuild: %s",
                           creatorStateLabel(info.state));
        if (!info.message.empty())
            ImGui::TextWrapped("%s", info.message.c_str());
        if (info.staleDiscarded > 0)
            ImGui::TextDisabled("Stale rebuilds discarded: %llu",
                                static_cast<unsigned long long>(
                                    info.staleDiscarded));
        if (!controller_->activeIncompatibilities().empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.3f, 1.0f),
                               "Compatibility warnings (parts preserved):");
            for (const std::string& warning :
                 controller_->activeIncompatibilities())
                ImGui::BulletText("%s", warning.c_str());
        }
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
    if (partCategoryBuffer_[0] == '\0' &&
        !controller_->partCategoryFilter.empty())
        std::snprintf(partCategoryBuffer_, sizeof(partCategoryBuffer_), "%s",
                      controller_->partCategoryFilter.c_str());
    if (partSearchBuffer_[0] == '\0' && !controller_->partSearch.empty())
        std::snprintf(partSearchBuffer_, sizeof(partSearchBuffer_), "%s",
                      controller_->partSearch.c_str());
    std::vector<const char*> categoryLabels;
    categoryLabels.push_back("All Categories");
    for (const std::string& category : categories)
        categoryLabels.push_back(category.c_str());
    partCategory_ = std::clamp(partCategory_, 0,
                               static_cast<int>(categoryLabels.size()) - 1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::Combo("Category", &partCategory_, categoryLabels.data(),
                     static_cast<int>(categoryLabels.size()))) {
        selectedPart_ = 0;
        controller_->partCategoryFilter =
            partCategory_ == 0
                ? std::string()
                : categories[static_cast<size_t>(partCategory_ - 1)];
        std::snprintf(partCategoryBuffer_, sizeof(partCategoryBuffer_), "%s",
                      controller_->partCategoryFilter.c_str());
    }
    inputString("Search", search_, sizeof(search_));
    if (std::strcmp(search_, partSearchBuffer_) != 0) {
        std::snprintf(partSearchBuffer_, sizeof(partSearchBuffer_), "%s", search_);
        controller_->partSearch = search_;
    }
    bool compatibleOnly = controller_->partCompatibleOnly;
    if (ImGui::Checkbox("Compatible Only", &compatibleOnly)) {
        controller_->partCompatibleOnly = compatibleOnly;
    }
    const std::string category = controller_->partCategoryFilter;
    const auto filtered = library.browse(
        controller_->partSearch, category, &active->assembly,
        controller_->partCompatibleOnly);
    ImGui::TextDisabled("Showing %zu of %zu components (search '%s')",
                        filtered.size(), library.parts().size(),
                        controller_->partSearch.c_str());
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
    if (!controller_->selectedPartId.empty()) {
        for (int i = 0; i < static_cast<int>(filtered.size()); ++i) {
            if (filtered[static_cast<size_t>(i)]->id ==
                controller_->selectedPartId) {
                selectedPart_ = i;
                break;
            }
        }
    }
    const float listHeight =
        std::clamp(ImGui::GetContentRegionAvail().y * 0.30f, 90.0f, 170.0f);
    ImGui::BeginChild("part_list", ImVec2(0.0f, listHeight), true);
    for (int i = 0; i < static_cast<int>(filtered.size()); ++i) {
        const VehiclePartDefinition* candidate =
            filtered[static_cast<size_t>(i)];
        const VehicleCompatibilityResult compat =
            VehicleCompatibility::check(*candidate, active->assembly);
        const std::string label =
            candidate->name + "  [" + candidate->category +
            (compat.compatible ? "" : " - incompatible") + "]" +
            (candidate->builtIn ? " (built-in)" : " (user)");
        if (ImGui::Selectable(label.c_str(), i == selectedPart_)) {
            selectedPart_ = i;
            controller_->selectedPartId = candidate->id;
        }
    }
    ImGui::EndChild();
    const VehiclePartDefinition* part = filtered[static_cast<size_t>(selectedPart_)];
    controller_->selectedPartId = part->id;
    ImGui::TextWrapped("%s", part->name.c_str());
    ImGui::TextWrapped("id: %s   v%s   %s / %s", part->id.c_str(),
                       part->version.c_str(), part->category.c_str(),
                       part->subcategory.c_str());
    ImGui::TextWrapped("%s", part->description.c_str());
    const VehicleCompatibilityResult compatibility =
        VehicleCompatibility::check(*part, active->assembly);
    if (compatibility.compatible)
        ImGui::TextColored(ImVec4(0.45f, 0.9f, 0.5f, 1.0f),
                           "Compatible with %s",
                           active->assembly.category().c_str());
    else
        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f),
                           "Incompatible: %s",
                           compatibility.reason.c_str());
    ImGui::TextWrapped("Slots: %s   Variants: %zu",
                       controller_->partSlotSummary(part->id).c_str(),
                       part->variantNames().size());
    const auto variants = part->variantNames();
    std::vector<const char*> variantLabels;
    variantLabels.push_back("Default");
    for (const std::string& variant : variants)
        variantLabels.push_back(variant.c_str());
    variant_ = std::clamp(variant_, 0,
                          static_cast<int>(variantLabels.size()) - 1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::Combo("Variant", &variant_, variantLabels.data(),
                 static_cast<int>(variantLabels.size()));
    const std::string variantName =
        variant_ == 0 ? std::string() : variants[static_cast<size_t>(variant_ - 1)];
    const auto sockets = controller_->socketNames();
    std::vector<std::string> matchingSockets;
    for (const std::string& socketName : sockets)
        if (part->supportsSlot(socketName)) matchingSockets.push_back(socketName);
    const bool wide = wideLayout();
    if (!matchingSockets.empty()) {
        socket_ = std::clamp(socket_, 0,
                             static_cast<int>(matchingSockets.size()) - 1);
        std::vector<const char*> socketLabels;
        for (const std::string& socketName : matchingSockets)
            socketLabels.push_back(socketName.c_str());
        ImGui::SetNextItemWidth(-FLT_MIN);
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
        sameLineWhenWide(wide);
    }
    if (ImGui::Button("Apply To Matching Sockets")) {
        std::string error;
        status_ = controller_->applyPartToMatchingSockets(part->id, variantName,
                                                          &error)
                      ? "Installed " + part->name + " into matching sockets."
                      : "Install failed: " + error;
    }
    sameLineWhenWide(wide);
    if (ImGui::Button("Preview Part")) {
        std::string error;
        if (controller_->previewPart(part->id, variantName, &error)) {
            status_ = "Part preview placed above the floor beside the vehicle.";
            focusPreviewPending_ = true;
        } else {
            status_ = "Preview failed: " + error;
        }
    }
    if (focusPreviewPending_) {
        framePreview();
        focusPreviewPending_ = false;
    }
    if (controller_->hasPartPreview()) {
        sameLineWhenWide(wide);
        if (ImGui::Button("Focus Preview"))
            framePreview();
        sameLineWhenWide(wide);
        if (ImGui::Button("Close Preview"))
            controller_->clearPartPreview();
    }
    ImGui::Separator();
    ImGui::Text("Installed parts on active vehicle:");
    std::set<std::string> installedParts;
    for (const VehicleComponent& c : active->assembly.components())
        if (!c.part.empty()) installedParts.insert(c.part + " @ " + c.slot);
    if (installedParts.empty())
        ImGui::TextDisabled("None installed.");
    for (const std::string& installed : installedParts)
        ImGui::BulletText("%s", installed.c_str());
    ImGui::Separator();
    ImGui::Text("Manage Component Definition");
    if (lastPartId_ != part->id) {
        lastPartId_ = part->id;
        std::snprintf(partNameBuffer_, sizeof(partNameBuffer_), "%s",
                      part->name.c_str());
        std::snprintf(partDescriptionBuffer_, sizeof(partDescriptionBuffer_),
                      "%s", part->description.c_str());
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
            status_ = controller_->partLibrary().saveUserPart(copy, nullptr,
                                                              &error)
                          ? "Saved part metadata."
                          : "Save failed: " + error;
        }
        sameLineWhenWide(wide);
        if (ImGui::Button("Delete User Part...")) {
            pendingDeletePartId_ = part->id;
            openedDeletePartPopup_ = true;
        }
        if (openedDeletePartPopup_) {
            ImGui::OpenPopup("Confirm Delete Part");
            openedDeletePartPopup_ = false;
        }
        if (ImGui::BeginPopupModal("Confirm Delete Part", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextWrapped("Delete user component '%s'?",
                               pendingDeletePartId_.c_str());
            if (ImGui::Button("Delete")) {
                std::string error;
                status_ = controller_->partLibrary().deleteUserPart(
                              pendingDeletePartId_, &error)
                              ? "Deleted user part " + pendingDeletePartId_
                              : "Delete failed: " + error;
                lastPartId_.clear();
                pendingDeletePartId_.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) {
                pendingDeletePartId_.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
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
            status_ = controller_->partLibrary().saveUserPart(copy, nullptr,
                                                              &error)
                          ? "Duplicated part as " + copy.id
                          : "Duplicate failed: " + error;
        }
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Built-in parts are protected from deletion.");
        ImGui::PopTextWrapPos();
    }
}
