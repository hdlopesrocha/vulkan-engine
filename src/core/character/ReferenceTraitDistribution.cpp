#include "src/core/character/ReferenceTraitDistribution.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <sstream>

namespace {

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

// Peter Acklam's rational approximation for the inverse standard-normal CDF.
// Deterministic arithmetic only; no platform-specific RNG or state.
double acklamNormalQuantile(double p) {
    static constexpr double a[] = {
        -3.969683028665376e+01, 2.209460984245205e+02,
        -2.759285104469687e+02, 1.383577518672690e+02,
        -3.066479806614716e+01, 2.506628277459239e+00};
    static constexpr double b[] = {
        -5.447609879822406e+01, 1.615858368580409e+02,
        -1.556989798598866e+02, 6.680131188771972e+01,
        -1.328068155288572e+01};
    static constexpr double c[] = {
        -7.784894002430293e-03, -3.223964580411365e-01,
        -2.400758277161838e+00, -2.549732539343734e+00,
         4.374664141464968e+00, 2.938163982698783e+00};
    static constexpr double d[] = {
        7.784695709041462e-03, 3.224671290700398e-01,
        2.445134137142996e+00, 3.754408661907416e+00};
    constexpr double pLow = 0.02425;
    constexpr double pHigh = 1.0 - pLow;
    const double u = std::clamp(p, 0.0, 1.0);
    if (u <= 0.0) return -38.0;
    if (u >= 1.0) return 38.0;
    if (u < pLow) {
        const double q = std::sqrt(-2.0 * std::log(u));
        return (((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) *
                    q +
                c[5]) /
               ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
    }
    if (u > pHigh) {
        const double q = std::sqrt(-2.0 * std::log(1.0 - u));
        return -(((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) *
                     q +
                 c[5]) /
               ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
    }
    const double q = u - 0.5;
    const double r = q * q;
    return (((((a[0] * r + a[1]) * r + a[2]) * r + a[3]) * r + a[4]) * r +
            a[5]) *
           q /
           (((((b[0] * r + b[1]) * r + b[2]) * r + b[3]) * r + b[4]) * r +
            1.0);
}

double truncatedNormalQuantile(double u, double mean, double sd, double lo,
                               double hi) {
    const double cdfLo = 0.5 * std::erfc(-((lo - mean) / sd) * 0.7071067811865476);
    const double cdfHi = 0.5 * std::erfc(-((hi - mean) / sd) * 0.7071067811865476);
    const double span = std::max(cdfHi - cdfLo, 1.0e-15);
    const double uu = std::clamp(u, 0.0, 1.0);
    const double p = std::clamp(cdfLo + uu * span, 1.0e-12, 1.0 - 1.0e-12);
    return std::clamp(mean + sd * acklamNormalQuantile(p), lo, hi);
}

double truncatedNormalCdf(double value, double mean, double sd, double lo,
                          double hi) {
    if (value <= lo) return 0.0;
    if (value >= hi) return 1.0;
    const double cdfLo =
        0.5 * std::erfc(-((lo - mean) / sd) * 0.7071067811865476);
    const double cdfHi =
        0.5 * std::erfc(-((hi - mean) / sd) * 0.7071067811865476);
    const double span = std::max(cdfHi - cdfLo, 1.0e-15);
    const double cdf =
        0.5 * std::erfc(-((value - mean) / sd) * 0.7071067811865476);
    return std::clamp((cdf - cdfLo) / span, 0.0, 1.0);
}

}  // namespace

double ReferenceTraitDistribution::normalQuantile(double p) {
    return acklamNormalQuantile(p);
}

double ReferenceTraitDistribution::normalCdf(double x) {
    return 0.5 * std::erfc(-x * 0.7071067811865476);
}

bool ReferenceTraitDistribution::validate(std::string* error) const {
    if (id.empty()) return fail(error, "reference trait id is empty");
    if (unit.empty())
        return fail(error, "reference trait '" + id + "' has no unit");
    if (definition.empty())
        return fail(error, "reference trait '" + id + "' has no definition");
    if (!std::isfinite(mean) || !std::isfinite(standardDeviation) ||
        !std::isfinite(minObserved) || !std::isfinite(maxObserved))
        return fail(error, "reference trait '" + id +
                               "' has non-finite summary statistics");
    if (!(standardDeviation > 0.0) || sampleSize == 0u)
        return fail(error, "reference trait '" + id +
                               "' requires positive SD and sampleSize");
    if (!(minObserved < maxObserved) || minObserved > mean ||
        mean > maxObserved) {
        return fail(error, "reference trait '" + id +
                               "' observed range/mean is invalid");
    }
    switch (type) {
        case ReferenceDistributionType::Normal:
            if (!quantiles.empty())
                return fail(error, "normal reference trait '" + id +
                                       "' must not carry quantile table");
            return true;
        case ReferenceDistributionType::Bounded:
            if (!quantiles.empty())
                return fail(error, "bounded reference trait '" + id +
                                       "' must not carry quantile table");
            return true;
        case ReferenceDistributionType::EmpiricalQuantile: {
            if (quantiles.size() < 2u)
                return fail(error, "empiricalQuantile trait '" + id +
                                       "' requires at least two quantiles");
            if (quantiles.front().first != 0.0 ||
                quantiles.back().first != 1.0)
                return fail(error, "empiricalQuantile trait '" + id +
                                       "' must span probabilities 0..1");
            double lastP = -1.0;
            double lastV = -std::numeric_limits<double>::infinity();
            for (const auto& [p, value] : quantiles) {
                if (!std::isfinite(p) || !std::isfinite(value) ||
                    p < 0.0 || p > 1.0 || !(p > lastP) || value < lastV)
                    return fail(error, "empiricalQuantile trait '" + id +
                                           "' has invalid quantile table");
                lastP = p;
                lastV = value;
            }
            if (quantiles.front().second < minObserved - 1.0e-9 ||
                quantiles.back().second > maxObserved + 1.0e-9)
                return fail(error, "empiricalQuantile trait '" + id +
                                       "' quantiles exceed observed bounds");
            return true;
        }
    }
    return fail(error, "reference trait '" + id + "' has unknown type");
}

double ReferenceTraitDistribution::standardErrorOfMean() const {
    if (sampleSize == 0u || !std::isfinite(standardDeviation)) return 0.0;
    return standardDeviation / std::sqrt(static_cast<double>(sampleSize));
}

double ReferenceTraitDistribution::quantile(double u) const {
    const double uu = std::clamp(std::isfinite(u) ? u : 0.5, 0.0, 1.0);
    switch (type) {
        case ReferenceDistributionType::Normal:
            return mean + standardDeviation * normalQuantile(uu);
        case ReferenceDistributionType::Bounded:
            return truncatedNormalQuantile(uu, mean, standardDeviation,
                                           minObserved, maxObserved);
        case ReferenceDistributionType::EmpiricalQuantile: {
            if (quantiles.size() < 2u) return mean;
            if (uu <= quantiles.front().first) return quantiles.front().second;
            if (uu >= quantiles.back().first) return quantiles.back().second;
            auto it = std::lower_bound(
                quantiles.begin(), quantiles.end(), uu,
                [](const std::pair<double, double>& point, double p) {
                    return point.first < p;
                });
            if (it == quantiles.begin()) return it->second;
            if (it == quantiles.end()) return quantiles.back().second;
            const auto& hi = *it;
            const auto& lo = *(it - 1);
            const double dp = hi.first - lo.first;
            if (dp <= 0.0) return hi.second;
            const double t = (uu - lo.first) / dp;
            return lo.second + t * (hi.second - lo.second);
        }
    }
    return mean;
}

double ReferenceTraitDistribution::cdf(double value) const {
    if (!std::isfinite(value)) return value < 0.0 ? 0.0 : 1.0;
    switch (type) {
        case ReferenceDistributionType::Normal:
            return normalCdf((value - mean) / standardDeviation);
        case ReferenceDistributionType::Bounded:
            return truncatedNormalCdf(value, mean, standardDeviation,
                                      minObserved, maxObserved);
        case ReferenceDistributionType::EmpiricalQuantile: {
            if (quantiles.size() < 2u) return value < mean ? 0.0 : 1.0;
            if (value <= quantiles.front().second)
                return quantiles.front().first;
            if (value >= quantiles.back().second)
                return quantiles.back().first;
            for (size_t i = 1; i < quantiles.size(); ++i) {
                const auto& lo = quantiles[i - 1];
                const auto& hi = quantiles[i];
                if (value <= hi.second) {
                    const double dv = hi.second - lo.second;
                    if (dv <= 0.0) return hi.first;
                    const double t = (value - lo.second) / dv;
                    return lo.first + t * (hi.first - lo.first);
                }
            }
            return 1.0;
        }
    }
    return 0.5;
}

double ReferenceTraitDistribution::valueFromLatent(double z) const {
    if (type == ReferenceDistributionType::Normal)
        return mean + standardDeviation * z;
    return quantile(normalCdf(z));
}

bool ReferenceTraitDistribution::latentFromValue(double value,
                                                 double& outLatent) const {
    if (!std::isfinite(value)) return false;
    if (type == ReferenceDistributionType::Normal) {
        outLatent = (value - mean) / standardDeviation;
        return std::isfinite(outLatent);
    }
    if (type == ReferenceDistributionType::Bounded) {
        if (value < minObserved - 1.0e-9 || value > maxObserved + 1.0e-9)
            return false;
        const double u = std::clamp(
            cdf(std::clamp(value, minObserved, maxObserved)), 1.0e-9,
            1.0 - 1.0e-9);
        outLatent = normalQuantile(u);
        return std::isfinite(outLatent);
    }
    if (value < minObserved - 1.0e-9 || value > maxObserved + 1.0e-9)
        return false;
    const double u = std::clamp(cdf(std::clamp(value, minObserved, maxObserved)),
                                1.0e-9, 1.0 - 1.0e-9);
    outLatent = normalQuantile(u);
    return std::isfinite(outLatent);
}
