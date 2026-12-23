#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/GeometryTemplateKey.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Immutable reusable organic SDF geometry template. Every region instance
// references a key in CharacterGeometryLibrary; evaluation is local and
// placement/deformation stays per-instance. Evaluation groups primitives by
// tissue layer, applies polynomial smooth union inside each layer and a hard
// minimum across layers so tissue boundaries stay distinct.
class CharacterGeometryTemplate {
public:
    GeometryTemplateKey key;
    std::vector<CharacterPrimitive> primitives;
    glm::vec3 localBoundsMin{0.0f};
    glm::vec3 localBoundsMax{0.0f};

    CharacterGeometryTemplate();
    explicit CharacterGeometryTemplate(std::vector<CharacterPrimitive> list);

    bool valid() const;
    void sanitizeAndComputeBounds();
    float evaluateLocal(const glm::vec3& localPoint) const;
    float evaluateLayerLocal(const glm::vec3& localPoint,
                             AnatomicalLayer layer) const;
    float evaluateLocalWithLayer(const glm::vec3& localPoint,
                                 AnatomicalLayer& outLayer) const;
    glm::vec3 normalLocal(const glm::vec3& localPoint) const;
    float conservativeWorldDistance(float localDistance,
                                    const glm::vec3& scale) const;
    uint64_t computeContentHash() const;

    static float smoothMinDistance(float a, float b, float blendRadius);
    static float evaluatePrimitive(const CharacterPrimitive& primitive,
                                   const glm::vec3& localPoint);
    static void computePrimitiveBounds(const CharacterPrimitive& primitive,
                                       glm::vec3& outMin, glm::vec3& outMax);
};
