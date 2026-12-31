#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"
#include "src/geometry/character/CharacterSdfPackedField.hpp"
#include "src/geometry/character/CharacterSdfQueryStats.hpp"

// Shared CPU/GPU character SDF composition model. Groups primitives into
// explicit (tissue layer, material style, surface connectivity group) domains,
// evaluates each domain with the ordered polynomial smooth union and takes a
// hard minimum between domains. A two-level bounding-volume hierarchy
// (surface domains -> primitives) provides exact conservative spatial pruning.
// The same model produces the word buffer uploaded to the GPU and is the CPU
// reference used by the deformer, tests and diagnostics.
class CharacterSdfModel {
public:
    CharacterSdfModel() = default;

    void clear();
    void build(const std::vector<CharacterPrimitive>& primitives,
               float blendScale = 1.0f);
    bool valid() const;

    uint32_t primitiveCount() const;
    // Maximum subtractive CSG cuts packed/evaluated per composition domain
    // (authoritative CPU/GPU cap; mirrored by RaymarchDynamicSdf.glsl).
    uint32_t csgCutCapacityPerDomain() const;
    // Number of subtractive cuts dropped because a domain exceeded the cap or
    // the packed primitive range. Zero for all valid production skull models.
    uint32_t truncatedCsgCutCount() const;
    uint32_t surfaceGroupCount() const;
    uint32_t domainCount() const;
    uint32_t primitiveNodeCount() const;
    uint32_t groupNodeCount() const;
    uint32_t sweepStationCount() const;
    float maxBlendRadius() const;
    glm::vec3 boundsMin() const;
    glm::vec3 boundsMax() const;

    // Combined field evaluation. layerMask restricts which tissue-layer
    // domains contribute (hard minimum across selected layers).
    float evaluate(const glm::vec3& point,
                   uint64_t layerMask = kAllAnatomicalLayersMask,
                   CharacterSdfQueryStats* stats = nullptr) const;
    float evaluateLayer(const glm::vec3& point, AnatomicalLayer layer,
                        CharacterSdfQueryStats* stats = nullptr) const;
    float evaluateWithLayerAndStyle(const glm::vec3& point,
                                    uint64_t layerMask,
                                    AnatomicalLayer& outLayer,
                                    CharacterMaterialStyle& outStyle,
                                    uint32_t& outSurfaceGroup,
                                    CharacterSdfQueryStats* stats = nullptr) const;
    void evaluateLayerDistances(
        const glm::vec3& point,
        std::array<float, kAnatomicalLayerCount>& outDistances) const;
    bool evaluateNormal(const glm::vec3& point, glm::vec3& outNormal,
                        uint64_t layerMask = kAllAnatomicalLayersMask,
                        float epsilon = 0.0005f,
                        CharacterSdfQueryStats* stats = nullptr) const;

    // Packs the exact GPU word records (set=2 binding=7 layout) and metadata.
    void packGpuWords(std::vector<glm::vec4>& outWords,
                      CharacterSdfPackedField& outField) const;

    // Evaluates directly from packed words (independent GPU-layout decoder)
    // for CPU/GPU representation consistency tests.
    static float evaluatePackedWords(
        const std::vector<glm::vec4>& words,
        const CharacterSdfPackedField& field, const glm::vec3& point,
        uint64_t layerMask, CharacterMaterialStyle* outStyle = nullptr,
        AnatomicalLayer* outLayer = nullptr,
        uint32_t* outSurfaceGroup = nullptr);

private:
    struct Impl;
    std::shared_ptr<const Impl> impl_;
};
