#include "src/world/scenes/SceneLightPresets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include <glm/gtc/constants.hpp>

#include "src/world/scenes/SceneType.hpp"

namespace scene {
namespace {

// Direction in the light-to-scene convention (see DirectionalLight). The
// weather system authors elevation above the horizon, so these helpers take the
// author-facing angle and negate it at the boundary.
lighting::DirectionalLight* addSun(lighting::LightCollection& lights,
                                   const char* name, float azimuthDeg,
                                   float elevationAboveHorizonDeg,
                                   const glm::vec3& color, float intensity) {
    lighting::DirectionalLight* sun = lights.addDirectional(
        name, glm::vec3(0.0f, -1.0f, 0.0f), color, intensity);
    sun->setFromHorizonSpherical(azimuthDeg, elevationAboveHorizonDeg);
    return sun;
}

lighting::PointLight* addPoint(lighting::LightCollection& lights,
                               const char* name, const glm::vec3& position,
                               const glm::vec3& color, float intensity,
                               const glm::vec3& attenuation, float range) {
    lighting::PointLight* light = lights.addPoint(
        name, position, color, intensity, attenuation, range);
    light->setCastShadows(true);
    return light;
}

} // namespace

void applySceneLightPreset(lighting::LightCollection& lights,
                           const std::string& typeId) {
    lights.clear();

    // The shared default is the engine's original Summer / Partly Cloudy /
    // Afternoon sun, so an untitled tab and Main keep their authored daylight.
    if (typeId.empty() || typeId == kEmptyType || typeId == kMainType) {
        addSun(lights, "Sun", 225.0f, 35.0f, glm::vec3(1.0f, 1.0f, 0.9f), 1.0f);
        return;
    }
    if (typeId == kOpenWorldType || typeId == kDynamicMaterialsType) {
        addSun(lights, "Sun", 210.0f, 40.0f, glm::vec3(1.0f, 0.98f, 0.92f),
               1.05f);
        return;
    }
    if (typeId == kLisbonType) {
        // Warm late-afternoon Atlantic light over the Tagus.
        addSun(lights, "Sun", 240.0f, 42.0f, glm::vec3(1.0f, 0.94f, 0.82f),
               1.15f);
        return;
    }
    if (typeId == kMadeiraType) {
        // Higher, brighter subtropical sun.
        addSun(lights, "Sun", 200.0f, 50.0f, glm::vec3(1.0f, 0.97f, 0.88f),
               1.1f);
        return;
    }
    if (typeId == kTestType) {
        // Neutral studio key plus one warm fill so the test catalogue shows
        // both a directional term and a local falloff.
        addSun(lights, "Studio Key", 45.0f, 35.0f, glm::vec3(1.0f), 1.0f);
        addPoint(lights, "Warm Fill", glm::vec3(130.0f, 90.0f, 80.0f),
                 glm::vec3(1.0f, 0.72f, 0.45f), 90.0f,
                 glm::vec3(1.0f, 0.09f, 0.032f), 500.0f);
        return;
    }
    if (typeId == kDesertType) {
        // Hot high-noon desert sun: warm, bright and slightly low to rake the
        // dunes and cast readable shadows from the plants and rocks.
        addSun(lights, "Desert Sun", 230.0f, 52.0f, glm::vec3(1.0f, 0.95f, 0.82f),
               1.22f);
        return;
    }
    if (typeId == kMusicType) {
        // Stage-like magenta key with a cool overhead fill.
        addSun(lights, "Stage Key", 300.0f, 25.0f, glm::vec3(1.0f, 0.72f, 0.95f),
               0.85f);
        addPoint(lights, "Overhead Magenta", glm::vec3(0.0f, 360.0f, 0.0f),
                 glm::vec3(1.0f, 0.25f, 0.85f), 2200.0f,
                 glm::vec3(1.0f, 0.05f, 0.008f), 1400.0f);
        return;
    }
    if (typeId == kPatternTestType) {
        addSun(lights, "Pattern Key", 135.0f, 55.0f, glm::vec3(0.9f, 0.95f, 1.0f),
               1.0f);
        return;
    }
    if (typeId == kBlendTestType) {
        addSun(lights, "Blend Key", 180.0f, 30.0f, glm::vec3(1.0f, 0.9f, 0.8f),
               1.05f);
        return;
    }
    if (typeId == kDisplacementTestType) {
        addSun(lights, "Displacement Key", 60.0f, 35.0f, glm::vec3(1.0f), 1.1f);
        return;
    }
    if (typeId == kSurfaceMappingTestType) {
        // Even studio key + soft fill for material/mapping inspection.
        addSun(lights, "Mapping Key", 60.0f, 42.0f, glm::vec3(1.0f), 1.05f);
        addPoint(lights, "Mapping Fill", glm::vec3(260.0f, 160.0f, 280.0f),
                 glm::vec3(1.0f, 0.86f, 0.70f), 420.0f,
                 glm::vec3(1.0f, 0.04f, 0.001f), 1400.0f);
        return;
    }
    if (typeId == kRealismTestType) {
        // Neutral daylight key with a low warm fill and cool sky fill so
        // shoreline foam, wet snow, brick chips and foliage read naturally.
        addSun(lights, "Realism Key", 220.0f, 38.0f,
               glm::vec3(1.0f, 0.96f, 0.90f), 1.08f);
        addPoint(lights, "Realism Cool Fill", glm::vec3(260.0f, 240.0f, 300.0f),
                 glm::vec3(0.80f, 0.88f, 1.0f), 300.0f,
                 glm::vec3(1.0f, 0.04f, 0.001f), 1600.0f);
        return;
    }
    if (typeId == kSdfMaterialTestType) {
        // Neutral studio key + soft fill for inspecting SDF geometry/material
        // detail without coloured-light bias.
        addSun(lights, "SDF Key", 215.0f, 42.0f, glm::vec3(1.0f, 0.98f, 0.94f),
               1.08f);
        addPoint(lights, "SDF Fill", glm::vec3(220.0f, 260.0f, 260.0f),
                 glm::vec3(0.82f, 0.88f, 1.0f), 360.0f,
                 glm::vec3(1.0f, 0.04f, 0.001f), 1400.0f);
        return;
    }
    if (typeId == kLightingTestType) {
        // A neutral key light plus five coloured point lights at different
        // heights, distances, colours, intensities and attenuation models.
        // They are deliberately independent: the Light widget can disable or
        // move each one to reproduce the documented test configurations.
        addSun(lights, "Key Sun", 215.0f, 38.0f, glm::vec3(1.0f, 0.95f, 0.86f),
               1.0f);
        addPoint(lights, "Red Key", glm::vec3(-300.0f, 160.0f, 180.0f),
                 glm::vec3(1.0f, 0.08f, 0.05f), 1200.0f,
                 glm::vec3(1.0f, 0.09f, 0.032f), 800.0f);
        addPoint(lights, "Green Rim", glm::vec3(300.0f, 120.0f, -160.0f),
                 glm::vec3(0.08f, 1.0f, 0.12f), 1100.0f,
                 glm::vec3(1.0f, 0.09f, 0.032f), 800.0f);
        addPoint(lights, "Blue Top", glm::vec3(0.0f, 420.0f, 0.0f),
                 glm::vec3(0.12f, 0.25f, 1.0f), 2200.0f,
                 glm::vec3(1.0f, 0.05f, 0.008f), 1400.0f);
        addPoint(lights, "Warm Low", glm::vec3(80.0f, 30.0f, 360.0f),
                 glm::vec3(1.0f, 0.45f, 0.08f), 700.0f,
                 glm::vec3(1.0f, 0.14f, 0.07f), 600.0f);
        addPoint(lights, "Cyan Side", glm::vec3(-360.0f, 70.0f, -40.0f),
                 glm::vec3(0.05f, 0.85f, 1.0f), 900.0f,
                 glm::vec3(1.0f, 0.09f, 0.032f), 700.0f);

        // Headless performance/capture profiles. This only selects the scene's
        // INITIAL collection; runtime control is still the normal Light widget.
        //   VULKAN_LIGHT_PROFILE=directional|point|points|mixed
        //   VULKAN_LIGHT_COUNT=<0..32>  replaces the point set with a ring
        auto removePoints = [&lights]() {
            std::vector<uint32_t> ids;
            for (lighting::Light* light : lights.all()) {
                if (light->type() == lighting::LightType::Point) ids.push_back(light->id());
            }
            for (uint32_t id : ids) lights.remove(id);
        };
        auto removeDirectionals = [&lights]() {
            std::vector<uint32_t> ids;
            for (lighting::Light* light : lights.all()) {
                if (light->type() == lighting::LightType::Directional) ids.push_back(light->id());
            }
            for (uint32_t id : ids) lights.remove(id);
        };
        if (const char* profile = std::getenv("VULKAN_LIGHT_PROFILE")) {
            const std::string value(profile);
            if (value == "directional") {
                removePoints();
            } else if (value == "point") {
                removeDirectionals();
                removePoints();
                addPoint(lights, "Benchmark Point", glm::vec3(-300.0f, 160.0f, 180.0f),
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
                addPoint(lights, ("Bench Point " + std::to_string(i)).c_str(),
                         position, colors[i % 5], 900.0f,
                         glm::vec3(1.0f, 0.09f, 0.032f), 900.0f);
            }
        }
        return;
    }

    if (typeId == kWallDestructionType) {
        // Low golden-hour key raking across the brick faces plus a cool sky
        // fill so mortar recesses and fragment silhouettes read clearly.
        addSun(lights, "Wall Key", 238.0f, 27.0f,
               glm::vec3(1.0f, 0.93f, 0.82f), 1.25f);
        addPoint(lights, "Wall Rim", glm::vec3(-260.0f, 190.0f, -220.0f),
                 glm::vec3(0.72f, 0.84f, 1.0f), 180.0f,
                 glm::vec3(1.0f, 0.05f, 0.002f), 1400.0f);
        return;
    }
    if (typeId == kProceduralTextureLabType) {
        // Independent neutral studio rig; MyApp also re-applies the live
        // studio settings from the lab document every frame.
        addSun(lights, "Studio Key", 45.0f, 42.0f, glm::vec3(1.0f, 0.98f, 0.94f),
               1.10f);
        addPoint(lights, "Studio Fill", glm::vec3(220.0f, 170.0f, 240.0f),
                 glm::vec3(0.78f, 0.86f, 1.0f), 60.0f,
                 glm::vec3(1.0f, 0.04f, 0.001f), 1000.0f);
        addSun(lights, "Studio Rim", 215.0f, 28.0f, glm::vec3(1.0f, 0.86f, 0.72f),
               0.65f);
        return;
    }

    // Unknown/custom scene: keep the engine default rather than leaving the
    // scene unlit.
    addSun(lights, "Sun", 225.0f, 35.0f, glm::vec3(1.0f, 1.0f, 0.9f), 1.0f);
}

} // namespace scene
