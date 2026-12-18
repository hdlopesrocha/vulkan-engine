#include "src/world/terrain/OpenWorldSurface.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <thread>

#include <stb/stb_perlin.h>

namespace {

// IQ's octave transform from iquilezles.org/articles/fbmsdf: a scaled
// rotation (each column has length 2 and they are mutually orthogonal), so
// multiplying the lattice point each octave doubles the spatial frequency and
// rotates the grid to break the alignment between layers. Column-major like
// GLSL mat3(...).
const glm::mat3 kOctaveTransform(
    glm::vec3( 0.00f,  1.60f,  1.20f),
    glm::vec3(-1.60f,  0.72f, -0.96f),
    glm::vec3(-1.20f, -0.96f,  1.28f));

inline float smoothMin(float a, float b, float k) {
    const float kk = std::max(k, 1.0e-6f);
    const float h = std::max(kk - std::abs(a - b), 0.0f) / kk;
    return std::min(a, b) - h * h * kk * 0.25f;
}

inline float smoothMax(float a, float b, float k) {
    return -smoothMin(-a, -b, k);
}

inline std::uint32_t hashCell(int x, int y, int z) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 0x8da6b343u;
    h ^= static_cast<std::uint32_t>(y) * 0xd8163841u;
    h ^= static_cast<std::uint32_t>(z) * 0xcb1ab31fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

inline float hashUnit(int x, int y, int z) {
    return static_cast<float>(hashCell(x, y, z) & 0x00ffffffu) * (1.0f / 16777216.0f);
}

template <OpenWorldSurface::BaseShape Shape>
inline float cornerDistance(const glm::vec3& d, float radius) {
    if constexpr (Shape == OpenWorldSurface::BaseShape::Sphere) {
        return glm::length(d) - radius;
    } else {
        static_assert(Shape == OpenWorldSurface::BaseShape::Sphere,
                      "Unimplemented OpenWorldSurface::BaseShape in cornerDistance");
        return 0.0f;
    }
}

template <OpenWorldSurface::BaseShape Shape>
inline float cornerSdf(int x, int y, int z,
                       const glm::vec3& f, int cx, int cy, int cz,
                       float radiusScale) {
    const float radius = radiusScale * hashUnit(x + cx, y + cy, z + cz);
    const glm::vec3 d = f - glm::vec3(static_cast<float>(cx),
                                      static_cast<float>(cy),
                                      static_cast<float>(cz));
    return cornerDistance<Shape>(d, radius);
}

// Infinite grid of random-radius corner spheres. Radii stay within
// radiusScale <= 0.5, so only the eight corners of the point's cell can
// contribute to the field.
template <OpenWorldSurface::BaseShape Shape>
inline float sdBase(const glm::vec3& p, float radiusScale) {
    const glm::vec3 cell = glm::floor(p);
    const glm::vec3 f = p - cell;
    const int x = static_cast<int>(cell.x);
    const int y = static_cast<int>(cell.y);
    const int z = static_cast<int>(cell.z);

    float d = cornerSdf<Shape>(x, y, z, f, 0, 0, 0, radiusScale);
    d = std::min(d, cornerSdf<Shape>(x, y, z, f, 0, 0, 1, radiusScale));
    d = std::min(d, cornerSdf<Shape>(x, y, z, f, 0, 1, 0, radiusScale));
    d = std::min(d, cornerSdf<Shape>(x, y, z, f, 0, 1, 1, radiusScale));
    d = std::min(d, cornerSdf<Shape>(x, y, z, f, 1, 0, 0, radiusScale));
    d = std::min(d, cornerSdf<Shape>(x, y, z, f, 1, 0, 1, radiusScale));
    d = std::min(d, cornerSdf<Shape>(x, y, z, f, 1, 1, 0, radiusScale));
    d = std::min(d, cornerSdf<Shape>(x, y, z, f, 1, 1, 1, radiusScale));
    return d;
}

template <OpenWorldSurface::BaseShape Shape>
inline float fbmDistance(glm::vec3 q, int octaves,
                         float radiusScale, float gain,
                         float smoothness, float inflation) {
    // Host SDF: the plane y = offset (solid below, air above).
    float d = q.y;
    float scale = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        // sdFbm octave from IQ's article: evaluate the lattice base field
        // scaled to the current octave, clamp it against the inflated host so
        // detail only lives near the previous surface, then smooth-union it.
        float n = scale * sdBase<Shape>(q, radiusScale);
        n = smoothMax(n, d - inflation * scale, smoothness * scale);
        d = smoothMin(n, d, smoothness * scale);

        if (i + 1 < octaves) {
            q = kOctaveTransform * q;
            scale *= gain;
            if (scale <= 1.0e-7f) break;
        }
    }
    return d;
}

} // namespace

OpenWorldSurface::OpenWorldSurface()
    : OpenWorldSurface(Parameters{}) {}

OpenWorldSurface::OpenWorldSurface(const Parameters& parameters)
    : SignedDistanceFunction(glm::vec3(0.0f, parameters.offset, 0.0f),
                             Transformation()),
      params_(parameters) {
    const float frequency = std::max(params_.frequency, 1.0e-9f);
    cellSize_ = 1.0f / frequency;
    // Maximum base radius in lattice units. MainScene's amplitude 2048 with
    // frequency 1/4096 gives the article's 0.5-cell radius; 0.5 is also the
    // largest radius for which the eight-cell-corner neighbourhood is
    // sufficient.
    radiusScale_ = std::clamp(params_.amplitude * frequency, 0.0f, 0.5f);
    gain_ = std::clamp(params_.gain, 0.0f, 1.0f);
    smoothness_ = std::max(params_.smoothness, 0.0f);
    inflation_ = std::max(params_.inflation, 0.0f);
    octaves_ = std::max(params_.octaves, 1);
    params_.frequency = frequency;
    params_.gain = gain_;
    params_.smoothness = smoothness_;
    params_.inflation = inflation_;
    params_.octaves = octaves_;
}

OpenWorldSurface::OpenWorldSurface(const Parameters& parameters,
                                   const BoundingBox& mapBounds,
                                   float columnStep)
    : OpenWorldSurface(parameters) {
    bakeColumns(mapBounds, columnStep);
}

void OpenWorldSurface::bakeColumns(const BoundingBox& mapBounds,
                                   float columnStep) {
    if (params_.baseShape != BaseShape::CappedCylinder ||
        columnStep <= 0.0f) {
        return;
    }
    const glm::vec3 min = mapBounds.getMin();
    const glm::vec3 max = mapBounds.getMax();
    const float width = max.x - min.x;
    const float depth = max.z - min.z;
    if (!(width > 0.0f) || !(depth > 0.0f)) return;
    gridMin_ = glm::vec2(min.x, min.z);
    gridStep_ = columnStep;
    gridWidth_ = static_cast<int>(std::ceil(width / columnStep)) + 1;
    gridHeight_ = static_cast<int>(std::ceil(depth / columnStep)) + 1;
    if (gridWidth_ < 2 || gridHeight_ < 2) return;

    std::vector<float> heights(static_cast<size_t>(gridWidth_) *
                               static_cast<size_t>(gridHeight_));
    const int rows = gridHeight_;
    std::atomic<int> nextRow{0};
    const unsigned hardware = std::thread::hardware_concurrency();
    const unsigned workerCount = std::clamp(
        hardware == 0 ? 1u : hardware, 1u,
        static_cast<unsigned>(rows));
    auto work = [&]() {
        for (;;) {
            const int row = nextRow.fetch_add(1, std::memory_order_relaxed);
            if (row >= rows) break;
            const float z = gridMin_.y + static_cast<float>(row) * gridStep_;
            const size_t base = static_cast<size_t>(row) *
                                static_cast<size_t>(gridWidth_);
            for (int col = 0; col < gridWidth_; ++col) {
                const float x = gridMin_.x +
                                static_cast<float>(col) * gridStep_;
                heights[base + static_cast<size_t>(col)] =
                    getHeightAt(x, z);
            }
        }
    };
    if (workerCount <= 1) {
        work();
    } else {
        std::vector<std::thread> workers;
        workers.reserve(workerCount);
        for (unsigned i = 0; i < workerCount; ++i)
            workers.emplace_back(work);
        for (std::thread& worker : workers) worker.join();
    }

    gridHeights_ = std::move(heights);
    bakeSlopeBounds();
}

void OpenWorldSurface::bakeSlopeBounds() {
    gridSlopeMax_.clear();
    gridProbeRadius_ = 0.0f;
    if (gridHeights_.empty() || !(gridStep_ > 0.0f)) return;
    const int cellsW = gridWidth_ - 1;
    const int cellsH = gridHeight_ - 1;
    if (cellsW < 1 || cellsH < 1) return;

    const size_t cellStride = static_cast<size_t>(cellsW);
    const size_t nodeStride = static_cast<size_t>(gridWidth_);
    std::vector<float> cellSlope(static_cast<size_t>(cellsW) *
                                 static_cast<size_t>(cellsH));
    const float invStep = 1.0f / gridStep_;
    for (int row = 0; row < cellsH; ++row) {
        const size_t r0 = static_cast<size_t>(row) * nodeStride;
        const size_t r1 = r0 + nodeStride;
        for (int col = 0; col < cellsW; ++col) {
            const float h00 = gridHeights_[r0 + static_cast<size_t>(col)];
            const float h10 = gridHeights_[r0 + static_cast<size_t>(col) + 1];
            const float h01 = gridHeights_[r1 + static_cast<size_t>(col)];
            const float h11 = gridHeights_[r1 + static_cast<size_t>(col) + 1];
            // Bilinear H has constant-x and constant-z slopes that are convex
            // combinations of the two opposite edge differences, so the
            // maximum gradient magnitude over the cell is bounded by these
            // per-axis maxima.
            const float slopeX =
                std::max(std::abs(h10 - h00), std::abs(h11 - h01)) * invStep;
            const float slopeZ =
                std::max(std::abs(h01 - h00), std::abs(h11 - h10)) * invStep;
            cellSlope[static_cast<size_t>(row) * cellStride +
                      static_cast<size_t>(col)] =
                std::sqrt(slopeX * slopeX + slopeZ * slopeZ);
        }
    }

    // Any nearest-surface point within `radius` horizontally lies along a
    // segment whose cells are inside this probe disk. Scaling the vertical
    // gap by sqrt(1 + maxSlope^2) is then a lower bound on the 3D distance to
    // the surface; clamping that bound to `radius` stays conservative when the
    // nearest point is farther than the probe disk.
    const float radius = 4.0f * gridStep_;
    gridProbeRadius_ = radius;
    const int pad = static_cast<int>(std::ceil(
                        (radius + 1.41421356237f * gridStep_) / gridStep_)) + 1;

    // Separable sliding-window maximum over the cell grid, evaluated at the
    // grid nodes. Each node's bound covers the Chebyshev pad neighborhood of
    // cells, so the bilinear interpolation of the four cell-corner node
    // bounds is itself an upper bound over the probe disk of any point in the
    // cell.
    std::vector<float> rowMax(static_cast<size_t>(gridWidth_) *
                              static_cast<size_t>(cellsH));
    for (int row = 0; row < cellsH; ++row) {
        const size_t cellRow = static_cast<size_t>(row) * cellStride;
        const size_t outRow = static_cast<size_t>(row) * nodeStride;
        for (int col = 0; col < gridWidth_; ++col) {
            const int begin = std::max(0, col - pad);
            const int end = std::min(cellsW - 1, col + pad);
            float best = 0.0f;
            for (int c = begin; c <= end; ++c) {
                best = std::max(best,
                                cellSlope[cellRow + static_cast<size_t>(c)]);
            }
            rowMax[outRow + static_cast<size_t>(col)] = best;
        }
    }
    gridSlopeMax_.assign(static_cast<size_t>(gridWidth_) *
                             static_cast<size_t>(gridHeight_),
                         0.0f);
    for (int row = 0; row < gridHeight_; ++row) {
        const int begin = std::max(0, row - pad);
        const int end = std::min(cellsH - 1, row + pad);
        const size_t outRow = static_cast<size_t>(row) * nodeStride;
        for (int col = 0; col < gridWidth_; ++col) {
            float best = 0.0f;
            for (int r = begin; r <= end; ++r) {
                best = std::max(
                    best, rowMax[static_cast<size_t>(r) * nodeStride +
                                 static_cast<size_t>(col)]);
            }
            gridSlopeMax_[outRow + static_cast<size_t>(col)] = best;
        }
    }
}

float OpenWorldSurface::sphereFieldDistance(const glm::vec3 &p) const {
    const float frequency = 1.0f / std::max(cellSize_, 1.0e-9f);
    // Work in normalized lattice units: the unit lattice cell is one base
    // noise feature, and one unit of lattice distance is cellSize_ metres.
    const glm::vec3 q(p.x * frequency,
                      (p.y - params_.offset) * frequency,
                      p.z * frequency);
    return fbmDistance<BaseShape::Sphere>(
        q, octaves_, radiusScale_, gain_, smoothness_, inflation_) * cellSize_;
}

float OpenWorldSurface::cappedCylinderDistance(const glm::vec3 &p) const {
    float height = 0.0f;
    float slope = 0.0f;
    if (gridColumnAt(p.x, p.z, height, slope)) {
        // Watertight heightfield: solid below y = H(x, z), air above. Near the
        // surface, the vertical gap divided by the local maximum slope bound
        // is the signed distance to the tangent plane, and the slope bound
        // keeps it a conservative lower bound on the true 3D distance (the
        // octree's center pruning test relies on that). Clamping to the probe
        // radius covers points whose nearest surface lies outside the probe
        // disk without ever overestimating the distance.
        const float gap = p.y - height;
        const float scaled =
            std::abs(gap) / std::sqrt(1.0f + slope * slope);
        const float magnitude = std::min(scaled, gridProbeRadius_);
        return gap >= 0.0f ? magnitude : -magnitude;
    }

    // Unbounded construction (or a query outside the baked map bounds): use
    // the sphere-lattice field and fill its air pockets below the topmost
    // crossing so columns still connect down toward -Y. Outside the baked map
    // the scene's map-box intersection bounds the result.
    float base = sphereFieldDistance(p);
    if (base > 0.0f) {
        float top = 0.0f;
        if (!gridHeightAt(p.x, p.z, top)) {
            top = getHeightAt(p.x, p.z);
        }
        if (p.y < top) base = -base;
    }
    return base;
}

float OpenWorldSurface::distance(const glm::vec3 &p) const {
    if (params_.baseShape == BaseShape::Sphere) {
        return sphereFieldDistance(p);
    }
    return cappedCylinderDistance(p);
}

float OpenWorldSurface::rawHeightAt(float x, float z) const {
    // Trace downward from above the maximum octave extent to the topmost
    // surface crossing, then refine the sign change with a safeguarded secant
    // iteration. This samples the sphere-lattice top surface used to bake the
    // capped-cylinder column grid.
    const float top = params_.offset + 4.0f * cellSize_ +
                      std::max(params_.amplitude, 0.0f);
    const float bottom = params_.offset - cellSize_;
    float y = top;
    float d = sphereFieldDistance(glm::vec3(x, y, z));
    if (d <= 0.0f) return y;
    for (int i = 0; i < 256 && y > bottom; ++i) {
        const float previousY = y;
        const float previousD = d;
        y -= std::max(d * 0.4f, 2.0f);
        d = sphereFieldDistance(glm::vec3(x, y, z));
        if (d <= 0.0f) {
            float lo = y;
            float hi = previousY;
            float dLo = d;
            float dHi = previousD;
            for (int step = 0; step < 20; ++step) {
                float mid = 0.5f * (lo + hi);
                const float denom = dHi - dLo;
                if (std::abs(denom) > 1.0e-6f) {
                    const float secant = (lo * dHi - hi * dLo) / denom;
                    if (secant > lo && secant < hi) mid = secant;
                }
                const float dMid = sphereFieldDistance(glm::vec3(x, mid, z));
                if (dMid <= 0.0f) {
                    lo = mid;
                    dLo = dMid;
                } else {
                    hi = mid;
                    dHi = dMid;
                }
                if (hi - lo <= 1.0e-4f) break;
            }
            return 0.5f * (lo + hi);
        }
    }
    return params_.offset;
}

float OpenWorldSurface::openFieldMask(float x, float z) const {
    if (!params_.flattenOpenFields) return 0.0f;
    const float f = std::max(params_.flattenBiomeScale, 1.0e-8f);
    const float seed = params_.flattenBiomeSeed;
    const float ox = seed * 137.31f;
    const float oz = -seed * 73.17f;
    const float n0 = stb_perlin_noise3(x * f + ox, seed * 0.37f,
                                      z * f + oz, 0, 0, 0);
    const float n1 = stb_perlin_noise3(x * f * 2.03f - ox * 0.7f,
                                      seed * 0.71f + 11.3f,
                                      z * f * 2.03f + oz * 0.5f, 0, 0, 0);
    const float n2 = stb_perlin_noise3(x * f * 4.11f + 31.7f,
                                      seed * 0.19f - 7.9f,
                                      z * f * 4.11f - 19.3f, 0, 0, 0);
    const float n = std::clamp(0.60f * n0 + 0.28f * n1 + 0.12f * n2,
                               -1.0f, 1.0f);
    const float value = std::clamp(0.5f + 0.5f * n, 0.0f, 1.0f);
    const float blend = std::max(params_.flattenBiomeBlend, 1.0e-4f);
    const float lo = params_.flattenBiomeThreshold - blend;
    const float hi = params_.flattenBiomeThreshold + blend;
    const float t = std::clamp((value - lo) / std::max(hi - lo, 1.0e-5f),
                               0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float OpenWorldSurface::ridgedMountainHeight(float x, float z) const {
    if (!params_.ridgedMountains) return 0.0f;
    const float seed = params_.ridgeSeed;
    const float baseF = std::max(params_.ridgeFrequency, 1.0e-8f);
    const float warpF = std::max(params_.ridgeWarpFrequency, 1.0e-8f);
    const float warpScale = params_.ridgeWarpAmplitude /
                            std::max(baseF, 1.0e-8f) * 0.5f;
    const float wx = stb_perlin_noise3(x * warpF + seed * 91.7f,
                                      seed * 0.43f + 17.1f,
                                      z * warpF - seed * 47.3f, 0, 0, 0);
    const float wz = stb_perlin_noise3(x * warpF - seed * 57.9f,
                                      seed * 0.61f - 5.7f,
                                      z * warpF + seed * 83.1f, 0, 0, 0);
    const float qx = x + wx * warpScale;
    const float qz = z + wz * warpScale;

    float total = 0.0f;
    float norm = 0.0f;
    float amp = 1.0f;
    float f = baseF;
    const int octaves = std::clamp(params_.ridgeOctaves, 1, 8);
    const float lacunarity = std::max(params_.ridgeLacunarity, 1.05f);
    const float persistence = std::clamp(params_.ridgePersistence, 0.0f, 0.95f);
    for (int i = 0; i < octaves; ++i) {
        const float n = stb_perlin_noise3(
            qx * f + seed * 13.7f + static_cast<float>(i) * 19.3f,
            seed * 0.31f + static_cast<float>(i) * 7.7f,
            qz * f - seed * 29.1f - static_cast<float>(i) * 11.9f,
            0, 0, 0);
        const float ridge = 1.0f - std::abs(n);
        total += amp * ridge * ridge;
        norm += amp;
        amp *= persistence;
        f *= lacunarity;
    }
    const float ridgeBase = total / std::max(norm, 1.0e-5f);

    // Hydraulic-erosion mimic: thresholded high-frequency ridges carve narrow
    // drainage gullies into the mountain flanks, with a secondary spur field
    // adding chipped crest detail. This is purely procedural, not a simulation.
    const float carveF = baseF * 3.7f;
    const float carveN = stb_perlin_noise3(
        qx * carveF + seed * 3.1f + 41.3f, seed * 0.83f - 9.1f,
        qz * carveF - seed * 5.7f + 23.7f, 0, 0, 0);
    const float carveRidge = (1.0f - std::abs(carveN));
    const float threshold = std::clamp(params_.ridgeCarveThreshold, 0.0f, 0.95f);
    const float carve = std::clamp(
        (carveRidge * carveRidge - threshold) / std::max(1.0f - threshold, 1.0e-4f),
        0.0f, 1.0f);
    const float spurN = stb_perlin_noise3(
        qx * carveF * 0.83f - seed * 7.7f - 17.9f, seed * 0.47f + 27.3f,
        qz * carveF * 0.83f + seed * 4.3f + 63.1f, 0, 0, 0);
    const float spurRidge = 1.0f - std::abs(spurN);
    const float spur = spurRidge * spurRidge;
    const float erosion = std::clamp(params_.ridgeErosionStrength, 0.0f, 1.5f);
    const float eroded = std::pow(std::max(ridgeBase, 0.0f), 1.15f) -
                         erosion * 0.38f * carve * ridgeBase +
                         erosion * 0.10f * spur * ridgeBase;
    return std::max(eroded, 0.0f) * std::max(params_.ridgeAmplitude, 0.0f);
}

float OpenWorldSurface::finalizeTopHeight(float x, float z,
                                          float rawHeight) const {
    float height = rawHeight;
    const float waterLevel = params_.waterLevel;
    float field = 0.0f;
    if (params_.flattenOpenFields) {
        field = openFieldMask(x, z);
        if (field > 0.0f && height > waterLevel) {
            const float target = waterLevel + params_.flattenTargetOffset;
            const float edge = std::max(params_.flattenEdgeSoftness, 0.0f);
            const float rise = edge > 1.0e-4f
                ? std::clamp((height - waterLevel) / edge, 0.0f, 1.0f)
                : 1.0f;
            const float blend = field * rise * rise * (3.0f - 2.0f * rise);
            height = height + (target - height) * blend;
        }
    }
    if (params_.ridgedMountains) {
        const float f = std::max(params_.flattenBiomeScale, 1.0e-8f);
        const float seed = params_.flattenBiomeSeed;
        const float ox = seed * 137.31f;
        const float oz = -seed * 73.17f;
        const float n0 = stb_perlin_noise3(x * f + ox, seed * 0.37f,
                                          z * f + oz, 0, 0, 0);
        const float n1 = stb_perlin_noise3(x * f * 2.03f - ox * 0.7f,
                                          seed * 0.71f + 11.3f,
                                          z * f * 2.03f + oz * 0.5f, 0, 0, 0);
        const float n2 = stb_perlin_noise3(x * f * 4.11f + 31.7f,
                                          seed * 0.19f - 7.9f,
                                          z * f * 4.11f - 19.3f, 0, 0, 0);
        const float value = std::clamp(
            0.5f + 0.5f * (0.60f * n0 + 0.28f * n1 + 0.12f * n2), 0.0f, 1.0f);
        const float blend = std::max(params_.ridgeBiomeBlend, 1.0e-4f);
        const float lo = params_.ridgeBiomeThreshold - blend;
        const float hi = params_.ridgeBiomeThreshold + blend;
        const float t = std::clamp((value - lo) / std::max(hi - lo, 1.0e-5f),
                                   0.0f, 1.0f);
        const float openAtRidge = t * t * (3.0f - 2.0f * t);
        float mountain = 1.0f - openAtRidge;
        if (params_.flattenOpenFields) {
            // Keep flattened open fields free of ridge detail even if the two
            // thresholds differ slightly.
            mountain *= 1.0f - field;
        }
        const float landRise = std::clamp(
            (rawHeight - (waterLevel - 140.0f)) / 280.0f, 0.0f, 1.0f);
        height += ridgedMountainHeight(x, z) * mountain * landRise;
    }
    return height;
}

float OpenWorldSurface::getHeightAt(float x, float z) const {
    if (params_.baseShape == BaseShape::CappedCylinder) {
        float height = 0.0f;
        if (gridHeightAt(x, z, height)) return height;
    }
    return finalizeTopHeight(x, z, rawHeightAt(x, z));
}

bool OpenWorldSurface::gridHeightAt(float x, float z, float &height) const {
    float slope = 0.0f;
    return gridColumnAt(x, z, height, slope);
}

bool OpenWorldSurface::gridColumnAt(float x, float z, float &height,
                                    float &slope) const {
    if (gridHeights_.empty() || !(gridStep_ > 0.0f)) return false;
    const float gx = (x - gridMin_.x) / gridStep_;
    const float gz = (z - gridMin_.y) / gridStep_;
    const float maxX = static_cast<float>(gridWidth_ - 1);
    const float maxZ = static_cast<float>(gridHeight_ - 1);
    if (!(gx >= 0.0f && gx <= maxX && gz >= 0.0f && gz <= maxZ)) {
        return false;
    }
    const int col0 = std::min(static_cast<int>(std::floor(gx)),
                              gridWidth_ - 2);
    const int row0 = std::min(static_cast<int>(std::floor(gz)),
                              gridHeight_ - 2);
    const size_t rowStride = static_cast<size_t>(gridWidth_);
    const size_t i00 = static_cast<size_t>(row0) * rowStride +
                       static_cast<size_t>(col0);
    const float tx = std::clamp(gx - static_cast<float>(col0), 0.0f, 1.0f);
    const float tz = std::clamp(gz - static_cast<float>(row0), 0.0f, 1.0f);
    const float h00 = gridHeights_[i00];
    const float h10 = gridHeights_[i00 + 1];
    const float h01 = gridHeights_[i00 + rowStride];
    const float h11 = gridHeights_[i00 + rowStride + 1];
    const float hx0 = h00 + (h10 - h00) * tx;
    const float hx1 = h01 + (h11 - h01) * tx;
    height = hx0 + (hx1 - hx0) * tz;
    if (!gridSlopeMax_.empty()) {
        const float s00 = gridSlopeMax_[i00];
        const float s10 = gridSlopeMax_[i00 + 1];
        const float s01 = gridSlopeMax_[i00 + rowStride];
        const float s11 = gridSlopeMax_[i00 + rowStride + 1];
        const float sx0 = s00 + (s10 - s00) * tx;
        const float sx1 = s01 + (s11 - s01) * tx;
        slope = sx0 + (sx1 - sx0) * tz;
    } else {
        slope = 0.0f;
    }
    return true;
}

ContainmentType OpenWorldSurface::check(const BoundingCube &cube) const {
    (void)cube;
    return ContainmentType::Intersects;
}

bool OpenWorldSurface::isContained(const BoundingCube &cube) const {
    (void)cube;
    return false;
}
