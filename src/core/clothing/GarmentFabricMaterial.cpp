#include "src/core/clothing/GarmentFabricMaterial.hpp"

#include <algorithm>
#include <cmath>

namespace {

uint64_t fnvMix(uint64_t hash, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

uint64_t fnvString(uint64_t hash, const std::string& value) {
    const uint32_t len = static_cast<uint32_t>(value.size());
    hash = fnvMix(hash, &len, sizeof(len));
    return fnvMix(hash, value.data(), value.size());
}

float clampFinite(float v, float lo, float hi, float fallback) {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

}  // namespace

void GarmentFabricMaterial::setProfile(const GarmentFabricProfile& source) {
    profileId = source.id;
    name = source.name;
    family = source.family;
    pattern = source.pattern;
    baseColor = source.baseColor;
    roughness = source.roughness;
    metallic = source.metallic;
    specular = source.specular;
    normalStrength = source.normalStrength;
    bumpStrength = source.bumpStrength;
    aoStrength = source.aoStrength;
    surfaceVariation = source.surfaceVariation;
    weaveScale = source.weaveScale;
    orientationDeg = source.orientationDeg;
    patternContrast = source.patternContrast;
    roughnessVariation = source.roughnessVariation;
    detailScale = source.detailScale;
    wearAmount = source.wearAmount;
    fadeAmount = source.fadeAmount;
    fuzz = source.fuzz;
    wearEnabled = true;
    surfaceDetailIntensity = 1.0f;
    colorVariationScale = 1.0f;
}

bool GarmentFabricMaterial::configureFromProfile(
    const GarmentFabricLibrary& library, const std::string& profile,
    std::string* error) {
    const GarmentFabricProfile* source = library.find(profile);
    if (!source) {
        if (error) *error = "unknown fabric profile: " + profile;
        return false;
    }
    setProfile(*source);
    return validate(error);
}

bool GarmentFabricMaterial::validate(std::string* error) const {
    GarmentFabricProfile profile;
    profile.id = profileId;
    profile.name = name;
    profile.family = family;
    profile.pattern = pattern;
    profile.baseColor = baseColor;
    profile.roughness = roughness;
    profile.metallic = metallic;
    profile.specular = specular;
    profile.normalStrength = normalStrength;
    profile.bumpStrength = bumpStrength;
    profile.aoStrength = aoStrength;
    profile.surfaceVariation = surfaceVariation;
    profile.weaveScale = weaveScale;
    profile.orientationDeg = orientationDeg;
    profile.patternContrast = patternContrast;
    profile.roughnessVariation = roughnessVariation;
    profile.detailScale = detailScale;
    profile.wearAmount = wearAmount;
    profile.fadeAmount = fadeAmount;
    profile.fuzz = fuzz;
    if (!profile.validate(error)) return false;
    if (!std::isfinite(surfaceDetailIntensity) ||
        surfaceDetailIntensity < 0.0f || surfaceDetailIntensity > 2.0f) {
        if (error) *error = "surfaceDetailIntensity out of range";
        return false;
    }
    if (!std::isfinite(colorVariationScale) || colorVariationScale < 0.0f ||
        colorVariationScale > 2.0f) {
        if (error) *error = "colorVariationScale out of range";
        return false;
    }
    return true;
}

void GarmentFabricMaterial::setBaseColor(const glm::vec3& color) {
    baseColor = glm::clamp(color, glm::vec3(0.0f), glm::vec3(1.0f));
    if (!std::isfinite(baseColor.r)) baseColor.r = 0.5f;
    if (!std::isfinite(baseColor.g)) baseColor.g = 0.5f;
    if (!std::isfinite(baseColor.b)) baseColor.b = 0.5f;
}

void GarmentFabricMaterial::setRoughness(float value) {
    roughness = clampFinite(value, 0.02f, 1.0f, roughness);
}

void GarmentFabricMaterial::setSurfaceDetailIntensity(float value) {
    surfaceDetailIntensity = clampFinite(value, 0.0f, 2.0f, 1.0f);
}

void GarmentFabricMaterial::setTextileScale(float scale) {
    weaveScale = clampFinite(scale, 0.1f, 2000.0f, weaveScale);
}

void GarmentFabricMaterial::setBumpStrength(float strength) {
    bumpStrength = clampFinite(strength, 0.0f, 2.0f, bumpStrength);
}

void GarmentFabricMaterial::setNormalStrength(float strength) {
    normalStrength = clampFinite(strength, 0.0f, 2.0f, normalStrength);
}

void GarmentFabricMaterial::setPattern(GarmentFabricPattern value) {
    if (static_cast<uint32_t>(value) <
        static_cast<uint32_t>(GarmentFabricPattern::Count))
        pattern = value;
}

void GarmentFabricMaterial::setWearEnabled(bool enabled) {
    wearEnabled = enabled;
}

GarmentFabricGpuRecord GarmentFabricMaterial::packGpuRecord() const {
    GarmentFabricGpuRecord record;
    record.colorRoughness = glm::vec4(baseColor, roughness);
    record.surfaceParams = glm::vec4(metallic, specular,
        normalStrength * surfaceDetailIntensity,
        bumpStrength * surfaceDetailIntensity);
    record.patternParams = glm::vec4(weaveScale, orientationDeg,
        patternContrast * surfaceDetailIntensity,
        surfaceVariation * colorVariationScale);
    record.detailParams = glm::vec4(aoStrength, roughnessVariation,
        wearEnabled ? wearAmount : 0.0f,
        wearEnabled ? fadeAmount : 0.0f);
    record.lodParams = glm::vec4(detailScale, fuzz,
        static_cast<float>(static_cast<uint32_t>(pattern)),
        static_cast<float>(static_cast<uint32_t>(family)));
    record.reserved = glm::vec4(0.0f);
    return record;
}

ProceduralTextureSettings
GarmentFabricMaterial::toProceduralTextureSettings() const {
    // Maps fabric parameters onto the existing engine procedural material
    // record so Dynamic Materials and garment shading share parameter
    // semantics instead of maintaining a second material graph.
    ProceduralTextureSettings settings;
    settings.primaryColor = baseColor;
    settings.secondaryColor = glm::clamp(baseColor * 0.82f, glm::vec3(0.0f),
                                         glm::vec3(1.0f));
    settings.jointColor = glm::clamp(baseColor * 0.55f, glm::vec3(0.0f),
                                     glm::vec3(1.0f));
    settings.accentColor = glm::clamp(baseColor * 1.12f, glm::vec3(0.0f),
                                      glm::vec3(1.0f));
    settings.colorVariation = surfaceVariation * colorVariationScale;
    settings.secondaryMix = 0.5f;
    settings.patternScale = weaveScale;
    settings.detailScale = detailScale * 4.0f;
    settings.bumpAmplitude = bumpStrength * surfaceDetailIntensity;
    settings.grainScale = weaveScale * 0.5f;
    settings.fiberScale = weaveScale * 0.35f;
    settings.roughness = roughness;
    settings.metallic = metallic;
    settings.roughnessVariation = roughnessVariation;
    settings.microDetail = normalStrength * surfaceDetailIntensity;
    settings.sdfRelief = bumpStrength * surfaceDetailIntensity * 0.002f;
    return settings;
}

void GarmentFabricMaterial::evaluateSurface(
    float u, float v, float distanceMeters, float& outHeight,
    float& outNormalX, float& outNormalY, float& outRoughnessVariation,
    float& outColorVariation, float& outAo, float& outWear,
    float& outFade) const {
    GarmentTextilePatternEvaluator::evaluate(
        pattern, u, v, weaveScale, orientationDeg,
        patternContrast * surfaceDetailIntensity, outHeight, outNormalX,
        outNormalY, outRoughnessVariation, outColorVariation, outAo);
    const float lod = distanceMeters >= 0.0f
        ? GarmentTextilePatternEvaluator::detailLodWeight(distanceMeters,
                                                          detailScale)
        : 1.0f;
    // Blending toward a smooth mid height rather than disabling detail keeps
    // base colour/roughness identity stable at long distance.
    const float smoothHeight = 0.5f;
    outHeight = smoothHeight + (outHeight - smoothHeight) * lod;
    outNormalX *= lod;
    outNormalY *= lod;
    outRoughnessVariation *= roughnessVariation * lod;
    outColorVariation *= surfaceVariation * colorVariationScale * lod;
    outAo = 1.0f - (1.0f - outAo) * aoStrength * lod;
    float wear = 0.0f, fade = 0.0f, stitch = 0.0f;
    GarmentTextilePatternEvaluator::evaluateWear(
        u, v, weaveScale, wearEnabled ? wearAmount : 0.0f,
        wearEnabled ? fadeAmount : 0.0f, wear, fade, stitch);
    outWear = wear * lod;
    outFade = fade * lod;
    outHeight = std::clamp(outHeight + outWear * 0.08f - outFade * 0.03f,
                           0.0f, 1.0f);
}

uint64_t GarmentFabricMaterial::contentHash() const {
    uint64_t hash = 1469598103934665603ull;
    hash = fnvString(hash, profileId);
    hash = fnvString(hash, name);
    hash = fnvMix(hash, &family, sizeof(family));
    hash = fnvMix(hash, &pattern, sizeof(pattern));
    hash = fnvMix(hash, &baseColor, sizeof(baseColor));
    hash = fnvMix(hash, &roughness, sizeof(roughness));
    hash = fnvMix(hash, &metallic, sizeof(metallic));
    hash = fnvMix(hash, &specular, sizeof(specular));
    hash = fnvMix(hash, &normalStrength, sizeof(normalStrength));
    hash = fnvMix(hash, &bumpStrength, sizeof(bumpStrength));
    hash = fnvMix(hash, &aoStrength, sizeof(aoStrength));
    hash = fnvMix(hash, &surfaceVariation, sizeof(surfaceVariation));
    hash = fnvMix(hash, &weaveScale, sizeof(weaveScale));
    hash = fnvMix(hash, &orientationDeg, sizeof(orientationDeg));
    hash = fnvMix(hash, &patternContrast, sizeof(patternContrast));
    hash = fnvMix(hash, &roughnessVariation, sizeof(roughnessVariation));
    hash = fnvMix(hash, &detailScale, sizeof(detailScale));
    hash = fnvMix(hash, &wearAmount, sizeof(wearAmount));
    hash = fnvMix(hash, &fadeAmount, sizeof(fadeAmount));
    hash = fnvMix(hash, &fuzz, sizeof(fuzz));
    hash = fnvMix(hash, &wearEnabled, sizeof(wearEnabled));
    hash = fnvMix(hash, &surfaceDetailIntensity, sizeof(surfaceDetailIntensity));
    hash = fnvMix(hash, &colorVariationScale, sizeof(colorVariationScale));
    return hash;
}
