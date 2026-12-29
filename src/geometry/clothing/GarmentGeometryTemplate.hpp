#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/GeometryTemplateKey.hpp"
#include "src/core/clothing/GarmentBoneBinding.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSdfPackedField.hpp"

// Immutable reusable compiled garment geometry template. Primitives are
// grouped into component domains (surfaceGroup = 1 + component index) and
// evaluated through the existing CharacterSdfModel SDF/BVH/packing model.
// The template is independent of any character instance; fitted variants are
// cached separately keyed by body/fit parameters.
class GarmentGeometryTemplate {
public:
    GeometryTemplateKey key;
    std::string garmentId;
    uint32_t schemaVersion = 1;
    std::vector<CharacterPrimitive> primitives;
    // Metadata indexed by (surfaceGroup - 1).
    std::vector<std::string> componentIds;
    std::vector<std::string> componentMaterialSlots;
    // Stable material slot order used for per-instance material tables and
    // the low-5-bit material slot id packed into each primitive.
    std::vector<std::string> materialSlotNames;
    std::vector<std::vector<GarmentBoneBinding>> componentBindings;
    CharacterSdfModel model;
    glm::vec3 boundsMin{0.0f};
    glm::vec3 boundsMax{0.0f};
    bool valid_ = false;

    GarmentGeometryTemplate() = default;

    void buildModel();
    bool valid() const { return valid_ && model.valid(); }

    float evaluate(const glm::vec3& point,
                   CharacterSdfQueryStats* stats = nullptr) const;
    bool evaluateNormal(const glm::vec3& point, glm::vec3& outNormal,
                        float epsilon = 0.0005f) const;
    float conservativeStep(float approximateDistance) const;
    void packGpuWords(std::vector<glm::vec4>& outWords,
                      CharacterSdfPackedField& outField) const;

    // Returns a copy of the primitives with surfaceGroup shifted by groupBase
    // so several garment templates can be merged into one CharacterSdfModel
    // without domain collisions.
    std::vector<CharacterPrimitive> primitivesWithGroupBase(
        uint32_t groupBase) const;
    uint32_t componentCount() const { return model.surfaceGroupCount(); }
    uint32_t groupForComponent(const std::string& componentId) const;
    const std::string& componentIdForGroup(uint32_t group) const;
    const std::string& materialSlotForGroup(uint32_t group) const;
    uint32_t materialSlotIndexForSlot(const std::string& slot) const;
    uint32_t materialSlotIndexForGroup(uint32_t group) const;
    const std::vector<GarmentBoneBinding>* bindingsForGroup(
        uint32_t group) const;
    uint64_t computeContentHash() const;
};
