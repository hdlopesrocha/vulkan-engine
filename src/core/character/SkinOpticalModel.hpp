#pragma once

#include <array>
#include <cstddef>

#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/SkinDerivedAppearance.hpp"
#include "src/core/character/SkinPigmentation.hpp"

class SkinParameters;

// Reduced-basis dermatological optical response shared by the CPU derived
// appearance/inspection readouts and the GLSL skin shader. The five sampled
// wavelength bands (450, 500, 550, 600, 650 nm) use published chromophore
// extinction shapes (Jacques 2013; Prahl/OMLC haemoglobin table; PhotochemCAD
// beta-carotene) integrated against CIE 1931 2-degree colour matching
// functions and D65. Coefficients are relative optical gains calibrated for
// normalised authoring controls, not molar concentrations.
class SkinOpticalModel {
public:
    static constexpr size_t kBandCount = 5;
    static constexpr std::array<float, kBandCount> kWavelengthNm{
        450.0f, 500.0f, 550.0f, 600.0f, 650.0f};

    // Normalised spectral shapes (eumelanin/pheomelanin at 500 nm,
    // oxy/deoxyhaemoglobin at 550 nm, carotenoid at 450 nm).
    static const std::array<float, kBandCount>& eumelaninShape();
    static const std::array<float, kBandCount>& pheomelaninShape();
    static const std::array<float, kBandCount>& oxyHaemoglobinShape();
    static const std::array<float, kBandCount>& deoxyHaemoglobinShape();
    static const std::array<float, kBandCount>& carotenoidShape();

    // Reduced model constants (dimensionless relative optical loads).
    static constexpr float kPheomelaninRelative = 0.9045167f;
    static constexpr float kOxyHaemoglobinRelative = 0.8053621f;
    static constexpr float kBaseAbsorption = 0.12f;
    static constexpr float kScatteringReference = 1.40f;
    static constexpr float kScatteringExponent = 1.0f;
    static constexpr float kEumelaninGain = 4.80f;
    static constexpr float kPheomelaninGain = 4.80f;
    static constexpr float kHaemoglobinGain = 1.50f;
    static constexpr float kCarotenoidGain = 0.70f;
    static constexpr float kReferenceEpidermisMm = 0.08f;
    static constexpr float kReferenceDermisMm = 1.40f;
    static constexpr float kTotalThicknessScaleReference = 0.925f;

    // Spectral reflectance -> linear sRGB matrix (rows RGB, columns bands).
    static const std::array<std::array<float, kBandCount>, 3>&
    spectralToLinearSrgb();

    // Evaluate linear-light diffuse reflectance for explicit effective
    // chromophore controls and thickness paths. freckleLoad adds local
    // eumelanin; palmSoleMask/vascularMask are smooth physical site masks.
    static SkinDerivedAppearance evaluate(float eumelanin, float pheomelanin,
                                          float oxyHaemoglobin,
                                          float deoxyHaemoglobin,
                                          float carotenoid,
                                          float epidermisMm, float dermisMm,
                                          float totalThicknessMm,
                                          float freckleLoad = 0.0f,
                                          float palmSoleMask = 0.0f,
                                          float vascularMask = 0.0f,
                                          float macroWave = 0.0f,
                                          float microWave = 0.0f);

    // Evaluate using all 36-region effective chromophore multipliers,
    // thickness and skin parameters of the supplied profile.
    static SkinDerivedAppearance evaluate(const SkinParameters& skin,
                                          CharacterRegion region,
                                          float freckleLoad = 0.0f);

    // Legacy scalar melanin palette (three-stop facade) in linear values, used
    // only for legacy-mode derived readouts and regression comparisons.
    static SkinDerivedAppearance evaluateLegacyScalar(float melanin);

    // Classify a linear RGB surface for the derived readout. Pure colour math;
    // not an identity classifier.
    static SkinUndertoneClass classifyUndertone(const glm::vec3& linearRgb,
                                                float* outWarmth = nullptr,
                                                float* outSaturation = nullptr);
};
