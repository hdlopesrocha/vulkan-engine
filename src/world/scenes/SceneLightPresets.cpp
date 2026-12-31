#include "src/world/scenes/SceneLightPresets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include <glm/gtc/constants.hpp>

#include "src/world/scenes/SceneType.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"
#include "src/world/scenes/document/SceneDocumentLight.hpp"

namespace scene {
namespace {

void applyDefaultSun(lighting::LightCollection& lights) {
    lighting::DirectionalLight* sun = lights.addDirectional(
        "Sun", glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(1.0f, 1.0f, 0.9f),
        1.0f);
    sun->setFromHorizonSpherical(225.0f, 35.0f);
}

void applyLightingTestEnvironmentOverrides(lighting::LightCollection& lights) {
    auto removePoints = [&lights]() {
        std::vector<uint32_t> ids;
        for (lighting::Light* light : lights.all()) {
            if (light->type() == lighting::LightType::Point) {
                ids.push_back(light->id());
            }
        }
        for (uint32_t id : ids) lights.remove(id);
    };
    auto removeDirectionals = [&lights]() {
        std::vector<uint32_t> ids;
        for (lighting::Light* light : lights.all()) {
            if (light->type() == lighting::LightType::Directional) {
                ids.push_back(light->id());
            }
        }
        for (uint32_t id : ids) lights.remove(id);
    };
    auto addPoint = [&lights](const char* name, const glm::vec3& position,
                              const glm::vec3& color, float intensity,
                              const glm::vec3& attenuation, float range) {
        lighting::PointLight* light = lights.addPoint(
            name, position, color, intensity, attenuation, range);
        light->setCastShadows(true);
        return light;
    };

    if (const char* profile = std::getenv("VULKAN_LIGHT_PROFILE")) {
        const std::string value(profile);
        if (value == "directional") {
            removePoints();
        } else if (value == "point") {
            removeDirectionals();
            removePoints();
            addPoint("Benchmark Point", glm::vec3(-300.0f, 160.0f, 180.0f),
                     glm::vec3(1.0f, 0.35f, 0.2f), 1200.0f,
                     glm::vec3(1.0f, 0.09f, 0.032f), 800.0f);
        } else if (value == "points") {
            removeDirectionals();
        }
    }
    if (const char* countText = std::getenv("VULKAN_LIGHT_COUNT")) {
        const int requested = std::atoi(countText);
        const int count = std::clamp(requested, 0, 32);
        removePoints();
        const glm::vec3 colors[] = {
            glm::vec3(1.0f, 0.15f, 0.1f), glm::vec3(0.15f, 1.0f, 0.2f),
            glm::vec3(0.2f, 0.35f, 1.0f), glm::vec3(1.0f, 0.55f, 0.1f),
            glm::vec3(0.1f, 0.9f, 1.0f)};
        for (int i = 0; i < count; ++i) {
            const float angle = glm::two_pi<float>() *
                                static_cast<float>(i) / std::max(1, count);
            const glm::vec3 position(std::cos(angle) * 380.0f,
                                     100.0f + static_cast<float>(i % 3) * 80.0f,
                                     std::sin(angle) * 380.0f);
            addPoint(("Bench Point " + std::to_string(i)).c_str(), position,
                     colors[i % 5], 900.0f,
                     glm::vec3(1.0f, 0.09f, 0.032f), 900.0f);
        }
    }
}

} // namespace

void applySceneLightPreset(lighting::LightCollection& lights,
                           const SceneDocument& document) {
    lights.clear();
    for (const SceneDocumentLight& source : document.lights) {
        if (source.type == SceneDocumentLight::Type::Directional) {
            lighting::DirectionalLight* light = lights.addDirectional(
                source.name, source.direction, source.color, source.intensity);
            light->setEnabled(source.enabled);
            light->setCastShadows(source.castShadows);
            if (source.spot)
                light->setSpot(source.spotPosition, source.spotBeamAngleDeg,
                               source.spotSoftness);
        } else {
            lighting::PointLight* light = lights.addPoint(
                source.name, source.position, source.color, source.intensity,
                source.attenuation, source.range);
            light->setEnabled(source.enabled);
            light->setCastShadows(source.castShadows);
        }
    }
    if (document.sceneType == kLightingTestType) {
        applyLightingTestEnvironmentOverrides(lights);
    }
    if (lights.empty()) applyDefaultSun(lights);
}

void applySceneLightPreset(lighting::LightCollection& lights,
                           const std::string& typeId) {
    SceneDocumentLibrary library;
    std::string error;
    if (library.loadBuiltins(&error)) {
        if (const SceneDocument* document = library.findByType(typeId)) {
            applySceneLightPreset(lights, *document);
            return;
        }
    }
    lights.clear();
    applyDefaultSun(lights);
}

} // namespace scene
