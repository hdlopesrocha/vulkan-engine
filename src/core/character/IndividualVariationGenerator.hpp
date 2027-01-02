#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CorrelatedReferenceSampler.hpp"
#include "src/core/character/IndividualVariationRequest.hpp"
#include "src/core/character/ReferenceDataset.hpp"
#include "src/core/character/ReferenceDatasetLibrary.hpp"
#include "src/core/character/ReferenceParameterCoverage.hpp"

// Deterministic individual variation generator: maps sampled reference traits
// to the existing CharacterAnatomyProfile systems without creating a second
// anatomy system. The generator owns an immutable preprocessed sampler for its
// optional dataset; generate() is const/thread-safe when each caller owns its
// request/profile. Mappings use one source of truth for limb lengths
// (SkeletalMorphology scales; BodyProportions limb scales stay neutral) and
// validate anatomical hard constraints by deterministic rejection resampling.
class IndividualVariationGenerator {
public:
    static constexpr const char* kAlgorithmId =
        "gaussian-copula-bounded-profile-mapping";
    static constexpr uint32_t kAlgorithmVersion = 1u;
    static constexpr uint32_t kMaxAttempts = 32u;

    explicit IndividualVariationGenerator(
        const ReferenceDataset* dataset = nullptr);
    ~IndividualVariationGenerator();
    IndividualVariationGenerator(const IndividualVariationGenerator&) = delete;
    IndividualVariationGenerator& operator=(const IndividualVariationGenerator&) =
        delete;
    IndividualVariationGenerator(IndividualVariationGenerator&&) noexcept;
    IndividualVariationGenerator& operator=(IndividualVariationGenerator&&) noexcept;

    // Null dataset selects the neutral/custom path. If non-null, the dataset
    // must outlive the generator; dataset validation/decomposition happens once
    // in the constructor and is reused for every generate() call.
    bool valid() const { return valid_; }
    const std::string& error() const { return error_; }
    const ReferenceDataset* dataset() const { return dataset_; }

    bool generate(const IndividualVariationRequest& request,
                  CharacterAnatomyProfile& outProfile,
                  std::string* error = nullptr) const;

    // Reproduces a generated profile from its persisted schema-3 metadata.
    // Does not incorporate later manual profile edits.
    static bool regenerate(const CharacterAnatomyProfile& generatedProfile,
                           const ReferenceDatasetLibrary& library,
                           CharacterAnatomyProfile& outProfile,
                           std::string* error = nullptr);

    // Coverage of existing profile parameters for the supported public
    // datasets/mapping (Measured/Derived/Fallback/Unsupported).
    static std::vector<ReferenceParameterCoverage> parameterCoverage();

private:
    bool generateNeutral(const IndividualVariationRequest& request,
                         const CharacterVariationMetadata& metadata,
                         CharacterAnatomyProfile& outProfile,
                         std::string* error) const;
    bool generateStatistical(const IndividualVariationRequest& request,
                             const CharacterVariationMetadata& metadata,
                             CharacterAnatomyProfile& outProfile,
                             std::string* error) const;

    const ReferenceDataset* dataset_ = nullptr;
    std::unique_ptr<CorrelatedReferenceSampler> sampler_;
    bool valid_ = true;
    std::string error_;
};
