#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/HairBiologyProfile.hpp"
#include "src/geometry/character/CharacterHairGpuHeader.hpp"
#include "src/geometry/character/CharacterHairStrand.hpp"

// Compact bounded GPU hair fibre representation appended immediately after
// the unchanged 286-word (4,576 B) version-3 CharacterSkinGpuSidecar inside
// the existing set-2 binding-7 character word buffer. No new descriptor set,
// binding, pipeline or second character renderer is introduced; the 192 B
// DynamicSdfBodyGpu record, skin sidecar layout/nail offset and combined-field
// packing remain byte-identical. The hair block offset is derived as
// `skinWordOffset + 286`, and the shader validates its version/flags/bounds
// against DynamicSdfParamsGpu.counts.z.
//
// Version 1 layout (all words are vec4 = 16 B, std430-friendly, no padding):
//   header[8] at block word 0 (bytes 0..127):
//     [0] (version=1, headerWords=8, strandWords=6, nodeWords=4)
//     [1] (totalWords, strandOffset=8, strandCount, nodeOffset)
//     [2] (nodeCount, rootNode, flags bit0=visible, diagnosticMode 0..6)
//     [3] (eumelanin, pheomelanin, greyWhiteFraction, fibreVariation)
//     [4] (roughness, specularStrength, clumping, asymmetry)
//     [5] (curlRadiusMm, waviness, taper, inclinationDegrees)
//     [6] (nearLodDistanceM, mediumLodDistanceM, farLodDistanceM,
//          densityScale)
//     [7] (minRenderRadiusMicrometres, capBlend, hairlineHeight,
//          temporalRecession; diagnostic/readout metadata)
//   strands[strandCount * 6] at word 8 (byte 128), 96 B per fibre:
//     [s*6+0] (root.xyz metres, rootRadius metres)
//     [s*6+1] (mid.xyz metres, midRadius metres)
//     [s*6+2] (tip.xyz metres, tipRadius metres)
//     [s*6+3] (rootNormal.xyz, packed meta bits as IEEE-754 bit pattern)
//     [s*6+4] (eumelanin, pheomelanin, greyWhite, tone)
//     [s*6+5] (curlRadiusMm, waviness, roughness, specularStrength)
//   Meta bits in word 3.w (uint32 reinterpreted through float bits):
//     bits 0..4   HairDomain id (0..19)
//     bits 5..10  CharacterMaterialStyle id (0..63; Hair/Eyelash)
//     bits 11..17 clumping quantised 0..127
//     bits 18..24 asymmetry quantised 0..127
//     bits 25..31 variantRank 0..127 (stable LOD/seed tie-break)
//   BVH nodes[nodeCount * 4] at word nodeOffset, 64 B per node:
//     [n*4+0] (boundsMin.xyz, leftChild / leaf startStrand as float int)
//     [n*4+1] (boundsMax.xyz, rightChild / leaf strandCount as float int)
//     [n*4+2] (isLeaf 0/1, startStrand, strandCount, maxRadius)
//     [n*4+3] (reserved zeros)
//   totalWords = 8 + strandCount*6 + nodeCount*4; nodeCount <= 2*N-1.
// Maximum structural capacity is kMaxStrands=8192 (word budget
// kMaxWords=114,692 vec4 = 1,835,072 B worst case including header and BVH);
// append() also honours a caller-supplied absolute word capacity (the renderer
// binding-7 limit kCharacterSdfMaxWords=262,144 vec4 = 4 MiB) and shrinks the
// deterministic prefix if necessary. No unbounded allocation is possible.
class CharacterHairGpuBuffer {
public:
    static constexpr uint32_t kVersion = 1u;
    static constexpr uint32_t kHeaderWords = 8u;
    static constexpr uint32_t kStrandWords = 6u;
    static constexpr uint32_t kNodeWords = 4u;
    static constexpr uint32_t kMaxStrands = 8192u;
    static constexpr uint32_t kLeafMaxStrands = 4u;
    static constexpr uint32_t kMaxWords =
        kHeaderWords + kMaxStrands * kStrandWords +
        (2u * kMaxStrands - 1u) * kNodeWords;
    static constexpr float kNearLodDistanceM = 0.90f;
    static constexpr float kMediumLodDistanceM = 1.80f;
    static constexpr float kFarLodDistanceM = 3.20f;
    static constexpr float kMinRenderRadiusMicrometres = 30.0f;
    static constexpr float kCapBlend = 0.35f;
    static constexpr uint32_t kFlagVisible = 1u;

    static uint32_t nodeCountForStrands(uint32_t strandCount);
    static uint32_t wordCountForStrands(uint32_t strandCount,
                                        uint32_t nodeCount = 0u);
    // Largest deterministic strand prefix that fits within `availableWords`
    // (excluding header if availableWords < header? returns 0 then).
    static uint32_t maxStrandsForWordBudget(uint32_t availableWords);

    static uint32_t packMetaBits(const CharacterHairStrand& strand);
    static void unpackMetaBits(uint32_t bits, HairDomain& domain,
                               CharacterMaterialStyle& material,
                               float& clumping, float& asymmetry,
                               uint32_t& variantRank);

    // Appends a complete version-1 hair block to `words`. `wordCapacity` is the
    // absolute maximum vector>size allowed by the renderer (for example
    // kCharacterSdfMaxWords). The input strands are truncated deterministically
    // to the bounded prefix that fits; invalid strands are rejected. Returns
    // false only when there is not even room for the header. `outOffset` is
    // the block's starting vec4 word index (expected to equal skinOffset+286).
    static bool append(std::vector<glm::vec4>& words,
                       const std::vector<CharacterHairStrand>& strands,
                       const HairBiologyProfile& profile,
                       uint32_t diagnosticMode,
                       uint32_t wordCapacity,
                       uint32_t& outOffset);

    static bool decodeHeader(const std::vector<glm::vec4>& words,
                             uint32_t offset, CharacterHairGpuHeader& out);
    static bool decodeStrand(const std::vector<glm::vec4>& words,
                             uint32_t offset, uint32_t index,
                             CharacterHairStrand& out);
    static bool decodeNode(const std::vector<glm::vec4>& words,
                           uint32_t offset, uint32_t nodeIndex,
                           glm::vec3& boundsMin, glm::vec3& boundsMax,
                           bool& isLeaf, uint32_t& start, uint32_t& count,
                           float& maxRadius);
    static bool decodeHeaderAfterSkin(const std::vector<glm::vec4>& words,
                                      uint32_t skinOffset,
                                      CharacterHairGpuHeader& out);
};
