#include "src/core/character/CorrelatedReferenceSampler.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/character/DeterministicPrng.hpp"
#include "src/core/character/ReferenceTraitDistribution.hpp"

namespace {

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

constexpr uint64_t kSamplingDomainSalt = 0x636f70756c6131ull;

double matrixValue(const std::vector<double>& m, size_t n, size_t r, size_t c) {
    return m[r * n + c];
}

void setMatrix(std::vector<double>& m, size_t n, size_t r, size_t c,
               double value) {
    m[r * n + c] = value;
}

// Deterministic lower-triangular Cholesky factor L with L*L^T = matrix.
// Returns false when the matrix is not strictly positive definite; callers
// then fall back to the deterministic eigen-based factor for semidefinite
// matrices.
bool choleskyFactor(const std::vector<double>& matrix, size_t n,
                    std::vector<double>& factor) {
    factor.assign(n * n, 0.0);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j <= i; ++j) {
            double sum = matrix[i * n + j];
            for (size_t k = 0; k < j; ++k)
                sum -= factor[i * n + k] * factor[j * n + k];
            if (i == j) {
                if (!(sum > 1.0e-12)) return false;
                factor[i * n + i] = std::sqrt(sum);
            } else {
                if (!(factor[j * n + j] > 1.0e-12)) return false;
                factor[i * n + j] = sum / factor[j * n + j];
            }
        }
    }
    return true;
}

// Factor B with rows x cols such that B * B^T equals the covariance matrix.
void factorFromSymmetricMatrix(const std::vector<double>& matrix, size_t n,
                               std::vector<double>& factor, std::string* error,
                               bool& ok) {
    std::vector<double> eigenvalues;
    std::vector<double> eigenvectors;
    if (!ReferenceCorrelationMatrix::symmetricEigenDecomposition(
            matrix, n, eigenvalues, eigenvectors, error)) {
        ok = false;
        return;
    }
    factor.assign(n * n, 0.0);
    for (size_t col = 0; col < n; ++col) {
        const double lambda = eigenvalues[col];
        if (lambda < -1.0e-7) {
            ok = false;
            if (error)
                *error = "conditional covariance is not positive semidefinite";
            return;
        }
        const double scale = std::sqrt(std::max(0.0, lambda));
        for (size_t row = 0; row < n; ++row) {
            // eigenvectors are column-major: column col at [col*n + row].
            factor[row * n + col] =
                eigenvectors[col * n + row] * scale;
        }
    }
    ok = true;
}

// Deterministic Moore-Penrose pseudo-inverse for a small symmetric PSD matrix.
bool pseudoInverseSymmetric(const std::vector<double>& matrix, size_t n,
                            std::vector<double>& inverse,
                            std::string* error) {
    std::vector<double> eigenvalues;
    std::vector<double> eigenvectors;
    if (!ReferenceCorrelationMatrix::symmetricEigenDecomposition(
            matrix, n, eigenvalues, eigenvectors, error))
        return false;
    inverse.assign(n * n, 0.0);
    // Accumulate V diag(1/lambda) V^T directly; null-space modes are skipped.
    for (size_t k = 0; k < n; ++k) {
        const double lambda = eigenvalues[k];
        if (lambda < -1.0e-7)
            return fail(error, "fixed-trait correlation submatrix is not "
                               "positive semidefinite");
        if (lambda <= 1.0e-10) continue;
        const double reciprocal = 1.0 / lambda;
        for (size_t r = 0; r < n; ++r) {
            const double vr = eigenvectors[k * n + r];
            for (size_t c = 0; c < n; ++c) {
                const double vc = eigenvectors[k * n + c];
                inverse[r * n + c] += reciprocal * vr * vc;
            }
        }
    }
    return true;
}

}  // namespace

struct CorrelatedReferenceSampler::ConditionalData {
    std::vector<double> meanMatrix;  // free x fixed coefficients
    std::vector<double> factor;      // free x free conditional factor
};

CorrelatedReferenceSampler::CorrelatedReferenceSampler(
    const ReferenceDataset& dataset)
    : dataset_(&dataset) {
    if (!dataset.validate(&constructionError_)) {
        ready_ = false;
        return;
    }
    traitIds_.reserve(dataset.traits.size());
    for (const ReferenceTraitDistribution& trait : dataset.traits)
        traitIds_.push_back(trait.id);
    std::sort(traitIds_.begin(), traitIds_.end());
    const size_t n = traitIds_.size();
    correlation_.assign(n * n, 0.0);
    for (size_t r = 0; r < n; ++r) {
        const auto datasetR = std::find(dataset.correlations.parameterIds.begin(),
                                        dataset.correlations.parameterIds.end(),
                                        traitIds_[r]);
        if (datasetR == dataset.correlations.parameterIds.end()) {
            constructionError_ = "correlation parameter missing: " + traitIds_[r];
            return;
        }
        const size_t ri = static_cast<size_t>(
            datasetR - dataset.correlations.parameterIds.begin());
        for (size_t c = 0; c < n; ++c) {
            const auto datasetC = std::find(
                dataset.correlations.parameterIds.begin(),
                dataset.correlations.parameterIds.end(), traitIds_[c]);
            if (datasetC == dataset.correlations.parameterIds.end()) {
                constructionError_ =
                    "correlation parameter missing: " + traitIds_[c];
                return;
            }
            const size_t ci = static_cast<size_t>(
                datasetC - dataset.correlations.parameterIds.begin());
            setMatrix(correlation_, n, r, c,
                      dataset.correlations.at(ri, ci));
        }
    }
    std::vector<double> eigenvalues;
    std::vector<double> eigenvectors;
    if (!ReferenceCorrelationMatrix::symmetricEigenDecomposition(
            correlation_, n, eigenvalues, eigenvectors, &constructionError_))
        return;
    for (double value : eigenvalues) {
        if (value < -1.0e-8) {
            constructionError_ = "correlation matrix is not positive semidefinite";
            return;
        }
    }
    if (!choleskyFactor(correlation_, n, factor_)) {
        factor_.assign(n * n, 0.0);
        for (size_t col = 0; col < n; ++col) {
            const double scale = std::sqrt(std::max(0.0, eigenvalues[col]));
            for (size_t row = 0; row < n; ++row)
                factor_[row * n + col] = eigenvectors[col * n + row] * scale;
        }
    }
    ready_ = true;
}

bool CorrelatedReferenceSampler::sample(uint64_t seed,
                                        double variationIntensity,
                                        std::vector<double>& outValues,
                                        std::string* error) const {
    return sampleConditioned(seed, variationIntensity, {}, outValues, error);
}

std::shared_ptr<const CorrelatedReferenceSampler::ConditionalData>
CorrelatedReferenceSampler::conditionalFor(
    const std::vector<size_t>& freeList, const std::vector<size_t>& fixedList,
    std::string* error) const {
    const std::vector<size_t> key = fixedList;
    {
        std::lock_guard<std::mutex> lock(conditionalMutex_);
        const auto it = conditionalCache_.find(key);
        if (it != conditionalCache_.end()) return it->second;
    }
    const size_t n = traitIds_.size();
    const size_t m = fixedList.size();
    const size_t f = freeList.size();
    auto data = std::make_shared<ConditionalData>();
    data->meanMatrix.assign(f * m, 0.0);
    if (m == 0u) {
        data->factor = factor_;
    } else {
        std::vector<double> rff(m * m, 0.0);
        for (size_t a = 0; a < m; ++a)
            for (size_t b = 0; b < m; ++b)
                setMatrix(rff, m, a, b,
                          matrixValue(correlation_, n, fixedList[a],
                                      fixedList[b]));
        std::vector<double> invRff;
        if (!pseudoInverseSymmetric(rff, m, invRff, error)) return nullptr;
        for (size_t i = 0; i < f; ++i) {
            for (size_t a = 0; a < m; ++a) {
                double coefficient = 0.0;
                for (size_t b = 0; b < m; ++b)
                    coefficient +=
                        matrixValue(correlation_, n, freeList[i],
                                    fixedList[b]) *
                        matrixValue(invRff, m, b, a);
                data->meanMatrix[i * m + a] = coefficient;
            }
        }
        std::vector<double> cond(f * f, 0.0);
        for (size_t i = 0; i < f; ++i) {
            for (size_t j = 0; j < f; ++j) {
                double value =
                    matrixValue(correlation_, n, freeList[i], freeList[j]);
                for (size_t a = 0; a < m; ++a) {
                    const double rIa =
                        matrixValue(correlation_, n, freeList[i], fixedList[a]);
                    if (rIa == 0.0) continue;
                    for (size_t b = 0; b < m; ++b) {
                        const double rBj = matrixValue(
                            correlation_, n, fixedList[b], freeList[j]);
                        if (rBj == 0.0) continue;
                        value -= rIa * matrixValue(invRff, m, a, b) * rBj;
                    }
                }
                setMatrix(cond, f, i, j, value);
            }
        }
        for (size_t i = 0; i < f; ++i)
            for (size_t j = i + 1; j < f; ++j) {
                const double average =
                    0.5 * (matrixValue(cond, f, i, j) +
                           matrixValue(cond, f, j, i));
                setMatrix(cond, f, i, j, average);
                setMatrix(cond, f, j, i, average);
            }
        if (!choleskyFactor(cond, f, data->factor)) {
            bool ok = false;
            factorFromSymmetricMatrix(cond, f, data->factor, error, ok);
            if (!ok) return nullptr;
        }
    }
    std::lock_guard<std::mutex> lock(conditionalMutex_);
    const auto [it, inserted] = conditionalCache_.emplace(key, data);
    (void)inserted;
    return it->second;
}

bool CorrelatedReferenceSampler::sampleConditioned(
    uint64_t seed, double variationIntensity,
    const std::vector<std::pair<std::string, double>>& fixedTraitValues,
    std::vector<double>& outValues, std::string* error) const {
    if (!ready_)
        return fail(error, "correlated sampler is invalid: " +
                               constructionError_);
    if (!std::isfinite(variationIntensity) || variationIntensity < 0.0 ||
        variationIntensity > 2.0)
        return fail(error, "variation intensity outside [0,2]");
    const size_t n = traitIds_.size();
    if (fixedTraitValues.empty()) {
        // Unconditional fast path: reuse the cached full factor and the
        // caller's output vector as the latent buffer (no per-call fixed-trait
        // bookkeeping allocations; the factor is never recomputed per sample).
        outValues.assign(n, 0.0);
        DeterministicPrng prng(
            DeterministicPrng::mixSeed(seed, kSamplingDomainSalt));
        for (size_t j = 0; j < n; ++j) {
            const double independent = ReferenceTraitDistribution::normalQuantile(
                prng.nextUniform());
            for (size_t i = 0; i < n; ++i)
                outValues[i] += factor_[i * n + j] * independent;
        }
        for (size_t i = 0; i < n; ++i) {
            const double latent = variationIntensity * outValues[i];
            const ReferenceTraitDistribution* trait =
                dataset_->trait(traitIds_[i]);
            if (!trait)
                return fail(error,
                            "sampler lost trait distribution: " + traitIds_[i]);
            const double value = trait->valueFromLatent(latent);
            if (!std::isfinite(value))
                return fail(error, "sampler produced non-finite value for " +
                                       traitIds_[i]);
            outValues[i] = value;
        }
        return true;
    }
    std::vector<int> fixedIndex(n, -1);
    std::vector<double> fixedLatent(n, 0.0);
    std::vector<double> fixedPhysical(n, 0.0);
    for (const auto& [id, value] : fixedTraitValues) {
        const auto it = std::find(traitIds_.begin(), traitIds_.end(), id);
        if (it == traitIds_.end()) {
            const ReferenceTraitDistribution* trait = dataset_->trait(id);
            if (!trait)
                return fail(error, "fixed trait is not in dataset: " + id);
            return fail(error, "fixed trait not available in sorted sampler: " +
                                   id);
        }
        const size_t index = static_cast<size_t>(it - traitIds_.begin());
        if (fixedIndex[index] >= 0)
            return fail(error, "duplicate fixed trait: " + id);
        const ReferenceTraitDistribution* trait = dataset_->trait(id);
        if (!trait)
            return fail(error, "fixed trait missing distribution: " + id);
        double latent = 0.0;
        if (!trait->latentFromValue(value, latent))
            return fail(error, "fixed value outside distribution support for " +
                                   id);
        fixedIndex[index] = 1;
        fixedLatent[index] = latent;
        fixedPhysical[index] = value;
    }
    std::vector<size_t> fixedList;
    std::vector<size_t> freeList;
    for (size_t i = 0; i < n; ++i) {
        if (fixedIndex[i] >= 0)
            fixedList.push_back(i);
        else
            freeList.push_back(i);
    }
    const size_t m = fixedList.size();
    const size_t f = freeList.size();
    std::shared_ptr<const ConditionalData> conditional =
        conditionalFor(freeList, fixedList, error);
    if (!conditional) return false;
    std::vector<double> latent(n, 0.0);
    if (m > 0u) {
        for (size_t i = 0; i < f; ++i) {
            double mean = 0.0;
            for (size_t a = 0; a < m; ++a)
                mean += conditional->meanMatrix[i * m + a] *
                        fixedLatent[fixedList[a]];
            latent[freeList[i]] = mean;
        }
    }
    DeterministicPrng prng(
        DeterministicPrng::mixSeed(seed, kSamplingDomainSalt));
    std::vector<double> independent(f, 0.0);
    for (size_t j = 0; j < f; ++j)
        independent[j] =
            ReferenceTraitDistribution::normalQuantile(prng.nextUniform());
    for (size_t i = 0; i < f; ++i) {
        double deviation = 0.0;
        for (size_t j = 0; j < f; ++j)
            deviation += matrixValue(conditional->factor, f, i, j) *
                         independent[j];
        latent[freeList[i]] += variationIntensity * deviation;
    }
    for (size_t i = 0; i < m; ++i)
        latent[fixedList[i]] = fixedLatent[fixedList[i]];
    outValues.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const ReferenceTraitDistribution* trait =
            dataset_->trait(traitIds_[i]);
        if (!trait)
            return fail(error, "sampler lost trait distribution: " + traitIds_[i]);
        double value = 0.0;
        if (fixedIndex[i] >= 0)
            value = fixedPhysical[i];
        else
            value = trait->valueFromLatent(latent[i]);
        if (!std::isfinite(value))
            return fail(error, "sampler produced non-finite value for " +
                                   traitIds_[i]);
        outValues[i] = value;
    }
    return true;
}
