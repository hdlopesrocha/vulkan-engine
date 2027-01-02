#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "src/core/character/ReferenceDistributionType.hpp"

// Marginal distribution description for one measured/derived reference trait.
// Values are stored in the dataset's documented SI units; no distribution is
// silently converted to Gaussian. Quantiles are (probability, value) pairs in
// strictly increasing probability order with first probability 0 and last 1.
struct ReferenceTraitDistribution {
    std::string id;
    std::string unit;
    std::string definition;
    ReferenceDistributionType type = ReferenceDistributionType::Normal;
    double mean = 0.0;
    double standardDeviation = 0.0;
    double minObserved = 0.0;
    double maxObserved = 0.0;
    uint32_t sampleSize = 0u;
    std::vector<std::pair<double, double>> quantiles;

    bool validate(std::string* error = nullptr) const;

    // Inverse CDF at u in [0,1]. Normal uses an analytic inverse normal CDF;
    // Bounded uses a truncated Gaussian; EmpiricalQuantile uses piecewise-linear
    // interpolation inside [0,1].
    double quantile(double u) const;

    // Forward CDF at a finite value (0..1), used for latent conditioning.
    double cdf(double value) const;

    // Optional uncertainty helper: standard error of the mean summary.
    double standardErrorOfMean() const;

    // Maps a standard-normal latent z to the trait marginal.
    double valueFromLatent(double z) const;

    // Maps a physical trait value to a latent standard-normal coordinate.
    // Returns false when the value is outside bounded/empirical support.
    bool latentFromValue(double value, double& outLatent) const;

    // Deterministic standard-normal quantile/CDF helpers (Acklam rational
    // approximation for the inverse; erfc for the CDF).
    static double normalQuantile(double p);
    static double normalCdf(double x);
};
