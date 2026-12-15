#include "OpenWorldSurface.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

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

inline float cornerSphere(int x, int y, int z,
                          const glm::vec3& f, int cx, int cy, int cz,
                          float radiusScale) {
    const float radius = radiusScale * hashUnit(x + cx, y + cy, z + cz);
    const glm::vec3 d = f - glm::vec3(static_cast<float>(cx),
                                      static_cast<float>(cy),
                                      static_cast<float>(cz));
    return glm::length(d) - radius;
}

// Infinite grid of random-radius spheres on the unit lattice corners. Radii
// stay within radiusScale <= 0.5, so only the eight corners of the point's
// cell can contribute to the field.
inline float sdBase(const glm::vec3& p, float radiusScale) {
    const glm::vec3 cell = glm::floor(p);
    const glm::vec3 f = p - cell;
    const int x = static_cast<int>(cell.x);
    const int y = static_cast<int>(cell.y);
    const int z = static_cast<int>(cell.z);

    float d = cornerSphere(x, y, z, f, 0, 0, 0, radiusScale);
    d = std::min(d, cornerSphere(x, y, z, f, 0, 0, 1, radiusScale));
    d = std::min(d, cornerSphere(x, y, z, f, 0, 1, 0, radiusScale));
    d = std::min(d, cornerSphere(x, y, z, f, 0, 1, 1, radiusScale));
    d = std::min(d, cornerSphere(x, y, z, f, 1, 0, 0, radiusScale));
    d = std::min(d, cornerSphere(x, y, z, f, 1, 0, 1, radiusScale));
    d = std::min(d, cornerSphere(x, y, z, f, 1, 1, 0, radiusScale));
    d = std::min(d, cornerSphere(x, y, z, f, 1, 1, 1, radiusScale));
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
    // Maximum base sphere radius in lattice units. MainScene's amplitude
    // 2048 with frequency 1/4096 gives the article's 0.5-cell sphere radius;
    // 0.5 is also the largest radius for which the eight-cell-corner
    // neighbourhood is sufficient.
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

float OpenWorldSurface::distance(const glm::vec3 &p) const {
    const float frequency = 1.0f / std::max(cellSize_, 1.0e-9f);
    // Work in normalized lattice units: the unit lattice cell is one base
    // noise feature, and one unit of lattice distance is cellSize_ metres.
    glm::vec3 q(p.x * frequency,
                (p.y - params_.offset) * frequency,
                p.z * frequency);

    // Host SDF: the plane y = offset (solid below, air above).
    float d = q.y;
    float scale = 1.0f;
    for (int i = 0; i < octaves_; ++i) {
        // sdFbm octave from IQ's article: evaluate the lattice sphere field
        // scaled to the current octave, clamp it against the inflated host so
        // detail only lives near the previous surface, then smooth-union it.
        float n = scale * sdBase(q, radiusScale_);
        n = smoothMax(n, d - inflation_ * scale, smoothness_ * scale);
        d = smoothMin(n, d, smoothness_ * scale);

        if (i + 1 < octaves_) {
            q = kOctaveTransform * q;
            scale *= gain_;
            if (scale <= 1.0e-7f) break;
        }
    }

    // Convert the octave distances back to world metres.
    return d * cellSize_;
}

float OpenWorldSurface::getHeightAt(float x, float z) const {
    // Trace downward from above the maximum octave extent to the topmost
    // surface crossing, then bisect the sign change.
    const float top = params_.offset + 4.0f * cellSize_ +
                      std::max(params_.amplitude, 0.0f);
    const float bottom = params_.offset - cellSize_;
    float y = top;
    float d = distance(glm::vec3(x, y, z));
    if (d <= 0.0f) return y;
    for (int i = 0; i < 256 && y > bottom; ++i) {
        const float previousY = y;
        y -= std::max(d * 0.8f, 0.05f);
        d = distance(glm::vec3(x, y, z));
        if (d <= 0.0f) {
            float lo = y;
            float hi = previousY;
            for (int step = 0; step < 32; ++step) {
                const float mid = 0.5f * (lo + hi);
                if (distance(glm::vec3(x, mid, z)) <= 0.0f) lo = mid;
                else hi = mid;
            }
            return 0.5f * (lo + hi);
        }
    }
    return params_.offset;
}

ContainmentType OpenWorldSurface::check(const BoundingCube &cube) const {
    (void)cube;
    return ContainmentType::Intersects;
}

bool OpenWorldSurface::isContained(const BoundingCube &cube) const {
    (void)cube;
    return false;
}
