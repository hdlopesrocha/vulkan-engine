#include "src/geometry/character/CharacterSkinGpuSidecar.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clamp01(float v) {
    if (!std::isfinite(v)) return 0.0f;
    return std::clamp(v, 0.0f, 1.0f);
}

glm::vec3 representativeRestPoint(CharacterRegion region) {
    switch (region) {
        case CharacterRegion::Head: return {0.0f, 1.70f, -0.02f};
        case CharacterRegion::Neck: return {0.0f, 1.50f, 0.03f};
        case CharacterRegion::Thorax: return {0.06f, 1.33f, 0.08f};
        case CharacterRegion::Abdomen: return {0.03f, 1.12f, 0.08f};
        case CharacterRegion::Pelvis: return {0.06f, 0.94f, 0.05f};
        case CharacterRegion::Face: return {0.03f, 1.61f, 0.08f};
        case CharacterRegion::LeftEye:
        case CharacterRegion::RightEye: return {0.03f, 1.64f, 0.08f};
        case CharacterRegion::LeftEar:
        case CharacterRegion::RightEar: return {0.07f, 1.61f, 0.0f};
        case CharacterRegion::Mouth: return {0.012f, 1.57f, 0.09f};
        case CharacterRegion::Nose: return {0.01f, 1.60f, 0.10f};
        default: break;
    }
    if (characterRegionIsHandDigit(region))
        return {characterRegionIsLeft(region) ? 0.21f : -0.21f, 0.83f,
                0.01f};
    if (characterRegionIsFootToes(region))
        return {characterRegionIsLeft(region) ? 0.09f : -0.09f, 0.035f,
                0.12f};
    const bool left = characterRegionIsLeft(region);
    const float x = left ? 0.18f : -0.18f;
    switch (region) {
        case CharacterRegion::LeftHand:
        case CharacterRegion::RightHand: return {x, 0.80f, 0.01f};
        case CharacterRegion::LeftForearm:
        case CharacterRegion::RightForearm: return {x, 1.02f, 0.02f};
        case CharacterRegion::LeftUpperArm:
        case CharacterRegion::RightUpperArm: return {x, 1.28f, 0.02f};
        case CharacterRegion::LeftThigh:
        case CharacterRegion::RightThigh: return {left ? 0.10f : -0.10f,
                                                  0.70f, 0.04f};
        case CharacterRegion::LeftLowerLeg:
        case CharacterRegion::RightLowerLeg: return {left ? 0.09f : -0.09f,
                                                     0.34f, -0.02f};
        case CharacterRegion::LeftFoot:
        case CharacterRegion::RightFoot: return {left ? 0.09f : -0.09f,
                                                 0.04f, 0.04f};
        default: return {0.0f, 1.1f, 0.06f};
    }
}

float decodedInspectionModeClamp(uint32_t inspectionMode) {
    return static_cast<float>(std::min(inspectionMode, 11u));
}

std::array<float, 8> resolvedNailAppearance(
    const std::array<float, 8>* nailAppearance) {
    std::array<float, 8> values{0.35f, 0.35f, 0.35f, 0.35f,
                                0.50f, 0.50f, 0.50f, 0.50f};
    if (nailAppearance) {
        for (size_t i = 0; i < values.size(); ++i) {
            const float value = (*nailAppearance)[i];
            values[i] = std::isfinite(value)
                ? std::clamp(value, 0.0f, 1.0f) : values[i];
        }
    }
    return values;
}

void writeSidecar(
    std::vector<glm::vec4>& words, uint32_t base, const SkinParameters& skin,
    const std::array<float, kCharacterRegionCount>& wrinkleDrivers,
    const std::array<CharacterNailFrame, 20>& nailFrames,
    uint32_t inspectionMode, const std::array<float, 8>* nailAppearance) {
    words[base + 0u] = glm::vec4(
        static_cast<float>(CharacterSkinGpuSidecar::kVersion),
        static_cast<float>(kCharacterRegionCount),
        static_cast<float>(CharacterSkinGpuSidecar::kNailFrameCount), 1.0f);
    words[base + 1u] = glm::vec4(skin.melanin, skin.roughness,
                                 skin.poreSize, skin.sssStrength);
    words[base + 2u] = glm::vec4(skin.oiliness, skin.wrinkleDepth,
                                 skin.epidermisThicknessMm,
                                 skin.dermisThicknessMm);
    words[base + 3u] = glm::vec4(skin.elasticity, skin.tension, 0.0f,
                                 decodedInspectionModeClamp(inspectionMode));
    words[base + 4u] = glm::vec4(skin.poreFrequency, skin.poreIntensity,
                                 skin.microNormalStrength,
                                 skin.fineDetailScale);
    words[base + 5u] = glm::vec4(skin.macroColourVariation,
                                 skin.follicleIntensity,
                                 skin.freckleIntensity, 0.0f);
    const std::array<float, 8> nail = resolvedNailAppearance(nailAppearance);
    words[base + 6u] = glm::vec4(nail[0], nail[1], nail[2], nail[3]);
    words[base + 7u] = glm::vec4(nail[4], nail[5], nail[6], nail[7]);
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        const CharacterRegion r = static_cast<CharacterRegion>(i);
        const uint32_t w = base + CharacterSkinGpuSidecar::kRegionOffset +
                           static_cast<uint32_t>(i) *
                               CharacterSkinGpuSidecar::kRegionWords;
        words[w + 0u] = glm::vec4(
            skin.regionRoughness(r), skin.regionPore(r),
            skin.regionWrinkle(r), skin.regionSss(r));
        words[w + 1u] = glm::vec4(
            skin.regionOiliness(r), skin.regionMelanin(r),
            skin.totalThicknessMm(r), clamp01(wrinkleDrivers[i]));
        words[w + 2u] = glm::vec4(
            skin.regionPoreFrequency(r), skin.regionPoreIntensity(r),
            skin.regionMicroNormal(r), skin.regionFineDetail(r));
        words[w + 3u] = glm::vec4(
            skin.regionMacroColour(r), skin.regionFollicle(r),
            skin.regionFreckle(r), 0.0f);
    }
    for (size_t i = 0; i < CharacterSkinGpuSidecar::kNailFrameCount; ++i) {
        const CharacterNailFrame& f = nailFrames[i];
        const uint32_t w = base + CharacterSkinGpuSidecar::kNailFrameOffset +
                           static_cast<uint32_t>(i) *
                               CharacterSkinGpuSidecar::kNailFrameWords;
        words[w + 0u] = glm::vec4(f.center, f.halfLength);
        words[w + 1u] = glm::vec4(f.along, f.halfWidth);
        words[w + 2u] = glm::vec4(f.dorsal, f.halfThickness);
    }
    const uint32_t h = base +
        CharacterSkinGpuSidecar::kPigmentationHeaderOffset;
    words[h + 0u] = glm::vec4(
        skin.pigmentation.useChromophoreModel ? 1.0f : 0.0f,
        skin.pigmentation.eumelanin, skin.pigmentation.pheomelanin,
        skin.pigmentation.oxyHaemoglobin);
    words[h + 1u] = glm::vec4(skin.pigmentation.deoxyHaemoglobin,
                              skin.pigmentation.carotenoid, 0.0f, 0.0f);
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        const CharacterRegion r = static_cast<CharacterRegion>(i);
        const uint32_t w = base +
            CharacterSkinGpuSidecar::kPigmentationRegionOffset +
            static_cast<uint32_t>(i) *
                CharacterSkinGpuSidecar::kPigmentationRegionWords;
        words[w + 0u] = glm::vec4(
            skin.regionEumelanin(r), skin.regionPheomelanin(r),
            skin.regionOxyHaemoglobin(r), skin.regionDeoxyHaemoglobin(r));
        words[w + 1u] = glm::vec4(skin.regionCarotenoid(r), 0.0f, 0.0f, 0.0f);
    }
}

bool validSidecarBounds(const std::vector<glm::vec4>& words, uint32_t offset,
                        uint32_t* outVersion = nullptr) {
    if (offset >= words.size()) return false;
    const float rawVersion = words[offset].x;
    if (!std::isfinite(rawVersion) || rawVersion < 1.5f ||
        rawVersion > 3.5f)
        return false;
    const bool version3 = rawVersion > 2.5f;
    const uint32_t required = version3
        ? CharacterSkinGpuSidecar::kTotalWords
        : CharacterSkinGpuSidecar::kLegacyTotalWords;
    if (static_cast<uint64_t>(offset) + required > words.size()) return false;
    if (outVersion) {
        if (version3) {
            *outVersion = 3u;
        } else {
            *outVersion = rawVersion < 1.75f ? 1u : 2u;
        }
    }
    return true;
}

}  // namespace

uint32_t CharacterSkinGpuSidecar::append(
    std::vector<glm::vec4>& words, const SkinParameters& skin,
    const std::array<float, kCharacterRegionCount>& wrinkleDrivers,
    const std::array<CharacterNailFrame, 20>& nailFrames,
    uint32_t inspectionMode,
    const std::array<float, 8>* nailAppearance) {
    const uint32_t offset = static_cast<uint32_t>(words.size());
    words.resize(offset + kTotalWords, glm::vec4(0.0f));
    writeSidecar(words, offset, skin, wrinkleDrivers, nailFrames,
                 inspectionMode, nailAppearance);
    return offset;
}

bool CharacterSkinGpuSidecar::overwrite(
    std::vector<glm::vec4>& words, uint32_t offset, const SkinParameters& skin,
    const std::array<float, kCharacterRegionCount>& wrinkleDrivers,
    const std::array<CharacterNailFrame, 20>& nailFrames,
    uint32_t inspectionMode, const std::array<float, 8>* nailAppearance) {
    if (static_cast<uint64_t>(offset) + kTotalWords > words.size())
        return false;
    writeSidecar(words, offset, skin, wrinkleDrivers, nailFrames,
                 inspectionMode, nailAppearance);
    return true;
}

float CharacterSkinGpuSidecar::wrinkleDriverForRegion(
    const SkinParameters& skin, CharacterRegion region, float jointBendRad,
    float expressionWeight, float fatThicknessM, float postureStrain) {
    return clamp01(skin.wrinkleField(region, representativeRestPoint(region),
                                     jointBendRad, expressionWeight,
                                     fatThicknessM, postureStrain));
}

bool CharacterSkinGpuSidecar::decodeSidecarVersion(
    const std::vector<glm::vec4>& words, uint32_t offset,
    uint32_t& outVersion) {
    return validSidecarBounds(words, offset, &outVersion);
}

bool CharacterSkinGpuSidecar::decodeRegion(const std::vector<glm::vec4>& words,
                                           uint32_t offset,
                                           CharacterRegion region,
                                           float& roughness, float& pore,
                                           float& wrinkle, float& sss,
                                           float& oiliness, float& melanin,
                                           float& thicknessMm,
                                           float& wrinkleDriver) {
    if (!validSidecarBounds(words, offset)) return false;
    const uint32_t i = static_cast<uint32_t>(region);
    if (i >= static_cast<uint32_t>(kCharacterRegionCount)) return false;
    const uint32_t w = offset + kRegionOffset + i * kRegionWords;
    roughness = words[w + 0u].x;
    pore = words[w + 0u].y;
    wrinkle = words[w + 0u].z;
    sss = words[w + 0u].w;
    oiliness = words[w + 1u].x;
    melanin = words[w + 1u].y;
    thicknessMm = words[w + 1u].z;
    wrinkleDriver = words[w + 1u].w;
    return true;
}

bool CharacterSkinGpuSidecar::decodeRegionTexture(
    const std::vector<glm::vec4>& words, uint32_t offset, CharacterRegion region,
    float& poreFrequency, float& poreIntensity, float& microNormalStrength,
    float& fineDetailScale, float& macroColourVariation,
    float& follicleIntensity, float& freckleIntensity) {
    if (!validSidecarBounds(words, offset)) return false;
    const uint32_t i = static_cast<uint32_t>(region);
    if (i >= static_cast<uint32_t>(kCharacterRegionCount)) return false;
    const uint32_t w = offset + kRegionOffset + i * kRegionWords;
    poreFrequency = words[w + 2u].x;
    poreIntensity = words[w + 2u].y;
    microNormalStrength = words[w + 2u].z;
    fineDetailScale = words[w + 2u].w;
    macroColourVariation = words[w + 3u].x;
    follicleIntensity = words[w + 3u].y;
    freckleIntensity = words[w + 3u].z;
    return true;
}

bool CharacterSkinGpuSidecar::decodePigmentationGlobal(
    const std::vector<glm::vec4>& words, uint32_t offset,
    SkinPigmentation& out) {
    uint32_t version = 0u;
    if (!validSidecarBounds(words, offset, &version) || version != 3u)
        return false;
    const uint32_t h = offset + kPigmentationHeaderOffset;
    SkinPigmentation result;
    result.useChromophoreModel = words[h + 0u].x > 0.5f;
    result.eumelanin = words[h + 0u].y;
    result.pheomelanin = words[h + 0u].z;
    result.oxyHaemoglobin = words[h + 0u].w;
    result.deoxyHaemoglobin = words[h + 1u].x;
    result.carotenoid = words[h + 1u].y;
    out = result;
    return true;
}

bool CharacterSkinGpuSidecar::decodePigmentationRegion(
    const std::vector<glm::vec4>& words, uint32_t offset,
    CharacterRegion region, float& eumelanin, float& pheomelanin,
    float& oxyHaemoglobin, float& deoxyHaemoglobin, float& carotenoid) {
    uint32_t version = 0u;
    if (!validSidecarBounds(words, offset, &version) || version != 3u)
        return false;
    const uint32_t i = static_cast<uint32_t>(region);
    if (i >= static_cast<uint32_t>(kCharacterRegionCount)) return false;
    const uint32_t w = offset + kPigmentationRegionOffset +
                       i * kPigmentationRegionWords;
    eumelanin = words[w + 0u].x;
    pheomelanin = words[w + 0u].y;
    oxyHaemoglobin = words[w + 0u].z;
    deoxyHaemoglobin = words[w + 0u].w;
    carotenoid = words[w + 1u].x;
    return true;
}

bool CharacterSkinGpuSidecar::decodeInspectionMode(
    const std::vector<glm::vec4>& words, uint32_t offset, uint32_t& outMode) {
    if (!validSidecarBounds(words, offset)) return false;
    outMode = static_cast<uint32_t>(words[offset + 3u].w + 0.5f);
    return true;
}

bool CharacterSkinGpuSidecar::decodeNailAppearance(
    const std::vector<glm::vec4>& words, uint32_t offset,
    std::array<float, 8>& out) {
    if (!validSidecarBounds(words, offset)) return false;
    const glm::vec4 a = words[offset + 6u];
    const glm::vec4 b = words[offset + 7u];
    out = {a.x, a.y, a.z, a.w, b.x, b.y, b.z, b.w};
    return true;
}

bool CharacterSkinGpuSidecar::decodeNailFrame(
    const std::vector<glm::vec4>& words, uint32_t offset, uint32_t frameIndex,
    CharacterNailFrame& out) {
    if (!validSidecarBounds(words, offset) || frameIndex >= kNailFrameCount)
        return false;
    const uint32_t w = offset + kNailFrameOffset + frameIndex * kNailFrameWords;
    out.center = glm::vec3(words[w + 0u]);
    out.halfLength = words[w + 0u].w;
    out.along = glm::vec3(words[w + 1u]);
    out.halfWidth = words[w + 1u].w;
    out.dorsal = glm::vec3(words[w + 2u]);
    out.halfThickness = words[w + 2u].w;
    out.toe = (frameIndex >= 5u && frameIndex < 10u) || frameIndex >= 15u;
    return out.halfLength > 0.0f;
}
