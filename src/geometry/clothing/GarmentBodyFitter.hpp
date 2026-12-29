#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "src/core/clothing/GarmentBodyMeasurements.hpp"
#include "src/core/clothing/GarmentDefinition.hpp"
#include "src/core/clothing/GarmentDetailLod.hpp"
#include "src/core/clothing/GarmentFitParameters.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/clothing/GarmentClearanceReport.hpp"
#include "src/geometry/clothing/GarmentGeometryTemplate.hpp"

// Body-relative garment fitting, clearance analysis and local correction.
// Fitting runs at template compile/update time (never per ray-march sample):
// measurements adapt each component region independently, the fit profile
// supplies regional clearances/thickness/volume, and the optional clearance
// analysis samples the body SDF along anatomical probe rays to detect
// skin-garment penetration and preserve geometric air gaps.
class GarmentBodyFitter {
public:
    static GarmentBodyMeasurements measure(
        const CharacterSkeleton& skeleton, const BodyProportions& proportions,
        const std::array<float, 2>& footLengthScale = {1.0f, 1.0f},
        const std::array<float, 2>& footWidthScale = {1.0f, 1.0f});

    // Profile preset with the garment's material/thickness defaults preserved;
    // optional named overrides use stable GarmentFitParameters keys.
    static GarmentFitParameters resolveFit(
        const GarmentDefinition& definition, GarmentFitProfile profile);
    static bool applyOverrides(GarmentFitParameters& fit,
                               const std::map<std::string, float>& overrides,
                               std::string* error = nullptr);
    static bool resolveFit(
        const GarmentDefinition& definition, GarmentFitProfile profile,
        const std::map<std::string, float>& overrides,
        GarmentFitParameters& outFit, std::string* error = nullptr);

    static GarmentGeometryTemplate fit(
        const GarmentDefinition& definition,
        const GarmentBodyMeasurements& measurements,
        const GarmentFitParameters& fit, std::string* error = nullptr);
    static GarmentGeometryTemplate fitAtDetailLod(
        const GarmentDefinition& definition,
        const GarmentBodyMeasurements& measurements,
        const GarmentFitParameters& fit, GarmentDetailLod lod,
        std::string* error = nullptr);

    // Fitting-time clearance/air-gap analysis against a body SDF model.
    static GarmentClearanceReport analyzeClearance(
        const GarmentGeometryTemplate& garment,
        const CharacterSdfModel& body,
        const GarmentBodyMeasurements& measurements);

    // Locally increases only the clearance parameters of body regions found
    // penetrating the body SDF, iterating recompilation/analysis up to
    // maxIterations. Never globally inflates unrelated regions.
    static bool correctPenetration(
        const GarmentDefinition& definition,
        const GarmentBodyMeasurements& measurements,
        GarmentFitParameters& fit, const CharacterSdfModel& body,
        int maxIterations = 4, GarmentClearanceReport* finalReport = nullptr,
        std::string* error = nullptr);

    // Layer foundations: account for inner garment fabric thickness plus an
    // explicit inter-garment gap in selected body regions (mask bit per
    // GarmentBodyRegion). Keeps outer thickness unchanged.
    static void accountInnerLayer(GarmentFitParameters& outerFit,
                                  const GarmentFitParameters& innerFit,
                                  float interGarmentClearance,
                                  uint32_t regionMask);
    static uint32_t allBodyRegionMask();
    static uint32_t regionBit(GarmentBodyRegion region);
};
