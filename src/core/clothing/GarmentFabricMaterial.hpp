#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/clothing/GarmentFabricGpuRecord.hpp"
#include "src/core/clothing/GarmentFabricLibrary.hpp"
#include "src/core/clothing/GarmentFabricProfile.hpp"
#include "src/core/clothing/GarmentTextilePatternEvaluator.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"

// Per-garment/per-slot fabric material instance resolved from a fabric profile
// with independent user overrides. Switching profiles/colours/patterns or
// editing parameters updates only this material data; garment geometry
// templates remain untouched.
class GarmentFabricMaterial {
public:
    std::string profileId = "cotton";
    std::string name = "Everyday Cotton";
    GarmentFabricFamily family = GarmentFabricFamily::Cotton;
    GarmentFabricPattern pattern = GarmentFabricPattern::PlainWeave;
    glm::vec3 baseColor{0.76f, 0.76f, 0.72f};
    float roughness = 0.84f;
    float metallic = 0.0f;
    float specular = 0.28f;
    float normalStrength = 0.32f;
    float bumpStrength = 0.25f;
    float aoStrength = 0.25f;
    float surfaceVariation = 0.32f;
    float weaveScale = 145.0f;
    float orientationDeg = 0.0f;
    float patternContrast = 0.36f;
    float roughnessVariation = 0.25f;
    float detailScale = 1.0f;
    float wearAmount = 0.08f;
    float fadeAmount = 0.08f;
    float fuzz = 0.20f;
    bool wearEnabled = true;
    // Derived/free additive controls from garment material slot.
    float surfaceDetailIntensity = 1.0f;
    float colorVariationScale = 1.0f;

    bool configureFromProfile(const GarmentFabricLibrary& library,
                              const std::string& profile,
                              std::string* error = nullptr);
    bool validate(std::string* error = nullptr) const;

    void setProfile(const GarmentFabricProfile& source);
    void setBaseColor(const glm::vec3& color);
    void setRoughness(float value);
    void setSurfaceDetailIntensity(float value);
    void setTextileScale(float scale);
    void setBumpStrength(float strength);
    void setNormalStrength(float strength);
    void setPattern(GarmentFabricPattern value);
    void setWearEnabled(bool enabled);

    GarmentFabricGpuRecord packGpuRecord() const;
    ProceduralTextureSettings toProceduralTextureSettings() const;
    // Evaluates pattern and wear at a garment-space coordinate with optional
    // distance-based detail LOD (distance < 0 uses full detail).
    void evaluateSurface(float u, float v, float distanceMeters,
                         float& outHeight, float& outNormalX,
                         float& outNormalY, float& outRoughnessVariation,
                         float& outColorVariation, float& outAo,
                         float& outWear, float& outFade) const;
    uint64_t contentHash() const;
};
