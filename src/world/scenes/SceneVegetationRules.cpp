#include "src/world/scenes/SceneVegetationRules.hpp"

#include <algorithm>

namespace {

VegetationRule rule(VegetationType type, float density, float minContribution,
                    float sharpness, glm::vec3 tint, float colourInfluence) {
    VegetationRule r;
    r.type = type;
    r.density = density;
    r.minContribution = minContribution;
    r.transitionSharpness = sharpness;
    r.tint = tint;
    r.colourInfluence = colourInfluence;
    return r;
}

} // namespace

std::vector<MaterialVegetationRules> buildSceneVegetationRules(
    const MaterialMixLibrary& library) {
    std::vector<MaterialVegetationRules> out;

    auto add = [&](const char* groupName,
                   std::vector<VegetationRule> rules) -> MaterialVegetationRules* {
        const int group = library.findGroup(groupName);
        if (group < 0) return nullptr;
        MaterialVegetationRules r;
        r.group = static_cast<uint32_t>(group);
        r.rules = std::move(rules);
        out.push_back(std::move(r));
        return &out.back();
    };

    // Grasslands: the tuft types that dominate grass materials, plus a few
    // scattered trees (sparse forest archetype).
    if (MaterialVegetationRules* grass = add("Grass", {
            rule(VegetationType::Grass, 1.00f, 0.02f, 1.0f,
                 glm::vec3(0.94f, 1.04f, 0.88f), 0.45f),
            rule(VegetationType::WildGrass, 0.35f, 0.10f, 1.4f,
                 glm::vec3(1.02f, 0.98f, 0.80f), 0.40f),
            rule(VegetationType::GroundPlant, 0.35f, 0.15f, 1.2f,
                 glm::vec3(0.92f, 1.00f, 0.84f), 0.35f),
            rule(VegetationType::Bush, 0.06f, 0.35f, 1.8f,
                 glm::vec3(0.90f, 1.00f, 0.86f), 0.25f),
            rule(VegetationType::Tree, 0.35f, 0.25f, 1.5f,
                 glm::vec3(0.96f, 1.00f, 0.90f), 0.25f),
        })) {
        grass->forest = sparseForestConfiguration();
    }
    if (MaterialVegetationRules* meadow = add("Ground Grass", {
            rule(VegetationType::Grass, 0.85f, 0.02f, 1.0f,
                 glm::vec3(0.98f, 1.02f, 0.86f), 0.45f),
            rule(VegetationType::GroundPlant, 0.45f, 0.10f, 1.2f,
                 glm::vec3(0.94f, 1.00f, 0.82f), 0.35f),
            rule(VegetationType::Tree, 0.25f, 0.30f, 1.6f,
                 glm::vec3(0.96f, 1.00f, 0.88f), 0.25f),
        })) {
        meadow->forest = sparseForestConfiguration();
    }

    // Forest floor: trees plus a shade-tolerant understory. The forest
    // configuration is the adjustable density/species block; the mapped OSM
    // woodland is painted with this group, so it is the densest authored
    // combination (dense archetype, tight spacing, dense fern/ground cover).
    if (MaterialVegetationRules* forest = add("Forest Floor", {
            rule(VegetationType::Tree, 1.00f, 0.05f, 1.0f,
                 glm::vec3(0.96f, 1.00f, 0.92f), 0.25f),
            rule(VegetationType::Bush, 0.85f, 0.08f, 1.1f,
                 glm::vec3(0.88f, 0.98f, 0.84f), 0.3f),
            rule(VegetationType::Fern, 0.80f, 0.15f, 1.3f,
                 glm::vec3(0.86f, 0.96f, 0.82f), 0.3f),
            rule(VegetationType::GroundPlant, 1.00f, 0.05f, 1.0f,
                 glm::vec3(0.90f, 0.96f, 0.84f), 0.35f),
            rule(VegetationType::Moss, 0.45f, 0.20f, 1.5f,
                 glm::vec3(0.82f, 0.94f, 0.78f), 0.3f),
            rule(VegetationType::Grass, 0.25f, 0.25f, 1.6f,
                 glm::vec3(0.92f, 1.00f, 0.86f), 0.4f),
        })) {
        forest->forest = denseForestConfiguration();
        forest->tint = glm::vec3(0.95f, 1.00f, 0.94f);
    }

    if (MaterialVegetationRules* leaves = add("Leaves", {
            rule(VegetationType::Tree, 0.75f, 0.20f, 1.3f,
                 glm::vec3(0.98f, 0.94f, 0.86f), 0.3f),
            rule(VegetationType::GroundPlant, 0.45f, 0.10f, 1.2f,
                 glm::vec3(0.94f, 0.92f, 0.82f), 0.35f),
            rule(VegetationType::Bush, 0.20f, 0.30f, 1.6f,
                 glm::vec3(0.90f, 0.92f, 0.82f), 0.25f),
        })) {
        leaves->forest = denseForestConfiguration();
    }

    if (MaterialVegetationRules* soil = add("Soil", {
            rule(VegetationType::Grass, 0.45f, 0.10f, 1.2f,
                 glm::vec3(0.96f, 0.99f, 0.84f), 0.4f),
            rule(VegetationType::Bush, 0.30f, 0.20f, 1.4f,
                 glm::vec3(0.92f, 0.96f, 0.86f), 0.3f),
            rule(VegetationType::Tree, 0.45f, 0.25f, 1.6f,
                 glm::vec3(0.96f, 0.98f, 0.90f), 0.25f),
            rule(VegetationType::GroundPlant, 0.30f, 0.15f, 1.3f,
                 glm::vec3(0.94f, 0.96f, 0.82f), 0.35f),
        })) {
        soil->forest = mediumForestConfiguration();
    }

    add("Rock", {
        rule(VegetationType::Moss, 0.14f, 0.20f, 2.0f,
             glm::vec3(0.84f, 0.94f, 0.78f), 0.3f),
        rule(VegetationType::GroundPlant, 0.05f, 0.35f, 2.2f,
             glm::vec3(0.88f, 0.94f, 0.82f), 0.2f),
    });

    add("Moss", {
        rule(VegetationType::Moss, 0.55f, 0.05f, 1.1f,
             glm::vec3(0.82f, 0.96f, 0.78f), 0.35f),
        rule(VegetationType::Fern, 0.20f, 0.20f, 1.5f,
             glm::vec3(0.86f, 0.98f, 0.82f), 0.3f),
    });

    add("Sand", {
        rule(VegetationType::WildGrass, 0.10f, 0.20f, 1.8f,
             glm::vec3(1.04f, 0.98f, 0.80f), 0.35f),
        rule(VegetationType::GroundPlant, 0.05f, 0.30f, 2.0f,
             glm::vec3(1.00f, 0.96f, 0.82f), 0.3f),
    });

    add("Mud", {
        rule(VegetationType::GroundPlant, 0.16f, 0.15f, 1.4f,
             glm::vec3(0.86f, 0.94f, 0.80f), 0.3f),
        rule(VegetationType::Moss, 0.12f, 0.25f, 1.8f,
             glm::vec3(0.82f, 0.92f, 0.78f), 0.25f),
    });

    add("Gravel", {
        rule(VegetationType::GroundPlant, 0.06f, 0.25f, 2.0f,
             glm::vec3(0.90f, 0.94f, 0.84f), 0.2f),
    });

    return out;
}

std::vector<ForestConfiguration> sceneForestConfigurations() {
    return {sparseForestConfiguration(), mediumForestConfiguration(),
            denseForestConfiguration(), veryDenseForestConfiguration()};
}
