#pragma once

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

// Hair pigmentation is independent from the Task 04 skin five-chromophore
// model: it never reads or writes SkinPigmentation/SkinParameters. Controls
// are normalised artistic authoring values (not molar concentrations or
// population statistics):
//   eumelanin         [0,1.5] brown/black broadband melanin load
//   pheomelanin       [0,1.5] red-yellow melanin load
//   greyWhiteFraction [0,1]   fraction of fibres lacking melanin (grey/white)
//   fibreVariation    [0,1]   per-fibre colour variation amplitude
//   regionalVariation [0,1]   regional colour shift amplitude (written by
//                             HairBiologyProfile regional scale arrays)
// Linear-light reduced optical response: keratin scattering * exp(-optical
// depth); no gamma-space absorption. The published constants are mirrored in
// RaymarchDynamicShade.glsl and pinned by CPU/GPU parity tests.
class HairPigmentation {
public:
    float eumelanin = 0.72f;
    float pheomelanin = 0.12f;
    float greyWhiteFraction = 0.03f;
    float fibreVariation = 0.22f;
    float regionalVariation = 0.10f;

    // Maximum authoring value for eumelanin/pheomelanin.
    static constexpr float kMaxMelanin = 1.5f;

    void sanitize();
    bool valid() const;
    bool operator==(const HairPigmentation& other) const;
    bool operator!=(const HairPigmentation& other) const {
        return !(*this == other);
    }

    // Effective per-fibre linear-light RGB (values > 1 not produced; output
    // clamped to [0,1]). `tone` is a deterministic per-fibre scalar in [0,1]
    // used for bounded luminance variation; `greyWhite` overrides the fibre's
    // grey/white weight (0 coloured .. 1 grey/white) and smoothly blends the
    // melanin-free keratin scatter colour.
    static glm::vec3 linearColor(float eumelanin, float pheomelanin,
                                 float greyWhite, float tone);
    // Profile-level representative colour (no per-fibre seed variation).
    glm::vec3 linearColor() const;
    // sRGB-encoded display swatch for Studio/readouts.
    glm::vec3 srgbColor() const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
