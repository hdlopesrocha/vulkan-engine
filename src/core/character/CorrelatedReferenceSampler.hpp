#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "src/core/character/ReferenceDataset.hpp"

// Deterministic Gaussian-copula correlated sampler for one immutable
// ReferenceDataset. The constructor validates the dataset and caches the
// sorted trait order, correlation matrix and eigendecomposition factor once;
// sample() is const and does not mutate shared state, so separate threads may
// sample the same sampler concurrently with independent request-owned PRNGs.
// The referenced dataset must outlive the sampler.
class CorrelatedReferenceSampler {
public:
    static constexpr uint32_t kAlgorithmVersion = 1u;
    static constexpr const char* kAlgorithmName =
        "gaussian-copula-deterministic-eigen";

    explicit CorrelatedReferenceSampler(const ReferenceDataset& dataset);

    bool valid() const { return ready_; }
    const std::string& error() const { return constructionError_; }
    const std::vector<std::string>& traitIds() const { return traitIds_; }
    size_t traitCount() const { return traitIds_.size(); }

    // Returns trait values in traitIds() order (lexicographic trait id order,
    // independent of JSON/file ordering). variationIntensity in [0,2] scales
    // latent deviations from the mean; fixed physical trait values condition
    // the remaining traits through the Gaussian conditional distribution.
    bool sample(uint64_t seed, double variationIntensity,
                std::vector<double>& outValues,
                std::string* error = nullptr) const;
    bool sampleConditioned(
        uint64_t seed, double variationIntensity,
        const std::vector<std::pair<std::string, double>>& fixedTraitValues,
        std::vector<double>& outValues, std::string* error = nullptr) const;

private:
    struct ConditionalData;

    std::shared_ptr<const ConditionalData> conditionalFor(
        const std::vector<size_t>& freeList,
        const std::vector<size_t>& fixedList, std::string* error) const;

    const ReferenceDataset* dataset_ = nullptr;
    std::vector<std::string> traitIds_;
    std::vector<double> correlation_;  // sorted trait order, row-major
    std::vector<double> factor_;       // rows traits, cols independent factors
    mutable std::mutex conditionalMutex_;
    mutable std::map<std::vector<size_t>,
                     std::shared_ptr<const ConditionalData>>
        conditionalCache_;
    bool ready_ = false;
    std::string constructionError_;
};
