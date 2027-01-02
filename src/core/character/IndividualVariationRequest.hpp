#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>

// Request parameters for IndividualVariationGenerator. The request is pure
// input and owns no random state; every deterministic sample is derived from
// the explicit seed and dataset id/version, independent of process/frame/thread
// state.
struct IndividualVariationRequest {
    // Dataset id: empty uses the generator's bound dataset when one was
    // supplied, or the neutral/custom path (engine defaults plus explicit
    // constraints/overrides, no statistical population variation) when the
    // generator was constructed with a null dataset.
    std::string referenceDatasetId;
    uint64_t seed = 0u;
    float variationIntensity = 1.0f;  // [0,2], 0 collapses statistical variation
    std::optional<float> ageYears;    // [18,85] explicit age constraint
    std::optional<float> statureMeters;  // [1.35,2.15] explicit stature constraint
    std::optional<float> bodyMassIndex;  // [10,70] explicit BMI constraint
    // Explicit per-field overrides after statistical mapping. Keys use stable
    // "<block>.<field>" ids documented by parameterCoverage()/API (for example
    // "skeletal.cranialWidthScale", "fat.overallBodyFat", "skin.melanin").
    std::map<std::string, float> overrides;
};
