#pragma once

#include <array>
#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/character/HairDomain.hpp"
#include "src/core/character/HairPigmentation.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Dedicated hair biology/authoring profile (anatomy schema 5) owned by
// CharacterAnatomyProfile as `hair`, deliberately separate from
// SkinParameters (Task 04 skin chromophores) and FacialParameters (existing
// eyelash/brow geometry controls). Biological distinction:
//   approach (vellus <-> terminal)   continuous terminalisation / vellus
//                                    fraction, never a binary visual switch
//   fibre (shaft)                    diameter um, length mm, explicit curl
//                                    radius + curl amount, independent
//                                    waviness, root-to-tip taper, inclination
//                                    to surface normal, local growth bias,
//                                    roughness, directional specular, clumping,
//                                    asymmetry, per-strand variation
//   pigmentation                     HairPigmentation (eumelanin, pheomelanin,
//                                    grey/white fraction, fibre variation,
//                                    regional variation; never skin data)
//   follicle/region                  per-HairDomain regional density, length,
//                                    diameter, curl and pigmentation scales
//   scalp grooming                   density, length, hairline height/shape,
//                                    temporal recession, crown coverage,
//                                    sideburn length, per-strand seed
//   facial grooming                  beard/moustache lengths, trim neatness,
//                                    regional coverage
//   individual variation             stable per-character seed + bounded
//                                    variation intensity; no global state,
//                                    time, camera or population statistics
// All linear-light hair colour calculations live in HairPigmentation and are
// mirrored exactly in the shader.
class HairBiologyProfile {
public:
    static constexpr uint32_t kAlgorithmVersion = 1u;
    static constexpr uint64_t kDefaultSeed = 0x4841495230353035ull;  // HAIR0505

    // Stable per-character hair generation seed (independent of skeletal,
    // skin, facial and population variation seeds).
    uint64_t seed = kDefaultSeed;
    float variationIntensity = 0.35f;

    HairPigmentation pigmentation;

    // Scalp grooming and anatomical hairline controls.
    float scalpDensity = 1.0f;          // global scalp density multiplier
    float scalpLengthMm = 22.0f;        // scalp terminal fibre length
    float hairlineHeight = 0.50f;       // 0 low/broad .. 1 high/receded
    float temporalRecession = 0.25f;    // temporal corner recession
    float crownCoverage = 0.85f;        // vertex/crown/occipital coverage
    float sideburnLength = 0.50f;       // sideburn density/extent
    float hairlineShape = 0.50f;        // 0 rounded .. 1 angular/M-shaped

    // Fibre shaft and growth controls (physical units explicit).
    float fibreDiameterMicrometres = 70.0f;  // terminal scalp shaft diameter
    float curlRadiusMm = 45.0f;              // explicit curl radius (mm)
    float curlAmount = 0.25f;                // 0 straight .. 1 full 1/R curl
    float waviness = 0.15f;                  // independent wave amplitude
    float taper = 0.35f;                     // tip/root radius ratio
    float inclinationDegrees = 58.0f;        // growth inclination from normal
    float growthDirectionBias = 0.15f;       // local lateral growth bias -1..1
    float roughness = 0.34f;                 // fibre micro-roughness
    float specularStrength = 0.20f;          // directional fibre highlight
    float clumping = 0.28f;                  // root/strand clumping 0..1
    float asymmetry = 0.22f;                 // individual L/R density/curl bias
    float perStrandVariation = 0.30f;        // diameter/length/curl/colour
    float vellusFraction = 0.14f;            // continuous vellus-like blend

    // Facial/body lengths and grooming (mm).
    float beardLengthMm = 8.0f;
    float moustacheLengthMm = 6.0f;
    float bodyHairLengthMm = 11.0f;
    float beardGrooming = 0.35f;  // 0 untrimmed/free .. 1 neat trim/alignment

    // Regional authoring arrays indexed by stable HairDomain ordinal.
    std::array<float, kHairDomainCount> regionalDensity{};
    std::array<float, kHairDomainCount> regionalLengthScale{};
    std::array<float, kHairDomainCount> regionalDiameterScale{};
    std::array<float, kHairDomainCount> regionalCurlScale{};
    std::array<float, kHairDomainCount> regionalEumelaninScale{};
    std::array<float, kHairDomainCount> regionalPheomelaninScale{};
    std::array<float, kHairDomainCount> regionalGreyScale{};

    HairBiologyProfile();

    void sanitize();
    bool valid(std::string* error = nullptr) const;
    bool operator==(const HairBiologyProfile& other) const;
    bool operator!=(const HairBiologyProfile& other) const {
        return !(*this == other);
    }

    // Convenience effective getters with clamping; safe for missing domains.
    float domainDensity(HairDomain domain) const;
    float domainLengthScale(HairDomain domain) const;
    float domainDiameterScale(HairDomain domain) const;
    float domainCurlScale(HairDomain domain) const;
    float domainEumelaninScale(HairDomain domain) const;
    float domainPheomelaninScale(HairDomain domain) const;
    float domainGreyScale(HairDomain domain) const;
    float terminalisationFor(HairDomain domain) const;
    // Representative bounded property estimate for Studio readouts: average
    // diameter um and length mm weighted by regional densities for emitted
    // fibre domains (existing brow/lash SDF geometry excluded).
    void estimateAverageFibre(float& outDiameterUm, float& outLengthMm) const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
