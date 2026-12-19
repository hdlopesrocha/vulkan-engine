#include "src/geometry/octree/compression/SdfLowRankCompressor.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

size_t gridIndex(int x, int y, int z, int n) {
    return (static_cast<size_t>(z) * n + y) * n + x;
}

void jacobiEigen(std::vector<double>& matrix, int n, std::vector<double>& eig,
                 std::vector<double>& vectors) {
    matrix.resize(static_cast<size_t>(n) * n);
    vectors.assign(static_cast<size_t>(n) * n, 0.0);
    for (int i = 0; i < n; ++i) vectors[static_cast<size_t>(i) * n + i] = 1.0;
    std::vector<double> C = matrix;
    std::vector<double> R(static_cast<size_t>(n) * n);
    for (int sweep = 0; sweep < 64; ++sweep) {
        double off = 0.0;
        for (int p = 0; p < n; ++p)
            for (int q = p + 1; q < n; ++q) {
                const double v = C[static_cast<size_t>(p) * n + q];
                off += v * v;
            }
        if (off < 1.0e-26) break;
        for (int p = 0; p < n; ++p)
            for (int q = p + 1; q < n; ++q) {
                const double cpq = C[static_cast<size_t>(p) * n + q];
                if (std::abs(cpq) < 1.0e-18) continue;
                const double cpp = C[static_cast<size_t>(p) * n + p];
                const double cqq = C[static_cast<size_t>(q) * n + q];
                const double tau = (cqq - cpp) / (2.0 * cpq);
                const double t = (tau >= 0.0 ? 1.0 : -1.0) /
                                 (std::abs(tau) + std::sqrt(1.0 + tau * tau));
                const double c = 1.0 / std::sqrt(1.0 + t * t);
                const double s = t * c;
                std::fill(R.begin(), R.end(), 0.0);
                for (int i = 0; i < n; ++i) R[static_cast<size_t>(i) * n + i] = 1.0;
                R[static_cast<size_t>(p) * n + p] = c;
                R[static_cast<size_t>(p) * n + q] = s;
                R[static_cast<size_t>(q) * n + p] = -s;
                R[static_cast<size_t>(q) * n + q] = c;
                // C = R^T C R
                std::vector<double> tmp(static_cast<size_t>(n) * n, 0.0);
                for (int i = 0; i < n; ++i)
                    for (int j = 0; j < n; ++j) {
                        double acc = 0.0;
                        for (int k = 0; k < n; ++k)
                            acc += R[static_cast<size_t>(k) * n + i] *
                                   C[static_cast<size_t>(k) * n + j];
                        tmp[static_cast<size_t>(i) * n + j] = acc;
                    }
                for (int i = 0; i < n; ++i)
                    for (int j = 0; j < n; ++j) {
                        double acc = 0.0;
                        for (int k = 0; k < n; ++k)
                            acc += tmp[static_cast<size_t>(i) * n + k] *
                                   R[static_cast<size_t>(k) * n + j];
                        C[static_cast<size_t>(i) * n + j] = acc;
                    }
                // V = V R
                std::fill(tmp.begin(), tmp.end(), 0.0);
                for (int i = 0; i < n; ++i)
                    for (int j = 0; j < n; ++j) {
                        double acc = 0.0;
                        for (int k = 0; k < n; ++k)
                            acc += vectors[static_cast<size_t>(i) * n + k] *
                                   R[static_cast<size_t>(k) * n + j];
                        tmp[static_cast<size_t>(i) * n + j] = acc;
                    }
                vectors = tmp;
            }
    }
    eig.resize(n);
    for (int i = 0; i < n; ++i) eig[i] = std::max(0.0, C[static_cast<size_t>(i) * n + i]);
}

SdfLowRankModel buildRankModel(const std::vector<double>& A, int n, int rows, int cols,
                               const std::vector<double>& eig,
                               const std::vector<double>& vectors, int rank) {
    std::vector<int> order(static_cast<size_t>(rows));
    for (int i = 0; i < rows; ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        if (eig[a] != eig[b]) return eig[a] > eig[b];
        return a < b;
    });
    SdfLowRankModel model;
    model.gridResolution = n;
    model.rank = rank;
    model.left.assign(static_cast<size_t>(rows) * rank, 0.0f);
    model.right.assign(static_cast<size_t>(rank) * cols, 0.0f);
    for (int r = 0; r < rank; ++r) {
        const int colIndex = order[static_cast<size_t>(r)];
        const double sigma = std::sqrt(eig[static_cast<size_t>(colIndex)]);
        for (int row = 0; row < rows; ++row) {
            model.left[static_cast<size_t>(row) * rank + r] = static_cast<float>(
                vectors[static_cast<size_t>(row) * rows + colIndex] * sigma);
        }
        if (sigma > 1.0e-12) {
            for (int col = 0; col < cols; ++col) {
                double acc = 0.0;
                for (int row = 0; row < rows; ++row)
                    acc += A[static_cast<size_t>(row) * cols + col] *
                           vectors[static_cast<size_t>(row) * rows + colIndex];
                model.right[static_cast<size_t>(r) * cols + col] =
                    static_cast<float>(acc / sigma);
            }
        }
    }
    return model;
}

void evaluateModelErrors(const SdfVolume& volume, const SdfLowRankModel& model,
                         float& maxError, float& rmsError) {
    const int n = volume.resolution();
    const int cols = n * n;
    maxError = 0.0f;
    double sum = 0.0;
    size_t count = 0;
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const int col = y * n + z;
                double v = 0.0;
                for (int r = 0; r < model.rank; ++r)
                    v += model.left[static_cast<size_t>(x) * model.rank + r] *
                         model.right[static_cast<size_t>(r) * cols + col];
                const float orig = volume.at(x, y, z);
                if (!std::isfinite(orig)) continue;
                const float d = orig - static_cast<float>(v);
                maxError = std::max(maxError, std::abs(d));
                sum += static_cast<double>(d) * d;
                ++count;
            }
    rmsError = count > 0 ? static_cast<float>(std::sqrt(sum / count)) : 0.0f;
}

} // namespace

SdfLowRankModel SdfLowRankCompressor::encode(const SdfVolume& volume,
                                             const SdfCompressionConfig& config) {
    SdfLowRankModel empty;
    if (!volume.valid()) return empty;
    const int n = volume.resolution();
    const int rows = n;
    const int cols = n * n;
    std::vector<double> A(static_cast<size_t>(rows) * cols, 0.0);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float v = volume.at(x, y, z);
                A[static_cast<size_t>(x) * cols + y * n + z] =
                    std::isfinite(v) ? v : 0.0;
            }
    std::vector<double> C(static_cast<size_t>(rows) * rows, 0.0);
    for (int i = 0; i < rows; ++i)
        for (int j = 0; j < rows; ++j) {
            double acc = 0.0;
            for (int c = 0; c < cols; ++c)
                acc += A[static_cast<size_t>(i) * cols + c] *
                       A[static_cast<size_t>(j) * cols + c];
            C[static_cast<size_t>(i) * rows + j] = acc;
        }
    std::vector<double> eig, vectors;
    jacobiEigen(C, rows, eig, vectors);
    const int maxRank = std::clamp(config.lowRankMaxRank, 1, rows);
    const float errorTarget = std::max(std::min(config.maxSdfError,
                                                config.lowRankTolerance), 1.0e-6f);
    const float rmsTarget = std::max(config.rmsErrorThreshold, 1.0e-6f);
    SdfLowRankModel chosen;
    float chosenMax = 1.0e30f, chosenRms = 1.0e30f;
    for (int rank = 1; rank <= maxRank; ++rank) {
        SdfLowRankModel candidate = buildRankModel(A, n, rows, cols, eig, vectors, rank);
        float maxErr = 0.0f, rmsErr = 0.0f;
        evaluateModelErrors(volume, candidate, maxErr, rmsErr);
        chosen = std::move(candidate);
        chosenMax = maxErr;
        chosenRms = rmsErr;
        if (maxErr <= errorTarget && rmsErr <= rmsTarget) break;
    }
    (void)chosenMax;
    (void)chosenRms;
    return chosen;
}

SdfVolume SdfLowRankCompressor::reconstruct(const SdfLowRankModel& model) {
    if (!model.valid()) return SdfVolume();
    const int n = model.gridResolution;
    const int rows = n;
    const int cols = n * n;
    SdfVolume out(n);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const int col = y * n + z;
                float value = 0.0f;
                for (int r = 0; r < model.rank; ++r)
                    value += model.left[static_cast<size_t>(x) * model.rank + r] *
                             model.right[static_cast<size_t>(r) * cols + col];
                out.at(x, y, z) = value;
            }
    (void)rows;
    return out;
}

float SdfLowRankCompressor::evaluate(const SdfLowRankModel& model,
                                     const glm::vec3& local) {
    const SdfVolume volume = reconstruct(model);
    return volume.valid() ? volume.sample(local) : INFINITY;
}
