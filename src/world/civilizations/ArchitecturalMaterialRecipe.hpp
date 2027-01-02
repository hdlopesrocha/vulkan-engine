#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/ArchitecturalMaterialRole.hpp"

// Explicit architectural material recipe for one semantic role: the source
// procedural material base, default HSV pigment, catalogue identity and any
// documented renderer limitation. ArchitecturalPlan maps this recipe directly
// into `.vkmodel` materials (`base`, `hsv`, `procedural: true`).
struct ArchitecturalMaterialRecipe {
    ArchitecturalMaterialRole role = ArchitecturalMaterialRole::StoneWall;
    std::string name;
    int base = 0;
    std::string baseMaterialName;
    std::string family;
    std::string category;
    bool procedural = true;
    bool isPlaceholderBase = false; // true when no dedicated base exists yet
    glm::vec3 hsv{0.0f, 0.5f, 0.5f};
    std::string rendererLimitation;

    bool valid() const;
    geojson::Value toJson() const;
};

const std::vector<ArchitecturalMaterialRecipe>& architecturalMaterialRecipes();
const ArchitecturalMaterialRecipe& architecturalMaterialRecipe(
    ArchitecturalMaterialRole role);
bool architecturalMaterialValidateRecipe(const ArchitecturalMaterialRecipe& recipe,
                                         std::string* error = nullptr);
bool architecturalMaterialValidateAll(std::string* error = nullptr);
