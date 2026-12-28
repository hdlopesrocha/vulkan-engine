#include "src/world/hydrology/HydrologyWaterStamp.hpp"

#include "src/world/hydrology/HydrologyField.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/brushes/brush/RiverPaintBrush.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/MultiUnionDistanceFunction.hpp"
#include "src/geometry/sdf/operations/PaintSignedDistanceOperation.hpp"
#include "src/world/scenes/RiverSurfaceConfig.hpp"

namespace {

constexpr float kHydrologyRiverPaintTile = 16.0f;

// Precomputed 2D signed-distance raster of generated river corridors. The
// paint pass evaluates this O(1) bilinear field on the terrain octree lattice
// instead of evaluating a large union of spline/capsule primitives at every
// lattice point, keeping one existing PaintSignedDistanceOperation +
// RiverPaintBrush apply fast on the full 8 km network. The field is derived
// only from HydrologyField centerlines/widths; stored terrain SDF values are
// untouched.
class HydrologyRiverDistanceFunction final : public SignedDistanceFunction {
public:
    HydrologyRiverDistanceFunction(const HydrologyField& hydro,
                                   std::vector<std::size_t> order,
                                   std::size_t limit, float tileSize,
                                   std::size_t& paintedOut) {
        const glm::vec3 mn = hydro.bounds().getMin();
        const glm::vec3 mx = hydro.bounds().getMax();
        origin_ = glm::vec2(mn.x, mn.z);
        width_ = std::max(mx.x - mn.x, 1.0f);
        depth_ = std::max(mx.z - mn.z, 1.0f);
        step_ = std::max(4.0f, tileSize * 0.5f);
        cols_ = std::max(2, static_cast<int>(std::ceil(width_ / step_)) + 1);
        rows_ = std::max(2, static_cast<int>(std::ceil(depth_ / step_)) + 1);
        pcols_ = cols_ + 2;
        prows_ = rows_ + 2;
        coarseStep_ = std::max(64.0f, step_ * 8.0f);
        ccols_ = std::max(1, static_cast<int>(std::ceil(width_ / coarseStep_)) + 1);
        crows_ = std::max(1, static_cast<int>(std::ceil(depth_ / coarseStep_)) + 1);
        const std::size_t paddedCount =
            static_cast<std::size_t>(pcols_) * static_cast<std::size_t>(prows_);
        std::vector<std::uint8_t> inside(paddedCount, 0u);
        std::vector<std::uint8_t> coarse(
            static_cast<std::size_t>(ccols_) * static_cast<std::size_t>(crows_),
            0u);
        const float minRadius = tileSize * 0.75f;
        const auto& segments = hydro.rivers();
        for (std::size_t oi = 0; oi < limit && oi < order.size(); ++oi) {
            const HydrologyRiverSegment& segment = segments[order[oi]];
            const auto& pts = segment.points;
            if (pts.size() < 2u) continue;
            bool marked = false;
            for (std::size_t k = 1u; k < pts.size(); ++k) {
                const HydrologyRiverPoint& p0 = pts[k - 1u];
                const HydrologyRiverPoint& p1 = pts[k];
                const float r0 = std::max(minRadius, p0.width * 0.5f);
                const float r1 = std::max(minRadius, p1.width * 0.5f);
                const float radius = std::max(r0, r1);
                const float minX = std::min(p0.position.x, p1.position.x) - radius;
                const float maxX = std::max(p0.position.x, p1.position.x) + radius;
                const float minZ = std::min(p0.position.y, p1.position.y) - radius;
                const float maxZ = std::max(p0.position.y, p1.position.y) + radius;
                const int c0 = std::clamp(
                    static_cast<int>(std::floor((minX - origin_.x) / step_)),
                    0, cols_ - 1);
                const int c1 = std::clamp(
                    static_cast<int>(std::ceil((maxX - origin_.x) / step_)),
                    0, cols_ - 1);
                const int r0i = std::clamp(
                    static_cast<int>(std::floor((minZ - origin_.y) / step_)),
                    0, rows_ - 1);
                const int r1i = std::clamp(
                    static_cast<int>(std::ceil((maxZ - origin_.y) / step_)),
                    0, rows_ - 1);
                const glm::vec2 a(p0.position.x, p0.position.y);
                const glm::vec2 b(p1.position.x, p1.position.y);
                const glm::vec2 ab = b - a;
                const float abLen2 = glm::dot(ab, ab);
                for (int r = r0i; r <= r1i; ++r) {
                    const float z = origin_.y + static_cast<float>(r) * step_;
                    for (int c = c0; c <= c1; ++c) {
                        const float x = origin_.x + static_cast<float>(c) * step_;
                        const float t =
                            abLen2 > 1.0e-8f
                                ? std::clamp(
                                      glm::dot(glm::vec2(x, z) - a, ab) / abLen2,
                                      0.0f, 1.0f)
                                : 0.0f;
                        const float d =
                            glm::length(glm::vec2(x, z) - (a + ab * t));
                        const float localRadius = r0 + (r1 - r0) * t;
                        if (d <= localRadius) {
                            inside[static_cast<std::size_t>(r + 1) *
                                       static_cast<std::size_t>(pcols_) +
                                   static_cast<std::size_t>(c + 1)] = 1u;
                            marked = true;
                        }
                    }
                }
                // Conservative coarse occupancy prunes octree nodes that are
                // clearly away from every generated river corridor.
                const int cc0 = std::clamp(
                    static_cast<int>(std::floor((minX - origin_.x) / coarseStep_)),
                    0, ccols_ - 1);
                const int cc1 = std::clamp(
                    static_cast<int>(std::floor((maxX - origin_.x) / coarseStep_)),
                    0, ccols_ - 1);
                const int cr0 = std::clamp(
                    static_cast<int>(std::floor((minZ - origin_.y) / coarseStep_)),
                    0, crows_ - 1);
                const int cr1 = std::clamp(
                    static_cast<int>(std::floor((maxZ - origin_.y) / coarseStep_)),
                    0, crows_ - 1);
                for (int r = cr0; r <= cr1; ++r) {
                    for (int c = cc0; c <= cc1; ++c) {
                        coarse[static_cast<std::size_t>(r) *
                                   static_cast<std::size_t>(ccols_) +
                               static_cast<std::size_t>(c)] = 1u;
                    }
                }
            }
            if (marked) ++paintedOut;
        }
        coarse_ = std::move(coarse);
        constexpr float kInf = 1.0e9f;
        const float diag = step_ * 1.41421356f;
        std::vector<float> dInside(paddedCount, kInf);
        std::vector<float> dOutside(paddedCount, kInf);
        for (std::size_t i = 0; i < paddedCount; ++i) {
            if (inside[i])
                dInside[i] = 0.0f;
            else
                dOutside[i] = 0.0f;
        }
        auto distanceTransform = [&](std::vector<float>& dist) {
            for (int r = 0; r < prows_; ++r) {
                for (int c = 0; c < pcols_; ++c) {
                    float v = dist[static_cast<std::size_t>(r) *
                                       static_cast<std::size_t>(pcols_) +
                                   static_cast<std::size_t>(c)];
                    auto relax = [&](int rr, int cc, float w) {
                        if (rr < 0 || cc < 0 || rr >= prows_ || cc >= pcols_)
                            return;
                        v = std::min(
                            v,
                            dist[static_cast<std::size_t>(rr) *
                                     static_cast<std::size_t>(pcols_) +
                                 static_cast<std::size_t>(cc)] +
                                w);
                    };
                    relax(r - 1, c, step_);
                    relax(r, c - 1, step_);
                    relax(r - 1, c - 1, diag);
                    relax(r - 1, c + 1, diag);
                    dist[static_cast<std::size_t>(r) *
                             static_cast<std::size_t>(pcols_) +
                         static_cast<std::size_t>(c)] = v;
                }
            }
            for (int r = prows_ - 1; r >= 0; --r) {
                for (int c = pcols_ - 1; c >= 0; --c) {
                    float v = dist[static_cast<std::size_t>(r) *
                                       static_cast<std::size_t>(pcols_) +
                                   static_cast<std::size_t>(c)];
                    auto relax = [&](int rr, int cc, float w) {
                        if (rr < 0 || cc < 0 || rr >= prows_ || cc >= pcols_)
                            return;
                        v = std::min(
                            v,
                            dist[static_cast<std::size_t>(rr) *
                                     static_cast<std::size_t>(pcols_) +
                                 static_cast<std::size_t>(cc)] +
                                w);
                    };
                    relax(r + 1, c, step_);
                    relax(r, c + 1, step_);
                    relax(r + 1, c + 1, diag);
                    relax(r + 1, c - 1, diag);
                    dist[static_cast<std::size_t>(r) *
                             static_cast<std::size_t>(pcols_) +
                         static_cast<std::size_t>(c)] = v;
                }
            }
        };
        distanceTransform(dInside);
        distanceTransform(dOutside);
        signedDistance_.resize(paddedCount, 0.0f);
        for (std::size_t i = 0; i < paddedCount; ++i) {
            signedDistance_[i] = inside[i] ? -dOutside[i] : dInside[i];
        }
        m_center = 0.5f * (mn + mx);
        m_sphere = BoundingSphere(
            m_center, glm::length(mx - mn) * 0.5f + step_ * 2.0f);
    }

    bool empty() const { return signedDistance_.empty(); }

    float distance(const glm::vec3& p) const override {
        return sample2D(p.x, p.z);
    }

    ContainmentType check(const BoundingCube& cube) const override {
        const glm::vec3 mn = cube.getMin();
        const glm::vec3 mx = cube.getMax();
        if (mx.x < origin_.x - step_ || mn.x > origin_.x + width_ + step_ ||
            mx.z < origin_.y - step_ || mn.z > origin_.y + depth_ + step_) {
            return ContainmentType::Disjoint;
        }
        const int c0 = std::clamp(
            static_cast<int>(std::floor((mn.x - origin_.x) / coarseStep_)),
            0, ccols_ - 1);
        const int c1 = std::clamp(
            static_cast<int>(std::floor((mx.x - origin_.x) / coarseStep_)),
            0, ccols_ - 1);
        const int r0 = std::clamp(
            static_cast<int>(std::floor((mn.z - origin_.y) / coarseStep_)),
            0, crows_ - 1);
        const int r1 = std::clamp(
            static_cast<int>(std::floor((mx.z - origin_.y) / coarseStep_)),
            0, crows_ - 1);
        for (int r = r0; r <= r1; ++r) {
            for (int c = c0; c <= c1; ++c) {
                if (coarse_[static_cast<std::size_t>(r) *
                                static_cast<std::size_t>(ccols_) +
                            static_cast<std::size_t>(c)] != 0u) {
                    return ContainmentType::Intersects;
                }
            }
        }
        return ContainmentType::Disjoint;
    }

    bool isContained(const BoundingCube&) const override { return false; }
    bool isInfinite() const override { return true; }
    glm::vec3 getCenter() const override { return m_center; }
    BoundingSphere getSphere(const Transformation&, float bias) const override {
        return BoundingSphere(m_sphere.center, m_sphere.radius + bias);
    }

private:
    float sample2D(float x, float z) const {
        if (signedDistance_.empty()) return 1.0f;
        const float gx = std::clamp(
            (x - origin_.x) / step_, 0.0f, static_cast<float>(cols_ - 1));
        const float gz = std::clamp(
            (z - origin_.y) / step_, 0.0f, static_cast<float>(rows_ - 1));
        const int c0 = std::min(cols_ - 2, static_cast<int>(std::floor(gx)));
        const int r0 = std::min(rows_ - 2, static_cast<int>(std::floor(gz)));
        const float tx = gx - static_cast<float>(c0);
        const float tz = gz - static_cast<float>(r0);
        auto at = [&](int c, int r) {
            return signedDistance_[
                static_cast<std::size_t>(r + 1) *
                    static_cast<std::size_t>(pcols_) +
                static_cast<std::size_t>(c + 1)];
        };
        const float d00 = at(c0, r0);
        const float d10 = at(c0 + 1, r0);
        const float d01 = at(c0, r0 + 1);
        const float d11 = at(c0 + 1, r0 + 1);
        return (d00 + (d10 - d00) * tx) +
               ((d01 + (d11 - d01) * tx) - (d00 + (d10 - d00) * tx)) * tz;
    }

    glm::vec2 origin_{0.0f};
    float width_ = 1.0f;
    float depth_ = 1.0f;
    float step_ = 8.0f;
    int cols_ = 0;
    int rows_ = 0;
    int pcols_ = 0;
    int prows_ = 0;
    float coarseStep_ = 64.0f;
    int ccols_ = 0;
    int crows_ = 0;
    std::vector<float> signedDistance_;
    std::vector<std::uint8_t> coarse_;
};

// Precomputed 3D prism signed-distance raster for generated depression lakes.
// The 2D footprint signed distance plus per-cell water-surface/bed elevation
// reconstructs static vertical prisms at each lake's derived water surface;
// O(1) bilinear/raster queries keep large generated lakes fast in one
// AddSignedDistanceOperation apply into the existing transparent water octree
// layer (SimpleBrush(1)), with stored terrain values and rendering untouched.
class HydrologyLakeDistanceFunction final : public SignedDistanceFunction {
public:
    HydrologyLakeDistanceFunction(const HydrologyField& hydro,
                                  std::vector<std::size_t> order,
                                  std::size_t limit, std::size_t& stampedOut) {
        const glm::vec3 mn = hydro.bounds().getMin();
        const glm::vec3 mx = hydro.bounds().getMax();
        origin_ = glm::vec2(mn.x, mn.z);
        width_ = std::max(mx.x - mn.x, 1.0f);
        depth_ = std::max(mx.z - mn.z, 1.0f);
        step_ = std::clamp(hydro.cellStepMeters() * 0.5f, 8.0f, 32.0f);
        cols_ = std::max(2, static_cast<int>(std::ceil(width_ / step_)) + 1);
        rows_ = std::max(2, static_cast<int>(std::ceil(depth_ / step_)) + 1);
        pcols_ = cols_ + 2;
        prows_ = rows_ + 2;
        coarseStep_ = std::max(64.0f, step_ * 4.0f);
        ccols_ = std::max(1, static_cast<int>(std::ceil(width_ / coarseStep_)) + 1);
        crows_ = std::max(1, static_cast<int>(std::ceil(depth_ / coarseStep_)) + 1);
        const std::size_t paddedCount =
            static_cast<std::size_t>(pcols_) * static_cast<std::size_t>(prows_);
        std::vector<std::uint8_t> inside(paddedCount, 0u);
        std::vector<float> top(paddedCount, 0.0f);
        std::vector<float> bottom(paddedCount, 0.0f);
        coarse_.assign(
            static_cast<std::size_t>(ccols_) * static_cast<std::size_t>(crows_),
            0u);
        const auto& lakes = hydro.lakes();
        for (std::size_t oi = 0; oi < limit && oi < order.size(); ++oi) {
            const HydrologyLake& lake = lakes[order[oi]];
            if (lake.shoreline.size() < 3u) continue;
            glm::vec2 lo = lake.shoreline.front();
            glm::vec2 hi = lake.shoreline.front();
            for (const glm::vec2& p : lake.shoreline) {
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
            const int rMin = std::clamp(
                static_cast<int>(std::floor((lo.y - origin_.y) / step_)), 0,
                rows_ - 1);
            const int rMax = std::clamp(
                static_cast<int>(std::ceil((hi.y - origin_.y) / step_)), 0,
                rows_ - 1);
            std::size_t filled = 0u;
            for (int r = rMin; r <= rMax; ++r) {
                const float z = origin_.y + static_cast<float>(r) * step_;
                std::vector<float> crossings;
                const std::size_t n = lake.shoreline.size();
                for (std::size_t i = 0, j = n - 1u; i < n; j = i++) {
                    const glm::vec2& a = lake.shoreline[i];
                    const glm::vec2& b = lake.shoreline[j];
                    if ((a.y > z) == (b.y > z)) continue;
                    const float t = (z - a.y) / (b.y - a.y);
                    crossings.push_back(a.x + t * (b.x - a.x));
                }
                if (crossings.size() < 2u) continue;
                std::sort(crossings.begin(), crossings.end());
                for (std::size_t k = 0; k + 1u < crossings.size(); k += 2u) {
                    const float x0 = crossings[k];
                    const float x1 = crossings[k + 1u];
                    const int cMin = std::max(
                        0, static_cast<int>(std::ceil((x0 - origin_.x) / step_)));
                    const int cMax = std::min(
                        cols_ - 1,
                        static_cast<int>(std::floor((x1 - origin_.x) / step_)));
                    for (int c = cMin; c <= cMax; ++c) {
                        const std::size_t idx =
                            static_cast<std::size_t>(r + 1) *
                                static_cast<std::size_t>(pcols_) +
                            static_cast<std::size_t>(c + 1);
                        if (!inside[idx]) ++filled;
                        inside[idx] = 1u;
                        top[idx] = lake.waterSurfaceElevation;
                        bottom[idx] = lake.minBedElevation - 1.0f;
                    }
                }
            }
            if (filled == 0u) {
                // Sub-cell pond fallback: mark the grid node nearest the
                // lake center so small detected lakes remain represented.
                const int c = std::clamp(
                    static_cast<int>(std::lround(
                        (lake.center.x - origin_.x) / step_)),
                    0, cols_ - 1);
                const int r = std::clamp(
                    static_cast<int>(std::lround(
                        (lake.center.y - origin_.y) / step_)),
                    0, rows_ - 1);
                const std::size_t idx =
                    static_cast<std::size_t>(r + 1) *
                        static_cast<std::size_t>(pcols_) +
                    static_cast<std::size_t>(c + 1);
                inside[idx] = 1u;
                top[idx] = lake.waterSurfaceElevation;
                bottom[idx] = lake.minBedElevation - 1.0f;
                ++filled;
            }
            // Conservatively mark coarse occupancy cells overlapping the
            // lake footprint (used only to prune clearly disjoint cubes).
            const int cc0 = std::clamp(
                static_cast<int>(std::floor((lo.x - origin_.x) / coarseStep_)),
                0, ccols_ - 1);
            const int cc1 = std::clamp(
                static_cast<int>(std::floor((hi.x - origin_.x) / coarseStep_)),
                0, ccols_ - 1);
            const int cr0 = std::clamp(
                static_cast<int>(std::floor((lo.y - origin_.y) / coarseStep_)),
                0, crows_ - 1);
            const int cr1 = std::clamp(
                static_cast<int>(std::floor((hi.y - origin_.y) / coarseStep_)),
                0, crows_ - 1);
            for (int r = cr0; r <= cr1; ++r) {
                for (int c = cc0; c <= cc1; ++c) {
                    coarse_[static_cast<std::size_t>(r) *
                                static_cast<std::size_t>(ccols_) +
                            static_cast<std::size_t>(c)] = 1u;
                }
            }
            if (filled > 0u) ++stampedOut;
        }
        // Propagate surface/bed values one cell outward so bilinear-negative
        // shoreline queries still find a valid prism interval.
        std::vector<float> topFill = top;
        std::vector<float> bottomFill = bottom;
        for (int r = 0; r < prows_; ++r) {
            for (int c = 0; c < pcols_; ++c) {
                const std::size_t idx =
                    static_cast<std::size_t>(r) *
                        static_cast<std::size_t>(pcols_) +
                    static_cast<std::size_t>(c);
                if (!inside[idx]) continue;
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int dc = -1; dc <= 1; ++dc) {
                        const int rr = r + dr;
                        const int cc = c + dc;
                        if (rr < 0 || cc < 0 || rr >= prows_ || cc >= pcols_)
                            continue;
                        const std::size_t ni =
                            static_cast<std::size_t>(rr) *
                                static_cast<std::size_t>(pcols_) +
                            static_cast<std::size_t>(cc);
                        if (!inside[ni]) {
                            topFill[ni] = top[idx];
                            bottomFill[ni] = bottom[idx];
                        }
                    }
                }
            }
        }
        top_ = std::move(topFill);
        bottom_ = std::move(bottomFill);
        inside_ = std::move(inside);
        constexpr float kInf = 1.0e9f;
        const float diag = step_ * 1.41421356f;
        std::vector<float> dInside(paddedCount, kInf);
        std::vector<float> dOutside(paddedCount, kInf);
        for (std::size_t i = 0; i < paddedCount; ++i) {
            if (inside_[i])
                dInside[i] = 0.0f;
            else
                dOutside[i] = 0.0f;
        }
        auto transform = [&](std::vector<float>& dist) {
            for (int r = 0; r < prows_; ++r) {
                for (int c = 0; c < pcols_; ++c) {
                    float v = dist[static_cast<std::size_t>(r) *
                                       static_cast<std::size_t>(pcols_) +
                                   static_cast<std::size_t>(c)];
                    auto relax = [&](int rr, int cc, float w) {
                        if (rr < 0 || cc < 0 || rr >= prows_ || cc >= pcols_)
                            return;
                        v = std::min(
                            v,
                            dist[static_cast<std::size_t>(rr) *
                                     static_cast<std::size_t>(pcols_) +
                                 static_cast<std::size_t>(cc)] + w);
                    };
                    relax(r - 1, c, step_);
                    relax(r, c - 1, step_);
                    relax(r - 1, c - 1, diag);
                    relax(r - 1, c + 1, diag);
                    dist[static_cast<std::size_t>(r) *
                             static_cast<std::size_t>(pcols_) +
                         static_cast<std::size_t>(c)] = v;
                }
            }
            for (int r = prows_ - 1; r >= 0; --r) {
                for (int c = pcols_ - 1; c >= 0; --c) {
                    float v = dist[static_cast<std::size_t>(r) *
                                       static_cast<std::size_t>(pcols_) +
                                   static_cast<std::size_t>(c)];
                    auto relax = [&](int rr, int cc, float w) {
                        if (rr < 0 || cc < 0 || rr >= prows_ || cc >= pcols_)
                            return;
                        v = std::min(
                            v,
                            dist[static_cast<std::size_t>(rr) *
                                     static_cast<std::size_t>(pcols_) +
                                 static_cast<std::size_t>(cc)] + w);
                    };
                    relax(r + 1, c, step_);
                    relax(r, c + 1, step_);
                    relax(r + 1, c + 1, diag);
                    relax(r + 1, c - 1, diag);
                    dist[static_cast<std::size_t>(r) *
                             static_cast<std::size_t>(pcols_) +
                         static_cast<std::size_t>(c)] = v;
                }
            }
        };
        transform(dInside);
        transform(dOutside);
        signedDistance_.resize(paddedCount, 0.0f);
        for (std::size_t i = 0; i < paddedCount; ++i) {
            signedDistance_[i] = inside_[i] ? -dOutside[i] : dInside[i];
        }
        m_center = 0.5f * (mn + mx);
        m_sphere = BoundingSphere(
            m_center, glm::length(mx - mn) * 0.5f + step_ * 2.0f);
    }

    bool empty() const { return signedDistance_.empty(); }

    float distance(const glm::vec3& p) const override {
        if (signedDistance_.empty()) return 1.0f;
        const float gx = std::clamp(
            (p.x - origin_.x) / step_, 0.0f, static_cast<float>(cols_ - 1));
        const float gz = std::clamp(
            (p.z - origin_.y) / step_, 0.0f, static_cast<float>(rows_ - 1));
        const int c0 = std::min(cols_ - 2, static_cast<int>(std::floor(gx)));
        const int r0 = std::min(rows_ - 2, static_cast<int>(std::floor(gz)));
        const float tx = gx - static_cast<float>(c0);
        const float tz = gz - static_cast<float>(r0);
        auto at = [&](const std::vector<float>& field, int c, int r) {
            return field[static_cast<std::size_t>(r + 1) *
                             static_cast<std::size_t>(pcols_) +
                         static_cast<std::size_t>(c + 1)];
        };
        auto bilinear = [&](const std::vector<float>& field) {
            const float f00 = at(field, c0, r0);
            const float f10 = at(field, c0 + 1, r0);
            const float f01 = at(field, c0, r0 + 1);
            const float f11 = at(field, c0 + 1, r0 + 1);
            const float a = f00 + (f10 - f00) * tx;
            const float b = f01 + (f11 - f01) * tx;
            return a + (b - a) * tz;
        };
        const float d2 = bilinear(signedDistance_);
        if (d2 > 0.0f) return d2;
        const float top = bilinear(top_);
        const float bottom = bilinear(bottom_);
        if (!(top > bottom)) return d2;
        const float dy = std::max(bottom - p.y, p.y - top);
        return std::max(d2, dy);
    }

    ContainmentType check(const BoundingCube& cube) const override {
        const glm::vec3 mn = cube.getMin();
        const glm::vec3 mx = cube.getMax();
        if (mx.x < origin_.x - step_ || mn.x > origin_.x + width_ + step_ ||
            mx.z < origin_.y - step_ || mn.z > origin_.y + depth_ + step_) {
            return ContainmentType::Disjoint;
        }
        const int c0 = std::clamp(
            static_cast<int>(std::floor((mn.x - origin_.x) / coarseStep_)),
            0, ccols_ - 1);
        const int c1 = std::clamp(
            static_cast<int>(std::floor((mx.x - origin_.x) / coarseStep_)),
            0, ccols_ - 1);
        const int r0 = std::clamp(
            static_cast<int>(std::floor((mn.z - origin_.y) / coarseStep_)),
            0, crows_ - 1);
        const int r1 = std::clamp(
            static_cast<int>(std::floor((mx.z - origin_.y) / coarseStep_)),
            0, crows_ - 1);
        for (int r = r0; r <= r1; ++r) {
            for (int c = c0; c <= c1; ++c) {
                if (coarse_[static_cast<std::size_t>(r) *
                                static_cast<std::size_t>(ccols_) +
                            static_cast<std::size_t>(c)] != 0u) {
                    return ContainmentType::Intersects;
                }
            }
        }
        return ContainmentType::Disjoint;
    }

    bool isContained(const BoundingCube&) const override { return false; }
    bool isInfinite() const override { return true; }
    glm::vec3 getCenter() const override { return m_center; }
    BoundingSphere getSphere(const Transformation&, float bias) const override {
        return BoundingSphere(m_sphere.center, m_sphere.radius + bias);
    }

private:
    glm::vec2 origin_{0.0f};
    float width_ = 1.0f;
    float depth_ = 1.0f;
    float step_ = 16.0f;
    int cols_ = 0;
    int rows_ = 0;
    int pcols_ = 0;
    int prows_ = 0;
    float coarseStep_ = 64.0f;
    int ccols_ = 0;
    int crows_ = 0;
    std::vector<float> signedDistance_;
    std::vector<float> top_;
    std::vector<float> bottom_;
    std::vector<std::uint8_t> inside_;
    std::vector<std::uint8_t> coarse_;
};

} // namespace

std::size_t paintHydrologyRivers(
    const HydrologyField& hydrology, const BrushPainter& terrainBrush,
    const TextureCoordPainter& terrainPainter, Octree& opaqueLayer,
    Octree::OctreeNodeDataHandler& updateHandler,
    Octree::OctreeNodeDataHandler& deleteHandler, float terrainTileSize,
    const Simplifier& simplifier) {
    if (!hydrology.valid() || !hydrology.config().paintRivers) return 0u;
    // Generated drainage uses the scene terrain leaf resolution (capped at
    // 16 m) for its material paint pass: this keeps the existing
    // RiverPaintBrush marker path but avoids refining the whole terrain
    // octree to 8 m leaves for a dense 8 km river network.
    const float tileSize = std::min(
        std::min(terrainTileSize, kHydrologyRiverPaintTile),
        RiverSurfaceConfig::kMaxTile);
    if (!(tileSize > 0.0f)) return 0u;
    const RiverPaintBrush riverBrush(terrainBrush);
    const PaintSignedDistanceOperation paint;
    const auto& segments = hydrology.rivers();
    std::vector<std::size_t> order(segments.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) {
                         if (segments[a].upstreamAreaMeters2 !=
                             segments[b].upstreamAreaMeters2) {
                             return segments[a].upstreamAreaMeters2 >
                                    segments[b].upstreamAreaMeters2;
                         }
                         return segments[a].id < segments[b].id;
                     });
    const std::size_t limit = std::min<std::size_t>(
        order.size(), hydrology.config().maxPaintedRiverSegments);
    std::size_t painted = 0u;
    HydrologyRiverDistanceFunction riverField(hydrology, order, limit,
                                               tileSize, painted);
    if (painted > 0u && !riverField.empty()) {
        // One octree traversal paints every river corridor with the existing
        // material-only Paint operation and RiverPaintBrush marker. The
        // visible river shading still comes from RiverSurface.glsl; stored
        // terrain SDF values are unchanged.
        opaqueLayer.apply(paint, riverField, riverBrush, terrainPainter,
                          tileSize, simplifier, updateHandler, deleteHandler);
    }
    return painted;
}

std::size_t stampHydrologyLakes(
    const HydrologyField& hydrology, Octree& transparentLayer,
    Octree::OctreeNodeDataHandler& updateHandler,
    Octree::OctreeNodeDataHandler& deleteHandler, float terrainTileSize,
    const Simplifier& simplifier) {
    if (!hydrology.valid() || !hydrology.config().stampLakes) return 0u;
    // Generated shorelines come from the hydrology grid; stamping at the
    // terrain/source tile resolution (capped at 32 m) preserves the derived
    // shoreline and lake surface without refining huge lakes below the
    // source grid resolution.
    const float tileSize = std::clamp(
        std::max(terrainTileSize, hydrology.cellStepMeters()), 8.0f, 32.0f);
    if (!(tileSize > 0.0f)) return 0u;
    const auto& lakes = hydrology.lakes();
    std::vector<std::size_t> order(lakes.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) {
                         if (lakes[a].areaSquareMeters !=
                             lakes[b].areaSquareMeters) {
                             return lakes[a].areaSquareMeters >
                                    lakes[b].areaSquareMeters;
                         }
                         return lakes[a].id < lakes[b].id;
                     });
    const std::size_t limit = std::min<std::size_t>(
        order.size(), hydrology.config().maxRenderedLakes);
    std::size_t stamped = 0u;
    HydrologyLakeDistanceFunction lakeField(hydrology, order, limit, stamped);
    if (stamped > 0u && !lakeField.empty()) {
        const SimpleBrush waterBrush(1);
        const TriplanarMappingPainter painter(glm::vec2(1.0f));
        const AddSignedDistanceOperation add;
        // One union/prism apply into the existing transparent water octree
        // layer; the existing water renderer shades the compiled SDF.
        transparentLayer.apply(add, lakeField, waterBrush, painter, tileSize,
                               simplifier, updateHandler, deleteHandler);
    }
    return stamped;
}
