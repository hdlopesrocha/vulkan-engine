#include "src/ui/widgets/weather/components/LightWidget.hpp"

#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/world/lighting/DirectionalLight.hpp"
#include "src/world/lighting/PointLight.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

LightWidget::LightWidget(lighting::LightCollection* lights)
    : Widget("Scene Lights", WidgetCategory::World, u8"\uf0eb"), lights_(lights) {}

void LightWidget::setCollection(lighting::LightCollection* lights) {
    if (lights_ == lights) return;
    lights_ = lights;
    // The selected id belonged to the outgoing scene. Never resolve it against
    // the incoming collection by accident.
    selectedId_ = 0;
    nameBufferId_ = 0;
}

void LightWidget::syncSelection() {
    if (!lights_) {
        selectedId_ = 0;
        return;
    }
    if (selectedId_ != 0 && lights_->find(selectedId_)) return;
    selectedId_ = 0;
    const std::vector<lighting::Light*> items = lights_->all();
    if (!items.empty()) selectedId_ = items.front()->id();
    nameBufferId_ = 0;
}

void LightWidget::createLight() {
    if (!lights_) return;
    lighting::Light* created = nullptr;
    if (createType_ == static_cast<int>(lighting::LightType::Point)) {
        created = lights_->addPoint(
            "Point Light", glm::vec3(0.0f, 120.0f, 0.0f),
            glm::vec3(1.0f, 0.78f, 0.55f), 1000.0f,
            glm::vec3(1.0f, 0.09f, 0.032f), 1200.0f);
    } else {
        created = lights_->addDirectional(
            "Directional Light", glm::vec3(0.0f, -1.0f, 0.0f),
            glm::vec3(1.0f), 1.0f);
    }
    if (created) selectedId_ = created->id();
}

void LightWidget::deleteSelected() {
    if (!lights_ || selectedId_ == 0) return;
    lights_->remove(selectedId_);
    selectedId_ = 0;
    nameBufferId_ = 0;
    syncSelection();
}

void LightWidget::duplicateSelected() {
    if (!lights_ || selectedId_ == 0) return;
    if (lighting::Light* copy = lights_->duplicate(selectedId_)) {
        selectedId_ = copy->id();
        nameBufferId_ = 0;
    }
}

void LightWidget::drawLightList() {
    std::vector<lighting::Light*> items = lights_->all();

    ImGui::Text("Scene lights: %zu", items.size());
    ImGuiHelpers::SectionTitle("Create");
    const char* typeNames[lighting::kLightTypeCount] = {
        lighting::lightTypeName(lighting::LightType::Directional),
        lighting::lightTypeName(lighting::LightType::Point)};
    ImGui::Combo("Type", &createType_, typeNames,
                 static_cast<int>(lighting::kLightTypeCount));
    ImGui::SameLine();
    if (ImGui::Button("Create")) createLight();
    ImGuiHelpers::SetTooltipIfHovered(
        "Inserts a new light into the ACTIVE scene's collection only.");

    ImGui::BeginChild("##SceneLightList", ImVec2(0.0f, 190.0f), true);
    for (lighting::Light* light : items) {
        if (!light) continue;
        ImGui::PushID(static_cast<int>(light->id()));

        bool enabled = light->enabled();
        if (ImGui::Checkbox("##enabled", &enabled)) light->setEnabled(enabled);
        ImGuiHelpers::SetTooltipIfHovered("Enabled (contributes to rendering)");
        ImGui::SameLine();

        glm::vec3 swatch(1.0f);
        if (light->type() == lighting::LightType::Directional) {
            const auto& sun = static_cast<const lighting::DirectionalLight&>(*light);
            swatch = sun.getColor() * std::min(sun.getIntensity(), 1.0f);
        } else if (light->type() == lighting::LightType::Point) {
            const auto& point = static_cast<const lighting::PointLight&>(*light);
            swatch = point.getColor() * std::min(point.getIntensity(), 1.0f);
        }
        ImGui::ColorButton("##swatch",
                           ImVec4(std::clamp(swatch.r, 0.0f, 1.0f),
                                  std::clamp(swatch.g, 0.0f, 1.0f),
                                  std::clamp(swatch.b, 0.0f, 1.0f), 1.0f),
                           ImGuiColorEditFlags_NoTooltip,
                           ImVec2(14.0f, 14.0f));
        ImGui::SameLine();

        char label[192];
        std::snprintf(label, sizeof(label), "%s###select", light->name().c_str());
        if (ImGui::Selectable(label, selectedId_ == light->id())) {
            selectedId_ = light->id();
            nameBufferId_ = 0;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", lighting::lightTypeName(light->type()));
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void LightWidget::drawSelectedLight() {
    lighting::Light* light = lights_ ? lights_->find(selectedId_) : nullptr;
    if (!light) return;

    ImGui::Separator();
    if (nameBufferId_ != light->id()) {
        std::snprintf(nameBuffer_, sizeof(nameBuffer_), "%s",
                      light->name().c_str());
        nameBufferId_ = light->id();
    }
    if (ImGui::InputText("Name", nameBuffer_, sizeof(nameBuffer_))) {
        light->setName(nameBuffer_);
    }
    bool enabled = light->enabled();
    if (ImGui::Checkbox("Enabled", &enabled)) light->setEnabled(enabled);
    ImGui::SameLine();
    bool castShadows = light->castShadows();
    if (ImGui::Checkbox("Cast Shadows", &castShadows)) {
        light->setCastShadows(castShadows);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Per-light shadow opt-in. Settings > Shadows remains the master gate.");

    if (light->type() == lighting::LightType::Directional) {
        auto& sun = static_cast<lighting::DirectionalLight&>(*light);
        glm::vec3 color = sun.getColor();
        float colorArray[3] = {color.r, color.g, color.b};
        if (ImGui::ColorEdit3("Color", colorArray)) {
            sun.setColor(glm::vec3(colorArray[0], colorArray[1], colorArray[2]));
        }
        float intensity = sun.getIntensity();
        if (ImGui::SliderFloat("Intensity", &intensity, 0.0f, 8.0f, "%.2f")) {
            sun.setIntensity(intensity);
        }

        glm::vec3 direction = sun.getDirection();
        float directionArray[3] = {direction.x, direction.y, direction.z};
        if (ImGui::InputFloat3("Direction (to scene)", directionArray, "%.3f")) {
            sun.setDirection(glm::vec3(directionArray[0], directionArray[1],
                                       directionArray[2]));
        }
        ImGui::TextDisabled(
            "Direction points FROM the light TOWARD the scene (sun above = -Y).");

        float azimuth = 0.0f;
        float elevation = 0.0f;
        sun.getHorizonSpherical(azimuth, elevation);
        bool changed = false;
        if (ImGui::SliderFloat("Azimuth", &azimuth, -180.0f, 180.0f, "%.1f deg")) {
            changed = true;
        }
        ImGuiHelpers::SetTooltipIfHovered(
            "Horizontal angle: 0 = +Z, 90 = +X, +/-180 = -Z, -90 = -X");
        if (ImGui::SliderFloat("Elevation", &elevation, -89.0f, 89.0f,
                               "%.1f deg")) {
            changed = true;
        }
        ImGuiHelpers::SetTooltipIfHovered(
            "Elevation above the horizon: 0 = horizon, 90 = zenith");
        if (changed) sun.setFromHorizonSpherical(azimuth, elevation);

        ImGui::Text("Presets:");
        if (ImGui::Button("Top-Down")) {
            sun.setFromHorizonSpherical(0.0f, 89.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("Diagonal")) {
            sun.setFromHorizonSpherical(45.0f, 45.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("Side")) {
            sun.setFromHorizonSpherical(90.0f, 0.0f);
        }
        ImGui::SameLine();
        if (ImGui::Button("Low Angle")) {
            sun.setFromHorizonSpherical(45.0f, 15.0f);
        }
    } else if (light->type() == lighting::LightType::Point) {
        auto& point = static_cast<lighting::PointLight&>(*light);

        glm::vec3 position = point.getPosition();
        float positionArray[3] = {position.x, position.y, position.z};
        if (ImGui::InputFloat3("Position", positionArray, "%.1f")) {
            point.setPosition(
                glm::vec3(positionArray[0], positionArray[1], positionArray[2]));
        }

        glm::vec3 color = point.getColor();
        float colorArray[3] = {color.r, color.g, color.b};
        if (ImGui::ColorEdit3("Color", colorArray)) {
            point.setColor(glm::vec3(colorArray[0], colorArray[1], colorArray[2]));
        }
        float intensity = point.getIntensity();
        if (ImGui::DragFloat("Intensity", &intensity, 5.0f, 0.0f, 100000.0f,
                             "%.1f")) {
            point.setIntensity(intensity);
        }

        glm::vec3 attenuation = point.getAttenuation();
        ImGui::Text("Attenuation  A(d) = 1 / (kc + kl*d + kq*d^2)");
        bool attenuationChanged = false;
        attenuationChanged |= ImGui::DragFloat("Constant (kc)", &attenuation.x,
                                               0.01f, 0.0f, 100.0f, "%.3f");
        attenuationChanged |= ImGui::DragFloat("Linear (kl)", &attenuation.y,
                                               0.001f, 0.0f, 10.0f, "%.4f");
        attenuationChanged |= ImGui::DragFloat("Quadratic (kq)", &attenuation.z,
                                               0.001f, 0.0f, 10.0f, "%.4f");
        if (attenuationChanged) point.setAttenuation(attenuation);

        float range = point.getRange();
        if (ImGui::DragFloat("Range", &range, 1.0f, 0.0f, 10000.0f, "%.0f m")) {
            point.setRange(range);
        }
        ImGuiHelpers::SetTooltipIfHovered(
            "Optional effective cutoff in world units (0 = unlimited). Geometry "
            "past the range neither lights nor shadows the surface.");

        const float radii[] = {1.0f, 5.0f, 10.0f, 25.0f, 50.0f};
        ImGui::TextDisabled("Falloff:");
        for (float d : radii) {
            ImGui::SameLine();
            ImGui::Text("%.0fm %.3f", d, point.attenuationAt(d));
        }
    }

    ImGui::Separator();
    if (ImGui::Button("Duplicate")) duplicateSelected();
    ImGui::SameLine();
    if (ImGui::Button("Delete")) deleteSelected();
}

void LightWidget::render() {
    WindowGuard wg(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    renderContent();
}

void LightWidget::renderContent() {
    if (!lights_) {
        ImGui::TextDisabled(
            "No scene light collection bound (waiting for the active scene).");
        return;
    }
    syncSelection();
    drawLightList();
    drawSelectedLight();
}
