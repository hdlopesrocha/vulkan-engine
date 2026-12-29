#include "src/ui/widgets/ClothesLabWidget.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <imgui.h>

#include "src/app/controllers/ClothesLabController.hpp"

namespace {

const char* categoryName(int filter) {
    if (filter < 0 || filter >= static_cast<int>(GarmentCategory::Count))
        return "All Categories";
    return garmentCategoryDisplayName(static_cast<GarmentCategory>(filter));
}

const char* fitName(int filter) {
    if (filter < 0 || filter >= static_cast<int>(GarmentFitProfile::Count))
        return "Any Fit";
    return garmentFitProfileDisplayName(static_cast<GarmentFitProfile>(filter));
}

const char* fitParameterLabel(int index) {
    static const char* kLabels[] = {
        "Fabric Thickness (m)", "Skin Clearance (m)", "Chest Clearance (m)",
        "Waist Clearance (m)", "Hip Clearance (m)", "Shoulder Allowance (m)",
        "Upper Arm Clearance (m)", "Forearm Clearance (m)",
        "Thigh Clearance (m)", "Knee Clearance (m)", "Calf Clearance (m)",
        "Hem Clearance (m)", "Ease Allowance (m)", "Body Volume (x)",
        "Sleeve Volume (x)", "Waist/Hip Allowance (m)", "Hem Flare (m)",
        "Hem Drop (m)", "Collar Height (m)", "Collar Openness (0-1)"};
    if (index < 0 || index >= 20) return "Fit Parameter";
    return kLabels[index];
}

}  // namespace

ClothesLabWidget::ClothesLabWidget(ClothesLabController* controller)
    : Widget("Clothes Lab", WidgetCategory::Scene, u8"\uf553"),
      controller_(controller) {
    open_ = false;
}

void ClothesLabWidget::invalidateValidation() {
    hasValidationReport_ = false;
    showValidation_ = false;
}

void ClothesLabWidget::rememberValidation() {
    if (!controller_) return;
    validationReport_ = controller_->validateOutfit();
    hasValidationReport_ = true;
    showValidation_ = true;
}

void ClothesLabWidget::render() {
    if (!controller_) return;
    if (!controller_->configured()) {
        ImGui::TextWrapped(
            "Clothes Lab is not active. Open the Clothes Lab scene from the "
            "scene library to configure the workspace.");
        return;
    }
    // Keep widget-side text buffers in sync when another view selects or
    // clears state.
    if (std::strncmp(searchBuffer_, controller_->searchText().c_str(),
                     sizeof(searchBuffer_)) != 0) {
        std::snprintf(searchBuffer_, sizeof(searchBuffer_), "%s",
                      controller_->searchText().c_str());
    }
    if (lastSelectedGarment_ != controller_->selectedGarmentId() ||
        lastSelectedGarment_ != controller_->selectedInstanceId()) {
        lastSelectedGarment_ = controller_->selectedGarmentId() +
                               "|" + controller_->selectedInstanceId();
        materialSlotIndex_ = 0;
        invalidateValidation();
    }
    renderCataloguePanel();
    renderInspectorPanel();
    renderViewportBars();
    renderConfirmModals();
}

void ClothesLabWidget::renderCataloguePanel() {
    const ImGuiIO& io = ImGui::GetIO();
    const float width = std::clamp(io.DisplaySize.x * 0.24f, 235.0f, 360.0f);
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(width, io.DisplaySize.y),
                             ImGuiCond_FirstUseEver);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
    if (!ImGui::Begin("Clothes Lab Catalogue###ClothesLabCatalogue", nullptr,
                      flags))
        return;

    ImGui::TextUnformatted("CLOTHES LAB  /  CATALOGUE");
    ImGui::Separator();
    if (ImGui::InputTextWithHint("##search", "Search garments...",
                                 searchBuffer_, sizeof(searchBuffer_))) {
        controller_->setSearchText(searchBuffer_);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear")) {
        searchBuffer_[0] = '\0';
        controller_->clearFilters();
        invalidateValidation();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Clear search and filters");

    // Category / subcategory tabs (actual GarmentCategory / Subcategory
    // definitions; selecting a category also clips available subcategories).
    if (ImGui::BeginCombo("Category", categoryName(controller_->categoryFilter()))) {
        if (ImGui::Selectable("All Categories",
                              controller_->categoryFilter() == -1))
            controller_->setCategoryFilter(-1);
        for (int c = 0; c < static_cast<int>(GarmentCategory::Count); ++c) {
            const bool selected = controller_->categoryFilter() == c;
            if (ImGui::Selectable(
                    garmentCategoryDisplayName(static_cast<GarmentCategory>(c)),
                    selected)) {
                controller_->setCategoryFilter(c);
                controller_->setSubcategoryFilter(-1);
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginCombo("Subcategory",
                          controller_->subcategoryFilter() < 0
                              ? "All Subcategories"
                              : garmentSubcategoryDisplayName(
                                    static_cast<GarmentSubcategory>(
                                        controller_->subcategoryFilter())))) {
        if (ImGui::Selectable("All Subcategories",
                              controller_->subcategoryFilter() < 0))
            controller_->setSubcategoryFilter(-1);
        for (int s = 0; s < static_cast<int>(GarmentSubcategory::Count); ++s) {
            const auto sub = static_cast<GarmentSubcategory>(s);
            if (controller_->categoryFilter() >= 0 &&
                static_cast<int>(garmentCategoryForSubcategory(sub)) !=
                    controller_->categoryFilter())
                continue;
            if (ImGui::Selectable(garmentSubcategoryDisplayName(sub),
                                  controller_->subcategoryFilter() == s)) {
                controller_->setSubcategoryFilter(s);
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginCombo("Fit", fitName(controller_->fitFilter()))) {
        if (ImGui::Selectable("Any Fit", controller_->fitFilter() == -1))
            controller_->setFitFilter(-1);
        for (int f = 0; f < static_cast<int>(GarmentFitProfile::Count); ++f) {
            if (ImGui::Selectable(
                    garmentFitProfileDisplayName(static_cast<GarmentFitProfile>(f)),
                    controller_->fitFilter() == f))
                controller_->setFitFilter(f);
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginCombo(
            "Fabric",
            controller_->materialFilter().empty()
                ? "Any Fabric"
                : controller_->materialFilter().c_str())) {
        if (ImGui::Selectable("Any Fabric", controller_->materialFilter().empty()))
            controller_->setMaterialFilter("");
        for (const std::string& profile : controller_->materialFilterOptions()) {
            if (ImGui::Selectable(profile.c_str(),
                                  controller_->materialFilter() == profile))
                controller_->setMaterialFilter(profile);
        }
        ImGui::EndCombo();
    }
    bool favoritesOnly = controller_->favoritesOnly();
    if (ImGui::Checkbox("Favourites", &favoritesOnly))
        controller_->setFavoritesOnly(favoritesOnly);
    ImGui::SameLine();
    bool recentOnly = controller_->recentOnly();
    if (ImGui::Checkbox("Recent", &recentOnly))
        controller_->setRecentOnly(recentOnly);
    const auto& entries = controller_->visibleEntries();
    ImGui::TextDisabled("%zu garment%s", entries.size(),
                        entries.size() == 1 ? "" : "s");
    ImGui::Separator();

    if (ImGui::BeginChild("##catalogueList", ImVec2(0.0f, 0.0f), false)) {
        if (entries.empty()) {
            ImGui::TextWrapped("No garments match the current search/filter. "
                               "Clear or adjust the filters above.");
        }
        for (const GarmentCatalogueEntry* entry : entries) {
            if (!entry) continue;
            const GarmentDefinition& def = entry->definition;
            ImGui::PushID(def.id.c_str());
            const bool selected = controller_->selectedGarmentId() == def.id;
            if (ImGui::Selectable(def.name.c_str(), selected,
                                  ImGuiSelectableFlags_AllowDoubleClick))
                controller_->selectCatalogueEntry(def.id);
            if (ImGui::IsItemHovered() &&
                ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                controller_->previewSelected();
            // Preview indicator tags.
            if (controller_->previewActive() &&
                controller_->previewGarmentId() == def.id) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.45f, 0.8f, 1.0f, 1.0f), "[PREVIEW]");
            }
            bool isEquipped = false;
            for (const GarmentInstanceConfig& inst :
                 controller_->runtime().instances())
                if (inst.garmentId == def.id) isEquipped = true;
            if (isEquipped) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.55f, 0.9f, 0.55f, 1.0f),
                                   "[EQUIPPED]");
            }
            ImGui::TextDisabled("%s / %s  -  %s, default %s", 
                                garmentCategoryDisplayName(def.category),
                                garmentSubcategoryDisplayName(def.subcategory),
                                def.defaultFitProfile == GarmentFitProfile::Fitted
                                    ? "Fitted"
                                    : garmentFitProfileDisplayName(
                                          def.defaultFitProfile),
                                def.availableMaterialProfiles().empty()
                                    ? "cotton"
                                    : def.availableMaterialProfiles().front().c_str());
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s\nRecommended fits: Fitted, Regular, "
                                  "Loose, Oversized\nID: %s",
                                  def.description.c_str(), def.id.c_str());
            if (ImGui::SmallButton("Preview")) {
                controller_->selectCatalogueEntry(def.id);
                controller_->previewSelected();
                invalidateValidation();
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Equip")) {
                controller_->selectCatalogueEntry(def.id);
                if (controller_->equipSelected(false)) invalidateValidation();
            }
            ImGui::SameLine();
            const bool fav = controller_->isFavorite(def.id);
            if (ImGui::SmallButton(fav ? "* Fav" : "+ Fav")) {
                controller_->toggleFavorite(def.id);
            }
            ImGui::Separator();
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

void ClothesLabWidget::renderInspectorPanel() {
    const ImGuiIO& io = ImGui::GetIO();
    const float width = std::clamp(io.DisplaySize.x * 0.28f, 290.0f, 440.0f);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - width, 0.0f),
                            ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(width, io.DisplaySize.y),
                             ImGuiCond_FirstUseEver);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse;
    if (!ImGui::Begin("Clothes Lab Inspector###ClothesLabInspector", nullptr,
                      flags))
        return;
    if (ImGui::BeginChild("##inspectorScroll", ImVec2(0.0f, 0.0f), false)) {
        renderGarmentInfo();
        renderGarmentActions();
        ImGui::Separator();
        if (ImGui::CollapsingHeader("Fit & Proportions", ImGuiTreeNodeFlags_DefaultOpen))
            renderFitSection();
        if (ImGui::CollapsingHeader("Garment Geometry & Construction Details", ImGuiTreeNodeFlags_DefaultOpen))
            renderGeometrySection();
        if (ImGui::CollapsingHeader("Fabric & Material", ImGuiTreeNodeFlags_DefaultOpen))
            renderMaterialSection();
        if (ImGui::CollapsingHeader("Outfit Layers", ImGuiTreeNodeFlags_DefaultOpen))
            renderOutfitSection();
        if (ImGui::CollapsingHeader("Saved Outfits", ImGuiTreeNodeFlags_DefaultOpen))
            renderLibrarySection();
        if (ImGui::CollapsingHeader("Layer Inspection & Display"))
            renderInspectionSection();
        if (ImGui::CollapsingHeader("Animation Preview"))
            renderAnimationSection();
        if (ImGui::CollapsingHeader("Showcase & Guided Walkthrough",
                                    ImGuiTreeNodeFlags_DefaultOpen))
            renderShowcaseSection();
        if (ImGui::CollapsingHeader("Validation"))
            renderValidationSection();
    }
    ImGui::EndChild();
    ImGui::End();
}

void ClothesLabWidget::renderGarmentInfo() {
    const GarmentCatalogueEntry* entry = controller_->selectedEntry();
    if (!entry) {
        ImGui::TextDisabled("Select a catalogue garment to inspect.");
        return;
    }
    const GarmentDefinition& def = entry->definition;
    const bool preview = controller_->previewActive() &&
                         controller_->previewGarmentId() == def.id;
    const GarmentInstanceConfig* config = controller_->selectedInstanceConfig();
    ImGui::TextWrapped("%s", def.name.c_str());
    ImGui::TextDisabled("%s / %s", garmentCategoryDisplayName(def.category),
                        garmentSubcategoryDisplayName(def.subcategory));
    ImGui::TextDisabled("ID: %s", def.id.c_str());
    ImGui::TextWrapped("%s", def.description.c_str());
    ImGui::Text("Layer: %s (priority %d)",
                garmentLayerClassDisplayName(def.layerClass), def.layerPriority);
    ImGui::Text("Default fabric: %s", def.availableMaterialProfiles().empty()
                                          ? "-" : def.availableMaterialProfiles().front().c_str());
    if (!def.attachmentRegions.empty()) {
        std::string regions;
        for (const std::string& r : def.attachmentRegions) {
            if (!regions.empty()) regions += ", ";
            regions += r;
        }
        ImGui::TextWrapped("Attachments: %s", regions.c_str());
    }
    ImGui::Text("Active fit: %s",
                garmentFitProfileDisplayName(controller_->activeFitProfile()));
    if (preview) {
        ImGui::TextColored(ImVec4(0.45f, 0.8f, 1.0f, 1.0f),
                           "PREVIEW ONLY - active outfit is unchanged");
    } else if (controller_->selectedInstanceId().size()) {
        ImGui::TextColored(ImVec4(0.55f, 0.9f, 0.55f, 1.0f),
                           "EQUIPPED INSTANCE: %s",
                           controller_->selectedInstanceId().c_str());
        std::string reason, region;
        const OutfitCompatibilityStatus status =
            controller_->selectedCompatibility(&reason, &region);
        if (status != OutfitCompatibilityStatus::Allowed) {
            ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.35f, 1.0f),
                               "Compatibility: %s%s%s",
                               outfitCompatibilityStatusDisplayName(status),
                               reason.empty() ? "" : " - ",
                               reason.c_str());
        }
    } else {
        ImGui::TextDisabled("Catalogue selection (not previewed/equipped)");
    }
    if (config && !config->geometryOverrides.empty())
        ImGui::TextDisabled("Geometry overrides: %zu",
                            config->geometryOverrides.size());
}

void ClothesLabWidget::renderGarmentActions() {
    if (controller_->selectedGarmentId().empty()) return;
    ImGui::Separator();
    if (ImGui::Button("Preview on Character")) {
        if (!controller_->previewSelected()) invalidateValidation();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Show this garment on the character without "
                          "changing the active outfit");
    ImGui::SameLine();
    if (ImGui::Button("Stop Preview")) controller_->clearPreview();
    if (ImGui::Button("Equip to Outfit")) {
        if (controller_->equipSelected(false)) invalidateValidation();
    }
    if (!controller_->selectedInstanceId().empty()) {
        ImGui::SameLine();
        const GarmentInstanceConfig* selectedInst =
            controller_->runtime().instanceConfig(controller_->selectedInstanceId());
        const bool needsReplace =
            selectedInst &&
            selectedInst->garmentId != controller_->selectedGarmentId();
        if (needsReplace) {
            if (ImGui::Button("Replace Selected Instance")) {
                if (controller_->replaceSelectedInstance(false))
                    invalidateValidation();
            }
        }
        if (ImGui::Button("Remove Selected Instance")) {
            if (controller_->removeSelectedInstance()) invalidateValidation();
        }
    }
    if (!controller_->statusMessage().empty()) {
        const bool error = !controller_->lastError().empty();
        ImGui::TextColored(error ? ImVec4(1.0f, 0.45f, 0.35f, 1.0f)
                                 : ImVec4(0.60f, 0.85f, 0.65f, 1.0f),
                           "%s", controller_->statusMessage().c_str());
    }
}

void ClothesLabWidget::renderFitSection() {
    const GarmentDefinition* base = controller_->selectedDefinition();
    if (!base) {
        ImGui::TextDisabled("No garment selected.");
        return;
    }
    // Fit profile selector from the definition's supported profiles.
    if (ImGui::BeginCombo("Profile",
                          garmentFitProfileDisplayName(
                              controller_->activeFitProfile()))) {
        for (int profileValue : controller_->supportedFitProfilesSelected()) {
            const auto profile = static_cast<GarmentFitProfile>(profileValue);
            if (ImGui::Selectable(garmentFitProfileDisplayName(profile),
                                  controller_->activeFitProfile() == profile)) {
                if (controller_->setSelectedFitProfile(profile))
                    invalidateValidation();
            }
        }
        ImGui::EndCombo();
    }
    const GarmentFitParameters* fit = controller_->selectedEffectiveFit();
    if (!fit) {
        ImGui::TextDisabled("Preview or select an equipped garment to edit "
                            "its physical fit.");
        return;
    }
    const GarmentInstanceConfig* config = controller_->selectedInstanceConfig();
    (void)config;
    // Editable regional clearances/proportions (metres, unmistakable units).
    for (int field = 0; field < garmentFitParameterCount(); ++field) {
        if (field >= 20) break;
        const char* key = garmentFitParameterKey(field);
        const float minValue = field == 0 ? 0.0002f
            : field == 12 ? 0.0f
            : (field == 13 || field == 14) ? 0.9f
            : field == 18 ? 0.005f : field == 19 ? 0.0f
            : (field == 16 || field == 17) ? -0.1f : 0.0f;
        const float maxValue = field == 0 ? 0.02f
            : field == 12 ? 0.25f
            : (field == 13 || field == 14) ? 1.8f
            : field == 15 ? 0.2f
            : field == 16 ? 0.25f
            : field == 17 ? 0.5f
            : field == 18 ? 0.2f
            : field == 19 ? 1.0f : 0.2f;
        float value = garmentFitParameterValue(*fit, field);
        ImGui::PushID(field);
        const std::string label = std::string(fitParameterLabel(field)) +
            "##fit" + std::to_string(field);
        if (ImGui::SliderFloat(label.c_str(), &value, minValue, maxValue,
                               field == 13 || field == 14 || field == 19
                                   ? "%.2f" : "%.3f")) {
            if (controller_->setSelectedFitOverride(key, value))
                invalidateValidation();
        }
        ImGui::PopID();
    }
    // Inter-garment gap (instance-level, applicable to equipped/preview).
    if (const GarmentInstanceConfig* selectedConfig =
            controller_->selectedInstanceConfig()) {
        float gap = selectedConfig->interGarmentClearance;
        if (ImGui::SliderFloat("Inter-Garment Gap (m)", &gap, 0.0f, 0.05f,
                               "%.4f")) {
            const bool preview = controller_->previewActive() &&
                                 controller_->selectedInstanceId().empty();
            if (!preview && !controller_->selectedInstanceId().empty()) {
                if (controller_->runtime().setInterGarmentClearance(
                        controller_->selectedInstanceId(), gap))
                    invalidateValidation();
            }
        }
    }
    if (ImGui::Button("Reset Fit")) {
        if (controller_->resetSelectedFit()) invalidateValidation();
    }
    ImGui::SameLine();
    if (ImGui::Button("Restore Garment Defaults")) {
        if (controller_->resetSelectedGarmentDefaults()) invalidateValidation();
    }
    ImGui::TextDisabled("Values are metric (metres or dimensionless x); "
                        "changes update the fitted SDF geometry.");
}

void ClothesLabWidget::renderGeometrySection() {
    std::vector<ClothesLabGeometryControl> controls =
        controller_->selectedGeometryControls();
    if (controls.empty()) {
        ImGui::TextDisabled("No configurable geometry components for this "
                            "garment selection.");
        return;
    }
    for (ClothesLabGeometryControl& control : controls) {
        ImGui::PushID((control.componentId + "/" + control.parameter).c_str());
        const std::string label =
            control.label + " (" + control.unit + ")##geom";
        float value = control.value;
        if (ImGui::SliderFloat(label.c_str(), &value, control.minValue,
                               control.maxValue,
                               control.unit == std::string("n") ? "%.0f" : "%.3f")) {
            if (controller_->setSelectedGeometryOverride(
                    control.componentId, control.parameter, value))
                invalidateValidation();
        }
        if (control.overridden) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Reset")) {
                if (controller_->clearSelectedGeometryOverride(
                        control.componentId, control.parameter))
                    invalidateValidation();
            }
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s / %s (default %.3f %s)",
                              control.componentId.c_str(),
                              control.parameter.c_str(),
                              control.defaultValue, control.unit.c_str());
        ImGui::PopID();
    }
    if (ImGui::Button("Reset Geometry")) {
        if (controller_->resetSelectedGeometry()) invalidateValidation();
    }
    ImGui::TextDisabled("Geometry changes rebuild only the affected garment.");
}

void ClothesLabWidget::renderMaterialSection() {
    const GarmentCatalogueEntry* entry = controller_->selectedEntry();
    const GarmentMaterialSet* materials = controller_->selectedMaterials();
    if (!entry) {
        ImGui::TextDisabled("Select a garment to edit fabric and colour.");
        return;
    }
    if (!materials) {
        ImGui::TextDisabled("Preview or equip the garment to edit its "
                            "material overrides.");
        if (ImGui::Button("Start Preview to Edit")) {
            controller_->previewSelected();
            invalidateValidation();
        }
        return;
    }
    const std::vector<std::string> slots = materials->slotNames();
    if (slots.empty()) {
        ImGui::TextDisabled("Garment has no material slots.");
        return;
    }
    if (materialSlotIndex_ < 0 ||
        materialSlotIndex_ >= static_cast<int>(slots.size()))
        materialSlotIndex_ = 0;
    if (ImGui::BeginCombo("Material Slot", slots[materialSlotIndex_].c_str())) {
        for (int i = 0; i < static_cast<int>(slots.size()); ++i) {
            if (ImGui::Selectable(slots[i].c_str(), i == materialSlotIndex_))
                materialSlotIndex_ = i;
        }
        ImGui::EndCombo();
    }
    const std::string slot = slots[static_cast<size_t>(materialSlotIndex_)];
    const GarmentFabricMaterial* material = materials->find(slot);
    if (!material) return;
    const std::string profile = material->profileId;
    if (ImGui::BeginCombo("Fabric Profile", profile.c_str())) {
        for (const std::string& id : controller_->fabricLibrary().ids()) {
            if (ImGui::Selectable(id.c_str(), id == profile)) {
                if (controller_->setSelectedMaterialProfile(slot, id))
                    invalidateValidation();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Family: %s - %s",
                        garmentFabricFamilyDisplayName(material->family),
                        garmentFabricPatternDisplayName(material->pattern));
    glm::vec3 color = material->baseColor;
    if (ImGui::ColorEdit3("Base Colour", &color.x)) {
        if (controller_->setSelectedMaterialColor(slot, color))
            invalidateValidation();
    }
    const auto& swatches = ClothesLabController::colorSwatches();
    for (size_t i = 0; i < swatches.size(); ++i) {
        ImGui::PushID(static_cast<int>(i) + 5000);
        const glm::vec3 c = swatches[i];
        if (ImGui::ColorButton("##swatch", ImVec4(c.r, c.g, c.b, 1.0f),
                               ImGuiColorEditFlags_NoAlpha,
                               ImVec2(22.0f, 22.0f))) {
            if (controller_->setSelectedMaterialColor(slot, c))
                invalidateValidation();
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Apply colour swatch");
        ImGui::PopID();
        if ((i + 1) % 4 != 0) ImGui::SameLine();
    }
    float roughness = material->roughness;
    if (ImGui::SliderFloat("Roughness", &roughness, 0.02f, 1.0f, "%.2f")) {
        if (controller_->setSelectedMaterialRoughness(slot, roughness))
            invalidateValidation();
    }
    float surfaceDetail = material->surfaceDetailIntensity;
    if (ImGui::SliderFloat("Surface Detail Intensity", &surfaceDetail, 0.0f,
                           2.0f, "%.2f")) {
        if (controller_->setSelectedMaterialSurfaceDetail(slot, surfaceDetail))
            invalidateValidation();
    }
    float textileScale = material->weaveScale;
    if (ImGui::SliderFloat("Textile Scale (cycles/m)", &textileScale, 20.0f,
                           400.0f, "%.0f")) {
        if (controller_->setSelectedMaterialTextileScale(slot, textileScale))
            invalidateValidation();
    }
    float bump = material->bumpStrength;
    if (ImGui::SliderFloat("Bump Strength", &bump, 0.0f, 1.5f, "%.2f")) {
        if (controller_->setSelectedMaterialBumpStrength(slot, bump))
            invalidateValidation();
    }
    float normalStrength = material->normalStrength;
    if (ImGui::SliderFloat("Normal Strength", &normalStrength, 0.0f, 1.5f,
                           "%.2f")) {
        if (controller_->setSelectedMaterialNormalStrength(slot, normalStrength))
            invalidateValidation();
    }
    if (ImGui::BeginCombo("Weave / Pattern",
                          garmentFabricPatternDisplayName(material->pattern))) {
        for (int p = 0; p < static_cast<int>(GarmentFabricPattern::Count); ++p) {
            const auto pattern = static_cast<GarmentFabricPattern>(p);
            if (ImGui::Selectable(garmentFabricPatternDisplayName(pattern),
                                  material->pattern == pattern)) {
                if (controller_->setSelectedMaterialPattern(slot, pattern))
                    invalidateValidation();
            }
        }
        ImGui::EndCombo();
    }
    bool wear = material->wearEnabled;
    if (ImGui::Checkbox("Wear & Fading", &wear)) {
        if (controller_->setSelectedMaterialWearEnabled(slot, wear))
            invalidateValidation();
    }
    if (ImGui::Button("Reset Appearance")) {
        if (controller_->resetSelectedAppearance()) invalidateValidation();
    }
    ImGui::TextDisabled("Material edits update the live shader record without "
                        "rebuilding garment geometry.");
}

void ClothesLabWidget::renderOutfitSection() {
    const auto& instances = controller_->runtime().instances();
    if (instances.empty()) {
        ImGui::TextDisabled("No garments equipped. Browse the catalogue and "
                            "press Equip.");
    }
    const std::vector<std::string> order = controller_->runtime().layerOrder();
    for (const std::string& id : order) {
        const GarmentInstanceConfig* config =
            controller_->runtime().instanceConfig(id);
        if (!config) continue;
        const GarmentCatalogueEntry* entry =
            controller_->catalogue().find(config->garmentId);
        if (!entry) continue;
        ImGui::PushID(id.c_str());
        const bool selected =
            controller_->selectedInstanceId() == id &&
            controller_->selectedInstanceConfig() == config;
        const std::string label = entry->definition.name + "  [" +
            garmentLayerClassDisplayName(entry->definition.layerClass) + "]";
        if (ImGui::Selectable(label.c_str(), selected))
            controller_->selectEquippedInstance(id);
        ImGui::SameLine();
        if (ImGui::SmallButton(config->visible ? "Shown" : "Hidden")) {
            controller_->toggleInstanceVisible(id);
            invalidateValidation();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Toggle render visibility of this layer");
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) {
            controller_->selectEquippedInstance(id);
            if (controller_->removeSelectedInstance()) invalidateValidation();
        }
        ImGui::PopID();
    }
    if (ImGui::Button("Clear Outfit")) {
        pendingConfirm_ = PendingConfirm::ClearOutfit;
        ImGui::OpenPopup("Confirm Clear Outfit");
    }
    ImGui::SameLine();
    if (ImGui::Button("Validate Outfit")) rememberValidation();
    if (ImGui::Button("Reset Layer Isolation")) {
        controller_->setLayerMode(ClothesLabLayerMode::FullOutfit);
        controller_->setDisplayMode(ClothesLabDisplayMode::Normal);
    }
    ImGui::TextDisabled("Layer order respects anatomical relationships; "
                        "compatibility is checked on equip/replace.");
}

void ClothesLabWidget::renderLibrarySection() {
    const auto outfits = controller_->outfitLibrary().outfits();
    if (outfits.empty()) {
        ImGui::TextDisabled("No saved outfits.");
    } else {
        if (selectedSavedOutfit_ < 0 ||
            selectedSavedOutfit_ >= static_cast<int>(outfits.size()))
            selectedSavedOutfit_ = 0;
        const OutfitDefinition* selectedOutfit =
            outfits[static_cast<size_t>(selectedSavedOutfit_)];
        if (ImGui::BeginCombo("Saved Outfit",
                              selectedOutfit ? selectedOutfit->name.c_str() : "")) {
            for (int i = 0; i < static_cast<int>(outfits.size()); ++i) {
                const OutfitDefinition* outfit = outfits[static_cast<size_t>(i)];
                if (!outfit) continue;
                ImGui::PushID(i);
                const std::string line = outfit->name + " (" +
                    std::to_string(outfit->instances.size()) + " garments)";
                if (ImGui::Selectable(line.c_str(), i == selectedSavedOutfit_))
                    selectedSavedOutfit_ = i;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (selectedOutfit) {
            ImGui::TextWrapped("%s", selectedOutfit->description.c_str());
            ImGui::TextDisabled("ID: %s - %zu garments",
                                selectedOutfit->id.c_str(),
                                selectedOutfit->instances.size());
            if (ImGui::Button("Load Outfit")) {
                if (controller_->loadSavedOutfit(selectedOutfit->id, false))
                    invalidateValidation();
            }
            ImGui::SameLine();
            if (ImGui::Button("Duplicate")) {
                std::snprintf(duplicateIdBuffer_, sizeof(duplicateIdBuffer_),
                              "%s.copy", selectedOutfit->id.c_str());
                std::snprintf(duplicateNameBuffer_, sizeof(duplicateNameBuffer_),
                              "%s Copy", selectedOutfit->name.c_str());
            }
            ImGui::SameLine();
            if (ImGui::Button("Rename")) {
                std::snprintf(renameBuffer_, sizeof(renameBuffer_), "%s",
                              selectedOutfit->name.c_str());
            }
            ImGui::SameLine();
            if (ImGui::Button("Delete")) {
                pendingOutfitId_ = selectedOutfit->id;
                pendingConfirm_ = PendingConfirm::DeleteOutfit;
                ImGui::OpenPopup("Confirm Delete Outfit");
            }
        }
    }
    ImGui::Separator();
    ImGui::InputText("Save ID", saveIdBuffer_, sizeof(saveIdBuffer_));
    ImGui::InputText("Save Name", saveNameBuffer_, sizeof(saveNameBuffer_));
    ImGui::InputText("Save Description", saveDescriptionBuffer_,
                     sizeof(saveDescriptionBuffer_));
    ImGui::Checkbox("Overwrite Existing", &overwriteExisting_);
    if (ImGui::Button("Save Current Outfit")) {
        if (overwriteExisting_ &&
            controller_->outfitLibrary().find(saveIdBuffer_)) {
            pendingOutfitId_ = saveIdBuffer_;
            pendingOutfitName_ = saveNameBuffer_;
            pendingConfirm_ = PendingConfirm::OverwriteOutfit;
            ImGui::OpenPopup("Confirm Overwrite Outfit");
        } else if (controller_->saveCurrentOutfit(
                       saveIdBuffer_, saveNameBuffer_,
                       saveDescriptionBuffer_, overwriteExisting_)) {
            invalidateValidation();
            widgetMessage_ = "Outfit saved.";
        }
    }
    if (ImGui::Button("Duplicate Outfit")) {
        if (controller_->duplicateOutfit(saveIdBuffer_, duplicateIdBuffer_,
                                         duplicateNameBuffer_))
            invalidateValidation();
    }
    ImGui::InputText("##duplicateId", duplicateIdBuffer_,
                     sizeof(duplicateIdBuffer_));
    ImGui::InputText("##duplicateName", duplicateNameBuffer_,
                     sizeof(duplicateNameBuffer_));
    if (renameBuffer_[0] != '\0') {
        ImGui::InputText("Rename To", renameBuffer_, sizeof(renameBuffer_));
        if (ImGui::Button("Apply Rename")) {
            if (controller_->renameOutfit(saveIdBuffer_, renameBuffer_))
                invalidateValidation();
            renameBuffer_[0] = '\0';
        }
    }
    if (ImGui::Button("Reset Built-in Outfits")) {
        pendingConfirm_ = PendingConfirm::ResetOutfitLibrary;
        ImGui::OpenPopup("Confirm Reset Outfits");
    }
    if (ImGui::Button("Save Outfits to Disk")) {
        if (controller_->saveOutfitsToDirectory(
                controller_->outfitDirectory().empty()
                    ? "assets/outfits"
                    : controller_->outfitDirectory()))
            invalidateValidation();
    }
    ImGui::TextDisabled("Format: .vkoutfit v1 (stable IDs and overrides; no "
                        "transient GPU or fitted geometry state).");
}

void ClothesLabWidget::renderInspectionSection() {
    if (ImGui::BeginCombo(
            "Detail LOD",
            garmentDetailLodDisplayName(controller_->detailLod()))) {
        for (int i = 0; i < static_cast<int>(GarmentDetailLod::Count); ++i) {
            const auto lod = static_cast<GarmentDetailLod>(i);
            if (ImGui::Selectable(garmentDetailLodDisplayName(lod),
                                  controller_->detailLod() == lod)) {
                controller_->setDetailLod(lod);
                invalidateValidation();
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Detail LOD keeps collars/cuffs/pockets/panels/sole; "
                        "Normal/Distant simplify micro stitches, teeth, holes "
                        "and repeated laces/folds.");
    if (ImGui::BeginCombo(
            "Layer Mode",
            clothesLabLayerModeDisplayName(controller_->layerMode()))) {
        for (int i = 0; i < static_cast<int>(ClothesLabLayerMode::Count); ++i) {
            const auto mode = static_cast<ClothesLabLayerMode>(i);
            if (ImGui::Selectable(clothesLabLayerModeDisplayName(mode),
                                  controller_->layerMode() == mode))
                controller_->setLayerMode(mode);
        }
        ImGui::EndCombo();
    }
    if (ImGui::BeginCombo(
            "Display Mode",
            clothesLabDisplayModeDisplayName(controller_->displayMode()))) {
        for (int i = 0; i < static_cast<int>(ClothesLabDisplayMode::Count); ++i) {
            const auto mode = static_cast<ClothesLabDisplayMode>(i);
            if (ImGui::Selectable(clothesLabDisplayModeDisplayName(mode),
                                  controller_->displayMode() == mode))
                controller_->setDisplayMode(mode);
        }
        ImGui::EndCombo();
    }
    float rotation = controller_->characterRotationDeg();
    if (ImGui::SliderFloat("Character Rotation (deg)", &rotation, -180.0f,
                           180.0f, "%.0f"))
        controller_->setCharacterRotationDeg(rotation);
    if (ImGui::Button("Show Complete Outfit")) {
        controller_->setLayerMode(ClothesLabLayerMode::FullOutfit);
        controller_->setDisplayMode(ClothesLabDisplayMode::Normal);
    }
    ImGui::TextDisabled("Isolation modes are transient and never modify saved "
                        "outfits.");
}

void ClothesLabWidget::renderAnimationSection() {
    if (ImGui::BeginCombo(
            "Preview Pose",
            clothesLabAnimationPresetDisplayName(controller_->animationPreset()))) {
        for (int i = 0; i < static_cast<int>(ClothesLabAnimationPreset::Count);
             ++i) {
            const auto preset = static_cast<ClothesLabAnimationPreset>(i);
            if (ImGui::Selectable(clothesLabAnimationPresetDisplayName(preset),
                                  controller_->animationPreset() == preset)) {
                controller_->setAnimationPreset(preset);
                invalidateValidation();
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button(controller_->animationPlaying() ? "Pause" : "Play")) {
        controller_->setAnimationPlaying(!controller_->animationPlaying());
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset Pose")) {
        controller_->resetAnimation();
        controller_->setAnimationPreset(ClothesLabAnimationPreset::Idle);
    }
    ImGui::SameLine();
    if (ImGui::Button("Walk")) {
        controller_->setAnimationPreset(ClothesLabAnimationPreset::Walking);
        controller_->setAnimationPlaying(true);
    }
    float animationTime = static_cast<float>(controller_->animationTime());
    if (ImGui::SliderFloat("Preview Time (s)", &animationTime, 0.0f, 4.0f,
                           "%.2f"))
        controller_->seekAnimation(animationTime);
    ImGui::TextDisabled("Poses use existing skeleton/pose systems. Walking "
                        "deforms every equipped garment through the shared "
                        "skeleton attachment path.");
}


void ClothesLabWidget::renderShowcaseSection() {
    ImGui::TextUnformatted("Interactive Showcase");
    if (ImGui::Button("Start Demo"))
        controller_->startShowcase();
    ImGui::SameLine();
    if (ImGui::Button("Pause"))
        controller_->pauseShowcase();
    ImGui::SameLine();
    if (ImGui::Button("Restart"))
        controller_->restartShowcase();
    float showcaseTime = static_cast<float>(controller_->showcaseTime());
    if (ImGui::SliderFloat("Showcase Time (s)", &showcaseTime, 0.0f,
                           static_cast<float>(controller_->showcaseDuration()),
                           "%.2f")) {
        controller_->pauseShowcase();
        controller_->applyShowcaseStateAtTime(showcaseTime);
    }
    ImGui::Text("State: %s | Outfit: %s | Duration: %.1f s",
                controller_->showcasePlaying() ? "Playing" : "Paused",
                controller_->showcaseCurrentOutfitId().empty()
                    ? "(workspace)"
                    : controller_->showcaseCurrentOutfitId().c_str(),
                controller_->showcaseDuration());
    if (ImGui::BeginCombo("Showcase Outfit", showcaseOutfitId_)) {
        for (const std::string& id : controller_->showcaseOutfitIds()) {
            const OutfitDefinition* outfit =
                controller_->outfitLibrary().find(id);
            const std::string label = outfit
                ? outfit->name + " (" + std::to_string(outfit->instances.size()) +
                      " garments)"
                : id;
            if (ImGui::Selectable(label.c_str(),
                                  std::strcmp(showcaseOutfitId_, id.c_str()) == 0)) {
                std::snprintf(showcaseOutfitId_, sizeof(showcaseOutfitId_), "%s",
                              id.c_str());
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Select Showcase Outfit")) {
        if (controller_->showcaseOutfit(showcaseOutfitId_))
            invalidateValidation();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset Pose")) {
        controller_->setAnimationPreset(ClothesLabAnimationPreset::Idle);
        controller_->setAnimationPlaying(false);
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset Camera")) {
        controller_->requestCameraView(ClothesLabCameraView::ThreeQuarter);
    }
    ImGui::TextDisabled("The 4 s showcase shows Casual -> Winter -> Urban -> "
                        "material/detail close-up -> walking movement -> final "
                        "layered Winter. All five outfits are selectable here.");
    ImGui::Separator();
    ImGui::TextUnformatted("Guided Interactive Walkthrough");
    if (!controller_->walkthroughActive()) {
        ImGui::TextDisabled("13 real workflow steps: browse, search, preview, "
                            "equip, fit/clearance, fabric, layering, inspect, "
                            "animation, save and reload.");
        if (ImGui::Button("Start Guided Walkthrough"))
            controller_->startWalkthrough();
        return;
    }
    const int step = controller_->walkthroughStep();
    ImGui::Text("Step %d / %d - %s", step + 1,
                ClothesLabController::kWalkthroughStepCount,
                ClothesLabController::walkthroughStepTitle(step));
    ImGui::TextWrapped("%s",
                       ClothesLabController::walkthroughStepDescription(step));
    ImGui::ProgressBar(static_cast<float>(step + 1) /
                           static_cast<float>(
                               ClothesLabController::kWalkthroughStepCount),
                       ImVec2(-1.0f, 0.0f));
    if (controller_->walkthroughPaused())
        ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.35f, 1.0f),
                           "Walkthrough paused");
    ImGui::BeginDisabled(controller_->walkthroughPaused());
    if (ImGui::Button("Run This Step")) {
        if (controller_->runWalkthroughStep(step))
            invalidateValidation();
    }
    ImGui::SameLine();
    if (ImGui::Button("Next")) {
        if (controller_->walkthroughNext())
            invalidateValidation();
    }
    ImGui::SameLine();
    if (ImGui::Button("Run & Next")) {
        if (controller_->walkthroughNext())
            invalidateValidation();
    }
    ImGui::EndDisabled();
    if (ImGui::Button("Previous")) {
        controller_->walkthroughPrevious();
        invalidateValidation();
    }
    ImGui::SameLine();
    if (ImGui::Button(controller_->walkthroughPaused() ? "Resume"
                                                       : "Pause")) {
        controller_->setWalkthroughPaused(!controller_->walkthroughPaused());
    }
    ImGui::SameLine();
    if (ImGui::Button("Restart Walkthrough")) {
        if (controller_->restartWalkthrough()) invalidateValidation();
    }
    ImGui::SameLine();
    if (ImGui::Button("Skip / Exit")) {
        controller_->exitWalkthrough();
    }
    ImGui::TextDisabled("You can explore any control independently; the "
                        "walkthrough only changes state when you run a step.");
}

void ClothesLabWidget::renderValidationSection() {
    if (ImGui::Button("Validate Current Outfit")) rememberValidation();
    if (hasValidationReport_) {
        ImGui::Text("%zu error(s), %zu warning(s)",
                    validationReport_.errorCount(),
                    validationReport_.warningCount());
        if (showValidation_) {
            if (ImGui::BeginChild("##validationReport", ImVec2(0.0f, 140.0f),
                                  true)) {
                if (validationReport_.issues.empty())
                    ImGui::TextUnformatted("Outfit is valid.");
                for (const OutfitValidationIssue& issue :
                     validationReport_.issues) {
                    ImGui::TextColored(
                        issue.error ? ImVec4(1.0f, 0.4f, 0.35f, 1.0f)
                                    : ImVec4(1.0f, 0.8f, 0.4f, 1.0f),
                        "%s", issue.code.c_str());
                    ImGui::SameLine();
                    ImGui::TextWrapped("%s", issue.message.c_str());
                }
            }
            ImGui::EndChild();
        }
    } else {
        ImGui::TextDisabled("Run validation to inspect compatibility, "
                            "fit and inter-garment clearance.");
    }
    ImGui::Text("Fit builds: %u   Reused: %u   Material builds: %u",
                controller_->runtime().fitBuildCount(),
                controller_->runtime().fitReuseCount(),
                controller_->runtime().materialBuildCount());
    ImGui::Text("CPU profile: %.2f ms over %llu timed calls",
                controller_->runtime().profiler().totalMs() +
                    controller_->profiler().totalMs(),
                static_cast<unsigned long long>(
                    controller_->runtime().profiler().totalCalls() +
                    controller_->profiler().totalCalls()));
    ImGui::TextDisabled("Render pack: %.3f ms (%u words, %u bytes)",
                        controller_->renderStats().packMilliseconds,
                        controller_->renderStats().wordCount,
                        controller_->renderStats().wordBytes);
}

void ClothesLabWidget::renderViewportBars() {
    const ImGuiIO& io = ImGui::GetIO();
    const float leftW = std::clamp(io.DisplaySize.x * 0.24f, 235.0f, 360.0f);
    const float rightW = std::clamp(io.DisplaySize.x * 0.28f, 290.0f, 440.0f);
    const float centerW = std::max(220.0f,
        io.DisplaySize.x - leftW - rightW - 24.0f);
    const float centerX = leftW + 12.0f;

    ImGui::SetNextWindowPos(ImVec2(centerX, 8.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(centerW, 58.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("###ClothesLabToolbar", nullptr,
                      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                      ImGuiWindowFlags_NoSavedSettings)) {
        // Collapsed/hidden window: no contents but End() is still required.
    } else {
        ImGui::TextDisabled("Drag viewport to orbit | scroll zoom | RMB pan");
        if (ImGui::Button("Front"))
            controller_->requestCameraView(ClothesLabCameraView::Front);
        ImGui::SameLine();
        if (ImGui::Button("Side"))
            controller_->requestCameraView(ClothesLabCameraView::Side);
        ImGui::SameLine();
        if (ImGui::Button("Rear"))
            controller_->requestCameraView(ClothesLabCameraView::Rear);
        ImGui::SameLine();
        if (ImGui::Button("3/4"))
            controller_->requestCameraView(ClothesLabCameraView::ThreeQuarter);
        ImGui::SameLine();
        if (ImGui::Button("Torso"))
            controller_->requestCameraView(ClothesLabCameraView::CloseUpTorso);
        ImGui::SameLine();
        if (ImGui::Button("Waist"))
            controller_->requestCameraView(ClothesLabCameraView::CloseUpWaist);
        ImGui::SameLine();
        if (ImGui::Button("Feet"))
            controller_->requestCameraView(ClothesLabCameraView::CloseUpFeet);
        ImGui::SameLine();
        if (ImGui::Button("Rotate +15"))
            controller_->setCharacterRotationDeg(
                controller_->characterRotationDeg() + 15.0f);
        ImGui::SameLine();
        if (ImGui::Button("Rotate -15"))
            controller_->setCharacterRotationDeg(
                controller_->characterRotationDeg() - 15.0f);
    }
    ImGui::End();

    ImGui::SetNextWindowPos(ImVec2(centerX, io.DisplaySize.y - 38.0f),
                            ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(centerW, 30.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("###ClothesLabFooter", nullptr,
                      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                      ImGuiWindowFlags_NoSavedSettings)) {
        // Collapsed/hidden window: no contents but End() is still required.
    } else {
        const ClothesLabRenderStats& stats = controller_->renderStats();
        const float fps = io.Framerate > 0.0f ? io.Framerate : 0.0f;
        ImGui::TextDisabled("Outfit: %zu  |  Render: %u garment field(s), "
                            "%u words  |  UI %.1f FPS",
                            controller_->runtime().instances().size(),
                            stats.garmentBodyCount + stats.previewBodyCount,
                            stats.wordCount, fps);
        if (controller_->previewActive()) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.45f, 0.8f, 1.0f, 1.0f),
                               "| PREVIEW: %s",
                               controller_->previewGarmentId().c_str());
        }
        if (!controller_->lastError().empty()) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "| %s",
                               controller_->lastError().c_str());
        }
    }
    ImGui::End();
}

void ClothesLabWidget::renderConfirmModals() {
    // Popup calls happen inside the frame where OpenPopup was issued; since we
    // render modals after panels, use the names directly.
    if (ImGui::BeginPopupModal("Confirm Clear Outfit", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Remove every equipped garment from the active "
                           "outfit? Saved outfits are not affected.");
        if (pendingConfirm_ != PendingConfirm::ClearOutfit) {
            // Opened elsewhere/persisted stale; cancel safely.
            if (ImGui::Button("Close", ImVec2(110, 0))) ImGui::CloseCurrentPopup();
        } else {
            if (ImGui::Button("Confirm", ImVec2(110, 0))) {
                controller_->clearOutfit();
                invalidateValidation();
                pendingConfirm_ = PendingConfirm::None;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(110, 0))) {
                pendingConfirm_ = PendingConfirm::None;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Confirm Delete Outfit", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Delete saved outfit '%s'?",
                           pendingOutfitId_.c_str());
        if (ImGui::Button("Confirm", ImVec2(110, 0))) {
            controller_->deleteOutfit(pendingOutfitId_);
            pendingConfirm_ = PendingConfirm::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(110, 0))) {
            pendingConfirm_ = PendingConfirm::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Confirm Overwrite Outfit", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Overwrite saved outfit '%s' with the current "
                           "outfit?",
                           pendingOutfitId_.c_str());
        if (ImGui::Button("Confirm", ImVec2(110, 0))) {
            controller_->saveCurrentOutfit(pendingOutfitId_, pendingOutfitName_,
                                           saveDescriptionBuffer_, true);
            invalidateValidation();
            pendingConfirm_ = PendingConfirm::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(110, 0))) {
            pendingConfirm_ = PendingConfirm::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopupModal("Confirm Reset Outfits", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("Restore the built-in outfit library and discard "
                           "custom saved outfits from memory?");
        if (ImGui::Button("Confirm", ImVec2(110, 0))) {
            controller_->resetOutfitLibraryDefaults();
            invalidateValidation();
            pendingConfirm_ = PendingConfirm::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(110, 0))) {
            pendingConfirm_ = PendingConfirm::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
