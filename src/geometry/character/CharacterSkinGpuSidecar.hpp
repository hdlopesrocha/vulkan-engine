#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterNailFrame.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/SkinParameters.hpp"
#include "src/core/character/SkinPigmentation.hpp"

// Compact per-character skin material sidecar appended after the packed
// combined-field words in set=2 binding=7. It carries all effective global
// and per-region skin parameters, deformation-driven wrinkle drivers, an
// optional skin-inspection mode id, 20 posed nail digit frames and the
// dermatological chromophore controls without growing the 192 B
// DynamicSdfBodyGpu record (the body's otherwise unused cutMax.z stores the
// sidecar word offset).
//
// Version 3 layout (vec4 words; offsets are in vec4 words and bytes):
//   legacy-compatible prefix [0..211] = 848 B:
//     header[8] at word 0 (bytes 0..127):
//       [0] (version=3, regionCount=36, nailFrameCount=20, flags=1)
//       [1] (legacyMelanin, roughness, poreSize, sssStrength)
//       [2] (oiliness, wrinkleDepth, epidermisThicknessMm, dermisThicknessMm)
//       [3] (elasticity, tension, reserved, skinInspectionModeId 0..11)
//       [4] (poreFrequency, poreIntensity, microNormalStrength, fineDetailScale)
//       [5] (macroColourVariation, follicleIntensity, freckleIntensity, reserved)
//       [6] (leftHandNailRoughness, rightHandNailRoughness,
//            leftFootNailRoughness, rightFootNailRoughness)
//       [7] (leftHandLunulaVisibility, rightHandLunulaVisibility,
//            leftFootLunulaVisibility, rightFootLunulaVisibility)
//     regions[36 * 4] at word 8 (byte 128) .. word 151 (byte 2431):
//       [r*4+0] (roughness, pore, wrinkle, sss)
//       [r*4+1] (oiliness, legacyMelanin, thicknessMm, wrinkleDriver)
//       [r*4+2] (poreFrequency, poreIntensity, microNormal, fineDetail)
//       [r*4+3] (macroColour, follicle, freckle, reserved)
//     nailFrames[20 * 3] at word 152 (byte 2432) .. word 211 (byte 3391):
//       [f*3+0] (center.xyz, halfLength)
//       [f*3+1] (along.xyz, halfWidth)
//       [f*3+2] (dorsal.xyz, halfThickness)
//   version-3 pigmentation extension [212..285] = 296 B:
//     globalPigmentation[2] at word 212 (byte 3392):
//       [212] (chromophoreModelEnabled 0/1, eumelanin, pheomelanin,
//              oxyHaemoglobin)
//       [213] (deoxyHaemoglobin, carotenoid, reserved=0, reserved=0)
//     regionPigmentation[36 * 2] at word 214 (byte 3424) .. word 285 (byte 4575):
//       [r*2+0] (effective eumelanin, effective pheomelanin,
//                effective oxyHaemoglobin, effective deoxyHaemoglobin)
//       [r*2+1] (effective carotenoid, reserved=0, reserved=0, reserved=0)
// Total version 3: 286 vec4 words = 4,576 bytes.
//
// Legacy versions 1.5..2.5 decode the 212-word (8+144+60) prefix only and
// never reinterpret extension words as pigmentation; version 3 requires the
// full 286 words. The 192 B body record and 20x3 nail frame offsets (152) are
// unchanged.
class CharacterSkinGpuSidecar {
public:
    static constexpr uint32_t kVersion = 3u;
    static constexpr uint32_t kHeaderWords = 8u;
    static constexpr uint32_t kRegionWords = 4u;
    static constexpr uint32_t kNailFrameWords = 3u;
    static constexpr uint32_t kNailFrameCount = 20u;
    static constexpr uint32_t kLegacyTotalWords =
        kHeaderWords + kRegionWords * static_cast<uint32_t>(kCharacterRegionCount) +
        kNailFrameWords * kNailFrameCount;
    static constexpr uint32_t kRegionOffset = kHeaderWords;
    static constexpr uint32_t kNailFrameOffset =
        kRegionOffset + kRegionWords *
                            static_cast<uint32_t>(kCharacterRegionCount);
    static constexpr uint32_t kPigmentationHeaderOffset = kLegacyTotalWords;
    static constexpr uint32_t kPigmentationHeaderWords = 2u;
    static constexpr uint32_t kPigmentationRegionOffset =
        kPigmentationHeaderOffset + kPigmentationHeaderWords;
    static constexpr uint32_t kPigmentationRegionWords = 2u;
    static constexpr uint32_t kTotalWords =
        kPigmentationRegionOffset +
        kPigmentationRegionWords *
            static_cast<uint32_t>(kCharacterRegionCount);
    static_assert(kLegacyTotalWords == 212u, "legacy sidecar prefix");
    static_assert(kNailFrameOffset == 152u, "nail frame offset preserved");
    static_assert(kTotalWords == 286u, "version 3 sidecar word count");

    // Appends a complete version-3 sidecar block to `words` and returns its
    // starting word offset (also stored in DynamicSdfBodyGpu::cutMax.z).
    // Existing words are preserved verbatim. `inspectionMode` is the compact
    // skin inspection id (0 = normal shaded material, 1..11 = diagnostics).
    static uint32_t append(
        std::vector<glm::vec4>& words, const SkinParameters& skin,
        const std::array<float, kCharacterRegionCount>& wrinkleDrivers,
        const std::array<CharacterNailFrame, 20>& nailFrames,
        uint32_t inspectionMode = 0u,
        const std::array<float, 8>* nailAppearance = nullptr);

    // Rewrites an existing version-3 sidecar block in place without touching
    // surrounding combined-field words. Returns false when the destination is
    // too small.
    static bool overwrite(
        std::vector<glm::vec4>& words, uint32_t offset,
        const SkinParameters& skin,
        const std::array<float, kCharacterRegionCount>& wrinkleDrivers,
        const std::array<CharacterNailFrame, 20>& nailFrames,
        uint32_t inspectionMode = 0u,
        const std::array<float, 8>* nailAppearance = nullptr);

    // Normalised deformation wrinkle driver for one anatomical region derived
    // through SkinParameters::wrinkleField at a deterministic representative
    // rest point. This is the value uploaded per region to the shader.
    static float wrinkleDriverForRegion(const SkinParameters& skin,
                                        CharacterRegion region,
                                        float jointBendRad,
                                        float expressionWeight,
                                        float fatThicknessM,
                                        float postureStrain);

    // Version-dependent decoding. Legacy versions 1.5..2.5 require the
    // 212-word prefix; version 3 requires the 286-word block. Returns false
    // for unsupported versions, truncated blocks or out-of-range regions.
    static bool decodeSidecarVersion(const std::vector<glm::vec4>& words,
                                     uint32_t offset, uint32_t& outVersion);

    // CPU parity helpers used by contract tests.
    static bool decodeRegion(const std::vector<glm::vec4>& words,
                             uint32_t offset, CharacterRegion region,
                             float& roughness, float& pore, float& wrinkle,
                             float& sss, float& oiliness, float& melanin,
                             float& thicknessMm, float& wrinkleDriver);
    static bool decodeRegionTexture(const std::vector<glm::vec4>& words,
                                    uint32_t offset, CharacterRegion region,
                                    float& poreFrequency, float& poreIntensity,
                                    float& microNormalStrength,
                                    float& fineDetailScale,
                                    float& macroColourVariation,
                                    float& follicleIntensity,
                                    float& freckleIntensity);
    static bool decodePigmentationGlobal(const std::vector<glm::vec4>& words,
                                         uint32_t offset,
                                         SkinPigmentation& out);
    static bool decodePigmentationRegion(const std::vector<glm::vec4>& words,
                                         uint32_t offset,
                                         CharacterRegion region,
                                         float& eumelanin, float& pheomelanin,
                                         float& oxyHaemoglobin,
                                         float& deoxyHaemoglobin,
                                         float& carotenoid);
    static bool decodeInspectionMode(const std::vector<glm::vec4>& words,
                                     uint32_t offset, uint32_t& outMode);
    static bool decodeNailAppearance(const std::vector<glm::vec4>& words,
                                     uint32_t offset,
                                     std::array<float, 8>& out);
    static bool decodeNailFrame(const std::vector<glm::vec4>& words,
                                uint32_t offset, uint32_t frameIndex,
                                CharacterNailFrame& out);
};
