#include "src/geometry/octree/compression/SdfLowRankCompressor.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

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
                               const std::vector<double>& vectors, int rank,
                               int axis) {
    std::vector<int> order(static_cast<size_t>(rows));
    for (int i = 0; i < rows; ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        if (eig[a] != eig[b]) return eig[a] > eig[b];
        return a < b;
    });
    SdfLowRankModel model;
    model.gridResolution = n;
    model.rank = rank;
    model.axis = axis;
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

void buildAxisMatrix(const SdfVolume& volume, int axis, std::vector<double>& A,
                     int& rows, int& cols) {
    const int n = volume.resolution();
    rows = n;
    cols = n * n;
    A.assign(static_cast<size_t>(rows) * cols, 0.0);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float v = volume.at(x, y, z);
                int row = 0, col = 0;
                if (axis == 0) { row = x; col = y * n + z; }
                else if (axis == 1) { row = y; col = x * n + z; }
                else { row = z; col = y * n + x; }
                A[static_cast<size_t>(row) * cols + col] =
                    std::isfinite(v) ? static_cast<double>(v) : 0.0;
            }
}

float sampleModel(const SdfLowRankModel& model,
                  const std::vector<float>& grid, const glm::vec3& local) {
    const int n = model.gridResolution;
    auto cell = [&](int x, int y, int z) {
        x = std::clamp(x, 0, n - 1);
        y = std::clamp(y, 0, n - 1);
        z = std::clamp(z, 0, n - 1);
        int row = 0, col = 0;
        if (model.axis == 0) { row = x; col = y * n + z; }
        else if (model.axis == 1) { row = y; col = x * n + z; }
        else { row = z; col = y * n + x; }
        (void)grid;
        float value = 0.0f;
        for (int r = 0; r < model.rank; ++r)
            value += model.left[static_cast<size_t>(row) * model.rank + r] *
                     model.right[static_cast<size_t>(r) * n * n + col];
        return value;
    };
    const glm::vec3 c = glm::clamp(local, glm::vec3(0.0f), glm::vec3(1.0f)) *
                        static_cast<float>(n - 1);
    const int x0 = std::clamp(static_cast<int>(std::floor(c.x)), 0, n - 1);
    const int y0 = std::clamp(static_cast<int>(std::floor(c.y)), 0, n - 1);
    const int z0 = std::clamp(static_cast<int>(std::floor(c.z)), 0, n - 1);
    const int x1 = std::min(x0 + 1, n - 1);
    const int y1 = std::min(y0 + 1, n - 1);
    const int z1 = std::min(z0 + 1, n - 1);
    const glm::vec3 f = c - glm::vec3(x0, y0, z0);
    const float wx[2] = {1.0f - f.x, f.x};
    const float wy[2] = {1.0f - f.y, f.y};
    const float wz[2] = {1.0f - f.z, f.z};
    const int ix[2] = {x0, x1};
    const int iy[2] = {y0, y1};
    const int iz[2] = {z0, z1};
    float acc = 0.0f;
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 2; ++j)
            for (int i = 0; i < 2; ++i)
                acc += wx[i] * wy[j] * wz[k] * cell(ix[i], iy[j], iz[k]);
    return acc;
}

void evaluateModelErrors(const SdfVolume& volume, const SdfLowRankModel& model,
                         float& maxError, float& rmsError) {
    const int n = volume.resolution();
    float maxE = 0.0f;
    double sum = 0.0;
    size_t count = 0;
    std::vector<float> unused;
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float orig = volume.at(x, y, z);
                if (!std::isfinite(orig)) continue;
                const glm::vec3 p(static_cast<float>(x) / (n - 1),
                                  static_cast<float>(y) / (n - 1),
                                  static_cast<float>(z) / (n - 1));
                const float rec = sampleModel(model, unused, p);
                const float d = orig - rec;
                maxE = std::max(maxE, std::abs(d));
                sum += static_cast<double>(d) * d;
                ++count;
            }
    maxError = maxE;
    rmsError = count > 0 ? static_cast<float>(std::sqrt(sum / count)) : 0.0f;
}

} // namespace

SdfLowRankModel SdfLowRankCompressor::encode(const SdfVolume& volume,
                                             const SdfCompressionConfig& config) {
    SdfLowRankModel empty;
    if (!volume.valid()) return empty;
    const int n = volume.resolution();
    const int maxRank = std::clamp(config.lowRankMaxRank, 1, n);
    const float errorTarget = std::max(std::min(config.maxSdfError,
                                                config.lowRankTolerance), 1.0e-6f);
    const float rmsTarget = std::max(config.rmsErrorThreshold, 1.0e-6f);
    const int axisCount = config.lowRankOrientationSearch ? 3 : 1;
    struct AxisData {
        int rows = 0, cols = 0;
        std::vector<double> A;
        std::vector<double> eig;
        std::vector<double> vectors;
    };
    AxisData axes[3];
    for (int axis = 0; axis < axisCount; ++axis) {
        buildAxisMatrix(volume, axis, axes[axis].A, axes[axis].rows, axes[axis].cols);
        const int rows = axes[axis].rows;
        const int cols = axes[axis].cols;
        std::vector<double> C(static_cast<size_t>(rows) * rows, 0.0);
        for (int i = 0; i < rows; ++i)
            for (int j = 0; j < rows; ++j) {
                double acc = 0.0;
                for (int c = 0; c < cols; ++c)
                    acc += axes[axis].A[static_cast<size_t>(i) * cols + c] *
                           axes[axis].A[static_cast<size_t>(j) * cols + c];
                C[static_cast<size_t>(i) * rows + j] = acc;
            }
        jacobiEigen(C, rows, axes[axis].eig, axes[axis].vectors);
    }
    SdfLowRankModel best;
    float bestMax = 1.0e30f, bestRms = 1.0e30f;
    for (int rank = 1; rank <= maxRank; ++rank) {
        bool anyPassing = false;
        SdfLowRankModel passing;
        float passingMax = 1.0e30f, passingRms = 1.0e30f;
        for (int axis = 0; axis < axisCount; ++axis) {
            SdfLowRankModel candidate = buildRankModel(
                axes[axis].A, n, axes[axis].rows, axes[axis].cols,
                axes[axis].eig, axes[axis].vectors, rank, axis);
            float maxErr = 0.0f, rmsErr = 0.0f;
            evaluateModelErrors(volume, candidate, maxErr, rmsErr);
            if (maxErr < bestMax ||
                (maxErr == bestMax && rmsErr < bestRms)) {
                best = candidate;
                bestMax = maxErr;
                bestRms = rmsErr;
            }
            if (maxErr <= errorTarget && rmsErr <= rmsTarget) {
                if (!anyPassing || maxErr < passingMax ||
                    (maxErr == passingMax && rmsErr < passingRms)) {
                    passing = std::move(candidate);
                    passingMax = maxErr;
                    passingRms = rmsErr;
                }
                anyPassing = true;
            }
        }
        if (anyPassing) return passing;
    }
    return best;
}

SdfVolume SdfLowRankCompressor::reconstruct(const SdfLowRankModel& model) {
    if (!model.valid()) return SdfVolume();
    const int n = model.gridResolution;
    SdfVolume out(n);
    std::vector<float> unused;
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const glm::vec3 p(static_cast<float>(x) / (n - 1),
                                  static_cast<float>(y) / (n - 1),
                                  static_cast<float>(z) / (n - 1));
                // Direct grid sample avoids trilinear blur on lattice points.
                int row = 0, col = 0;
                if (model.axis == 0) { row = x; col = y * n + z; }
                else if (model.axis == 1) { row = y; col = x * n + z; }
                else { row = z; col = y * n + x; }
                float value = 0.0f;
                for (int r = 0; r < model.rank; ++r)
                    value += model.left[static_cast<size_t>(row) * model.rank + r] *
                             model.right[static_cast<size_t>(r) * n * n + col];
                out.at(x, y, z) = value;
            }
    return out;
}

float SdfLowRankCompressor::evaluate(const SdfLowRankModel& model,
                                     const glm::vec3& local) {
    if (!model.valid()) return INFINITY;
    std::vector<float> unused;
    return sampleModel(model, unused, local);
}
