#include "src/geometry/octree/compression/SdfFourierCompressor.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>
#include <vector>

namespace {

size_t gridIndex(int x, int y, int z, int n) {
    return (static_cast<size_t>(z) * n + y) * n + x;
}

void buildCosTable(int n, std::vector<double>& table) {
    table.resize(static_cast<size_t>(n) * n);
    for (int k = 0; k < n; ++k)
        for (int i = 0; i < n; ++i)
            table[static_cast<size_t>(k) * n + i] =
                std::cos(3.14159265358979323846 * k * (i + 0.5) / n);
}

double alpha(int k, int n, bool forward) {
    if (k == 0) return std::sqrt(1.0 / n);
    return std::sqrt(2.0 / n);
}

void transformAxis(std::vector<double>& grid, int n, int axis, bool forward,
                   const std::vector<double>& cosTable) {
    std::vector<double> line(n), out(n);
    const int outerA = axis == 0 ? n : n;
    const int outerB = n;
    for (int b = 0; b < outerB; ++b)
        for (int a = 0; a < outerA; ++a) {
            for (int i = 0; i < n; ++i) {
                int x = axis == 0 ? i : a;
                int y = axis == 1 ? i : (axis == 0 ? a : b);
                int z = axis == 2 ? i : (axis == 1 ? b : (axis == 0 ? b : a));
                if (axis == 0) { x = i; y = a; z = b; }
                else if (axis == 1) { x = a; y = i; z = b; }
                else { x = a; y = b; z = i; }
                line[i] = grid[gridIndex(x, y, z, n)];
            }
            for (int k = 0; k < n; ++k) {
                double acc = 0.0;
                const double aK = alpha(k, n, forward);
                for (int i = 0; i < n; ++i)
                    acc += line[i] * cosTable[static_cast<size_t>(k) * n + i];
                out[k] = forward ? aK * acc : (k == 0 ? 1.0 : 1.0) * acc * aK;
            }
            // Inverse DCT-III uses alpha_k inside the sum, which is handled
            // by multiplying each coefficient once; the loop above already
            // applies alpha(k). Forward and inverse share the same cosine
            // matrix (orthonormal DCT-II/III pair).
            for (int k = 0; k < n; ++k) {
                int x = axis == 0 ? k : (axis == 1 ? a : a);
                int y = axis == 1 ? k : (axis == 0 ? a : b);
                int z = axis == 2 ? k : (axis == 1 ? b : b);
                if (axis == 0) { x = k; y = a; z = b; }
                else if (axis == 1) { x = a; y = k; z = b; }
                else { x = a; y = b; z = k; }
                grid[gridIndex(x, y, z, n)] = out[k];
            }
        }
}

std::vector<double> forwardDct(const SdfVolume& volume) {
    const int n = volume.resolution();
    std::vector<double> grid(static_cast<size_t>(n) * n * n);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const float v = volume.at(x, y, z);
                grid[gridIndex(x, y, z, n)] = std::isfinite(v) ? v : 0.0;
            }
    std::vector<double> cosTable;
    buildCosTable(n, cosTable);
    transformAxis(grid, n, 0, true, cosTable);
    transformAxis(grid, n, 1, true, cosTable);
    transformAxis(grid, n, 2, true, cosTable);
    return grid;
}

void inverseDctInto(const std::vector<double>& coeffGrid, int n,
                    std::vector<double>& spatial) {
    std::vector<double> cosTable;
    buildCosTable(n, cosTable);
    std::vector<double> grid = coeffGrid;
    // Inverse transform along each axis using DCT-III with the same
    // orthonormal basis (the alpha factor is applied to each coefficient).
    for (int axis = 0; axis < 3; ++axis) {
        std::vector<double> line(n), out(n);
        for (int b = 0; b < n; ++b)
            for (int a = 0; a < n; ++a) {
                for (int i = 0; i < n; ++i) {
                    int x = axis == 0 ? i : a;
                    int y = axis == 1 ? i : (axis == 0 ? a : b);
                    int z = axis == 2 ? i : (axis == 1 ? b : (axis == 0 ? b : a));
                    if (axis == 0) { x = i; y = a; z = b; }
                    else if (axis == 1) { x = a; y = i; z = b; }
                    else { x = a; y = b; z = i; }
                    line[i] = grid[gridIndex(x, y, z, n)];
                }
                for (int i = 0; i < n; ++i) {
                    double acc = 0.0;
                    for (int k = 0; k < n; ++k) {
                        const double aK = alpha(k, n, false);
                        acc += aK * line[k] * cosTable[static_cast<size_t>(k) * n + i];
                    }
                    out[i] = acc;
                }
                for (int i = 0; i < n; ++i) {
                    int x = axis == 0 ? i : a;
                    int y = axis == 1 ? i : (axis == 0 ? a : b);
                    int z = axis == 2 ? i : (axis == 1 ? b : (axis == 0 ? b : a));
                    if (axis == 0) { x = i; y = a; z = b; }
                    else if (axis == 1) { x = a; y = i; z = b; }
                    else { x = a; y = b; z = i; }
                    grid[gridIndex(x, y, z, n)] = out[i];
                }
            }
    }
    spatial = std::move(grid);
}

SdfVolume reconstructFromTerms(int n, const std::vector<uint16_t>& freqs,
                               const std::vector<float>& coeffs) {
    std::vector<double> coeffGrid(static_cast<size_t>(n) * n * n, 0.0);
    for (size_t t = 0; t < freqs.size(); ++t) {
        const uint16_t f = freqs[t];
        const int kx = f & 63;
        const int ky = (f >> 6) & 63;
        const int kz = (f >> 12) & 63;
        if (kx >= n || ky >= n || kz >= n) continue;
        coeffGrid[gridIndex(kx, ky, kz, n)] = static_cast<double>(coeffs[t]);
    }
    std::vector<double> spatial;
    inverseDctInto(coeffGrid, n, spatial);
    SdfVolume out(n);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                out.at(x, y, z) = static_cast<float>(spatial[gridIndex(x, y, z, n)]);
    return out;
}


} // namespace

SdfFourierModel SdfFourierCompressor::encode(const SdfVolume& volume,
                                             const SdfCompressionConfig& config) {
    SdfFourierModel model;
    if (!volume.valid()) return model;
    const int n = volume.resolution();
    model.gridResolution = n;
    model.maxFrequency = std::min(config.fourierMaxFrequency, n - 1);
    const std::vector<double> coeff = forwardDct(volume);
    struct Candidate {
        uint16_t freq;
        float value;
    };
    std::vector<Candidate> candidates;
    for (int kz = 0; kz <= model.maxFrequency; ++kz)
        for (int ky = 0; ky <= model.maxFrequency; ++ky)
            for (int kx = 0; kx <= model.maxFrequency; ++kx) {
                const double v = coeff[gridIndex(kx, ky, kz, n)];
                if (!std::isfinite(v) || std::abs(v) < 1.0e-12) continue;
                const uint16_t freq = static_cast<uint16_t>(
                    static_cast<uint32_t>(kx) |
                    (static_cast<uint32_t>(ky) << 6) |
                    (static_cast<uint32_t>(kz) << 12));
                candidates.push_back({freq, static_cast<float>(v)});
            }
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                  const float aa = std::abs(a.value), ab = std::abs(b.value);
                  if (aa != ab) return aa > ab;
                  return a.freq < b.freq;
              });
    const int maxTerms = std::min<int>(config.fourierMaxTerms,
                                       static_cast<int>(candidates.size()));
    const float errorTarget = std::max(config.maxSdfError, 1.0e-6f);
    const float rmsTarget = std::max(config.rmsErrorThreshold, 1.0e-6f);
    int selectedCount = 0;
    float bestMax = 1.0e30f, bestRms = 1.0e30f;
    if (maxTerms > 0) {
        // Incremental separable basis accumulation: adding one term updates
        // the spatial reconstruction in O(n^3) instead of running a full
        // inverse DCT per candidate prefix. The selected prefix is identical
        // to the reference full-reconstruction search (the basis is
        // orthonormal and each term contribution is evaluated independently).
        std::vector<double> reconstruction(static_cast<size_t>(n) * n * n, 0.0);
        std::vector<double> cosTable;
        buildCosTable(n, cosTable);
        std::vector<double> cosAxis[3];
        for (int a = 0; a < 3; ++a) cosAxis[a].resize(n);
        for (int k = 1; k <= maxTerms; ++k) {
            const int t = k - 1;
            const uint16_t f = candidates[static_cast<size_t>(t)].freq;
            const float coeff = candidates[static_cast<size_t>(t)].value;
            const int kx = f & 63;
            const int ky = (f >> 6) & 63;
            const int kz = (f >> 12) & 63;
            const double ax = alpha(kx, n, true);
            const double ay = alpha(ky, n, true);
            const double az = alpha(kz, n, true);
            for (int i = 0; i < n; ++i) {
                cosAxis[0][static_cast<size_t>(i)] =
                    ax * cosTable[static_cast<size_t>(kx) * n + i];
                cosAxis[1][static_cast<size_t>(i)] =
                    ay * cosTable[static_cast<size_t>(ky) * n + i];
                cosAxis[2][static_cast<size_t>(i)] =
                    az * cosTable[static_cast<size_t>(kz) * n + i];
            }
            const double c = static_cast<double>(coeff);
            for (int z = 0; z < n; ++z) {
                const double wz = c * cosAxis[2][static_cast<size_t>(z)];
                for (int y = 0; y < n; ++y) {
                    const double wyz = wz * cosAxis[1][static_cast<size_t>(y)];
                    for (int x = 0; x < n; ++x) {
                        reconstruction[gridIndex(x, y, z, n)] +=
                            wyz * cosAxis[0][static_cast<size_t>(x)];
                    }
                }
            }
            float maxErr = 0.0f;
            double sumSq = 0.0;
            size_t count = 0;
            for (int z = 0; z < n; ++z)
                for (int y = 0; y < n; ++y)
                    for (int x = 0; x < n; ++x) {
                        const float orig = volume.at(x, y, z);
                        if (!std::isfinite(orig)) continue;
                        const float rec = static_cast<float>(
                            reconstruction[gridIndex(x, y, z, n)]);
                        const float d = orig - rec;
                        maxErr = std::max(maxErr, std::abs(d));
                        sumSq += static_cast<double>(d) * d;
                        ++count;
                    }
            const float rmsErr = count > 0
                ? static_cast<float>(std::sqrt(sumSq / static_cast<double>(count)))
                : 0.0f;
            selectedCount = k;
            bestMax = maxErr;
            bestRms = rmsErr;
            if (maxErr <= errorTarget && rmsErr <= rmsTarget) break;
        }
    }
    if (selectedCount > 0) {
        model.frequencies.reserve(static_cast<size_t>(selectedCount));
        model.coefficients.reserve(static_cast<size_t>(selectedCount));
        for (int t = 0; t < selectedCount; ++t) {
            model.frequencies.push_back(candidates[static_cast<size_t>(t)].freq);
            model.coefficients.push_back(candidates[static_cast<size_t>(t)].value);
        }
    }
    (void)bestMax;
    (void)bestRms;
    return model;
}

SdfVolume SdfFourierCompressor::reconstruct(const SdfFourierModel& model) {
    if (!model.valid()) return SdfVolume();
    return reconstructFromTerms(model.gridResolution, model.frequencies,
                                model.coefficients);
}

float SdfFourierCompressor::evaluate(const SdfFourierModel& model,
                                     const glm::vec3& local) {
    if (!model.valid()) return INFINITY;
    const int n = model.gridResolution;
    const glm::vec3 c = glm::clamp(local, glm::vec3(0.0f), glm::vec3(1.0f));
    const glm::vec3 t = c * static_cast<float>(n - 1) + glm::vec3(0.5f);
    double acc = 0.0;
    for (size_t i = 0; i < model.frequencies.size(); ++i) {
        const uint16_t f = model.frequencies[i];
        const int kx = f & 63;
        const int ky = (f >> 6) & 63;
        const int kz = (f >> 12) & 63;
        if (kx >= n || ky >= n || kz >= n) continue;
        const double ax = alpha(kx, n, true);
        const double ay = alpha(ky, n, true);
        const double az = alpha(kz, n, true);
        const double bx = std::cos(3.14159265358979323846 * kx * t.x / n);
        const double by = std::cos(3.14159265358979323846 * ky * t.y / n);
        const double bz = std::cos(3.14159265358979323846 * kz * t.z / n);
        acc += ax * ay * az * model.coefficients[i] * bx * by * bz;
    }
    return static_cast<float>(acc);
}

float SdfFourierCompressor::suitability(const SdfVolume& volume) {
    if (!volume.valid()) return 0.0f;
    const int n = volume.resolution();
    const std::vector<double> coeff = forwardDct(volume);
    double total = 0.0, low = 0.0, high = 0.0;
    for (int kz = 0; kz < n; ++kz)
        for (int ky = 0; ky < n; ++ky)
            for (int kx = 0; kx < n; ++kx) {
                const double v = coeff[gridIndex(kx, ky, kz, n)];
                const double energy = v * v;
                total += energy;
                const int kmax = std::max(kx, std::max(ky, kz));
                if (kmax <= 1) low += energy;
                if (kmax >= std::max(2, n / 2)) high += energy;
            }
    if (total <= 1.0e-18) return 1.0f;
    const double lowFraction = low / total;
    const double highFraction = high / total;
    return static_cast<float>(std::clamp(0.70 * lowFraction + 0.30 * (1.0 - highFraction),
                                         0.0, 1.0));
}
