#include "src/geometry/physics/SdfGeometryLibrary.hpp"

#include <algorithm>
#include <cmath>
#include <limits>


namespace {

void fibonacciDirections(int count, std::vector<glm::vec3>& dirs) {
    dirs.clear();
    const int n = std::max(4, count);
    dirs.reserve(static_cast<size_t>(n));
    const float golden = 2.39996322972865332f; // pi * (3 - sqrt(5))
    for (int i = 0; i < n; ++i) {
        const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
        const float r = std::sqrt(std::max(0.0f, 1.0f - y * y));
        const float phi = golden * static_cast<float>(i);
        dirs.emplace_back(std::cos(phi) * r, y, std::sin(phi) * r);
    }
}

}  // namespace

SdfGeometryLibrary::SdfGeometryLibrary() = default;

void SdfGeometryLibrary::clear() {
    geometries_.clear();
    nextId_ = 1u;
}

const SdfLocalGeometry& SdfGeometryLibrary::get(uint32_t id) const {
    static const SdfLocalGeometry fallback;
    if (id == 0u || id > geometries_.size()) return fallback;
    return geometries_[id - 1u];
}

SdfLocalGeometry* SdfGeometryLibrary::mutableGeometry(uint32_t id) {
    if (id == 0u || id > geometries_.size()) return nullptr;
    return &geometries_[id - 1u];
}

bool SdfGeometryLibrary::contains(uint32_t id) const {
    return id >= 1u && id <= geometries_.size();
}

uint32_t SdfGeometryLibrary::addGeometry(SdfLocalGeometry geometry) {
    geometry.id = nextId_++;
    geometry.recomputeLocalBounds();
    geometries_.push_back(std::move(geometry));
    return geometries_.back().id;
}

uint32_t SdfGeometryLibrary::addSphere(float radius) {
    SdfLocalGeometry g;
    g.type = SdfLocalShapeType::Sphere;
    g.radius = std::max(0.01f, radius);
    return addGeometry(std::move(g));
}

uint32_t SdfGeometryLibrary::addBox(const glm::vec3& halfExtents) {
    SdfLocalGeometry g;
    g.type = SdfLocalShapeType::Box;
    g.halfExtents = glm::max(halfExtents, glm::vec3(1e-4f));
    return addGeometry(std::move(g));
}

uint32_t SdfGeometryLibrary::addBrickWall(const SdfWallDestructionSettings::Wall& wall,
                                          bool cut, const glm::vec3& cutMin,
                                          const glm::vec3& cutMax) {
    SdfLocalGeometry g;
    g.type = SdfLocalShapeType::BrickWall;
    g.wall = wall;
    g.cutEnabled = cut;
    g.cutMin = cutMin;
    g.cutMax = cutMax;
    return addGeometry(std::move(g));
}

uint32_t SdfGeometryLibrary::addBrickWallFragment(
        const SdfWallDestructionSettings::Wall& wall,
        const glm::vec3& homeCenter,
        std::vector<glm::vec4> localPlanes,
        const glm::vec3& localMin,
        const glm::vec3& localMax,
        bool carveEnabled,
        const glm::vec3& carveCenterWall,
        float carveRadius) {
    SdfLocalGeometry g;
    g.type = SdfLocalShapeType::BrickWallFragment;
    g.wall = wall;
    g.homeCenter = homeCenter;
    g.planes = std::move(localPlanes);
    g.localMin = localMin;
    g.localMax = localMax;
    g.carveEnabled = carveEnabled;
    g.carveCenterWall = carveCenterWall;
    g.carveRadius = carveRadius;
    uint32_t id = addGeometry(std::move(g));
    rebuildSurfaceSamples(id, 44);
    return id;
}

void SdfGeometryLibrary::rebuildSurfaceSamples(uint32_t geometryId, int requestedSamples) {
    SdfLocalGeometry* g = mutableGeometry(geometryId);
    if (!g) return;
    g->surfaceSamples.clear();
    const int n = std::clamp(requestedSamples, 8, 96);
    std::vector<glm::vec3> dirs;
    fibonacciDirections(n, dirs);

    if (g->type == SdfLocalShapeType::Sphere) {
        for (const glm::vec3& d : dirs)
            g->surfaceSamples.push_back(d * (g->radius * 0.995f));
        return;
    }
    if (g->type == SdfLocalShapeType::Box) {
        const glm::vec3 h = g->halfExtents;
        for (int sx : {-1, 1}) for (int sy : {-1, 1}) for (int sz : {-1, 1})
            g->surfaceSamples.emplace_back(sx * h.x, sy * h.y, sz * h.z);
        for (int axis = 0; axis < 3; ++axis) {
            for (int s : {-1, 1}) {
                glm::vec3 p(0.0f);
                p[axis] = s * h[axis];
                g->surfaceSamples.push_back(p);
            }
        }
        return;
    }

    if (g->type == SdfLocalShapeType::BrickWall) {
        const SdfBrickWallSdf wallSdf(g->wall);
        const glm::vec3 h = wallSdf.halfExtents();
        // Front/back grid plus perimeter points: enough for coarse static
        // contact rejection when queried.
        for (int iz : {-1, 1}) {
            for (int iy = -2; iy <= 2; ++iy) {
                for (int ix = -3; ix <= 3; ++ix) {
                    g->surfaceSamples.emplace_back(
                        h.x * static_cast<float>(ix) / 3.0f,
                        h.y * static_cast<float>(iy) / 2.0f,
                        h.z * static_cast<float>(iz));
                }
            }
        }
        return;
    }

    // Fragment: ray-cast from the local origin (centre of mass) along each
    // direction to the outer bounds, then march inward to the first surface.
    const glm::vec3 boxHalf = glm::max(
        (g->localMax - g->localMin) * 0.5f, glm::vec3(1e-3f));
    const glm::vec3 boxCenter = (g->localMax + g->localMin) * 0.5f;
    for (const glm::vec3& d : dirs) {
        const glm::vec3 inv(1.0f / (std::fabs(d.x) > 1e-6f ? d.x : 1e-6f),
                            1.0f / (std::fabs(d.y) > 1e-6f ? d.y : 1e-6f),
                            1.0f / (std::fabs(d.z) > 1e-6f ? d.z : 1e-6f));
        glm::vec3 t0v = (boxCenter - boxHalf) * inv;
        glm::vec3 t1v = (boxCenter + boxHalf) * inv;
        glm::vec3 thi = glm::max(t0v, t1v);
        const float tExit = std::min(std::min(thi.x, thi.y), thi.z);
        if (tExit <= 1e-4f) continue;
        // Start just inside the fragment box and march toward the origin
        // (the COM is generally inside the convex cell/wall intersection).
        const float start = tExit + 0.02f;
        auto evalAlong = [&](float t) { return g->evaluateLocal(d * t); };
        float tOuter = start;
        float tInner = 0.0f;
        const float dOuter = evalAlong(tOuter);
        const float dInner = evalAlong(tInner);
        if (dOuter <= 0.0f) {
            // Origin is outside along this ray; march inward from outside
            // to find first crossing.
            float lo = 0.0f, hi = tOuter;
            if (dInner > 0.0f) {
                for (int i = 0; i < 24; ++i) {
                    const float mid = 0.5f * (lo + hi);
                    if (evalAlong(mid) <= 0.0f) hi = mid; else lo = mid;
                }
                g->surfaceSamples.push_back(d * (0.5f * (lo + hi)));
            }
            continue;
        }
        // Outer point is outside solid (positive). If origin is inside
        // (negative), find the crossing between.
        if (dInner < 0.0f) {
            float lo = tInner, hi = tOuter;
            if (lo > hi) std::swap(lo, hi);
            for (int i = 0; i < 26; ++i) {
                const float mid = 0.5f * (lo + hi);
                if (evalAlong(mid) <= 0.0f) lo = mid; else hi = mid;
            }
            g->surfaceSamples.push_back(d * (0.5f * (lo + hi)));
            continue;
        }
        // Both endpoints outside: sample a few intermediate radii for thin
        // concave shells rather than missing the fragment entirely.
        float prevT = tInner, prevD = dInner;
        for (int s = 1; s <= 12; ++s) {
            const float t = tInner + (tOuter - tInner) * static_cast<float>(s) / 12.0f;
            const float dd = evalAlong(t);
            if (dd <= 0.0f) {
                float lo = prevT, hi = t;
                float dlo = prevD;
                if (dlo > 0.0f) {
                    for (int i = 0; i < 20; ++i) {
                        const float mid = 0.5f * (lo + hi);
                        if (evalAlong(mid) <= 0.0f) hi = mid; else lo = mid;
                    }
                    g->surfaceSamples.push_back(d * (0.5f * (lo + hi)));
                    break;
                }
            }
            prevT = t; prevD = dd;
        }
    }
    if (g->surfaceSamples.empty()) {
        // Fallback: box corners clipped to the SDF.
        for (int sx : {-1, 1}) for (int sy : {-1, 1}) for (int sz : {-1, 1}) {
            const glm::vec3 p = boxCenter + glm::vec3(sx * boxHalf.x, sy * boxHalf.y,
                                                      sz * boxHalf.z) * 0.92f;
            if (g->evaluateLocal(p) <= 0.02f) g->surfaceSamples.push_back(p);
        }
    }
}

void SdfGeometryLibrary::rebuildAllSurfaceSamples(int requestedSamples) {
    for (uint32_t i = 1u; i <= geometries_.size(); ++i)
        rebuildSurfaceSamples(i, requestedSamples);
}

float SdfGeometryLibrary::evaluateLocal(uint32_t geometryId, const glm::vec3& local) const {
    return get(geometryId).evaluateLocal(local);
}

float SdfGeometryLibrary::evaluateWorld(uint32_t geometryId, const glm::vec3& position,
                                        const glm::quat& orientation,
                                        const glm::vec3& worldPoint) const {
    const glm::vec3 local = glm::conjugate(glm::normalize(orientation)) *
                            (worldPoint - position);
    return evaluateLocal(geometryId, local);
}

glm::vec3 SdfGeometryLibrary::gradientWorld(uint32_t geometryId,
                                            const glm::vec3& position,
                                            const glm::quat& orientation,
                                            const glm::vec3& worldPoint) const {
    const glm::quat q = glm::normalize(orientation);
    const glm::vec3 local = glm::conjugate(q) * (worldPoint - position);
    return q * get(geometryId).gradientLocal(local);
}

glm::mat3 SdfGeometryLibrary::worldInertia(uint32_t geometryId, const glm::quat& orientation,
                                           const MassProperties& massProps) const {
    (void)geometryId;
    const glm::mat3 r = glm::mat3_cast(glm::normalize(orientation));
    return r * massProps.inertia * glm::transpose(r);
}

glm::mat3 SdfGeometryLibrary::inverseWorldInertia(uint32_t geometryId,
                                                  const glm::quat& orientation,
                                                  const MassProperties& massProps) const {
    (void)geometryId;
    const glm::mat3 r = glm::mat3_cast(glm::normalize(orientation));
    return r * massProps.inverseInertia * glm::transpose(r);
}

SdfGeometryLibrary::MassProperties SdfGeometryLibrary::computeMassProperties(
        uint32_t geometryId, float density, int resolution) const {
    MassProperties out;
    const SdfLocalGeometry& g = get(geometryId);
    const float rho = std::max(0.0f, density);
    if (g.type == SdfLocalShapeType::Sphere) {
        const float r = std::max(g.radius, 1e-4f);
        out.volume = (4.0f / 3.0f) * 3.14159265358979323846f * r * r * r;
        out.mass = out.volume * rho;
        out.centerOfMass = glm::vec3(0.0f);
        const float i = 0.4f * out.mass * r * r;
        out.inertia = glm::mat3(i);
        out.inverseInertia = glm::mat3(out.mass > 1e-8f ? 1.0f / i : 0.0f);
        return out;
    }
    if (g.type == SdfLocalShapeType::Box) {
        const glm::vec3 h = g.halfExtents;
        out.volume = 8.0f * h.x * h.y * h.z;
        out.mass = out.volume * rho;
        out.centerOfMass = glm::vec3(0.0f);
        const float ix = (1.0f / 3.0f) * out.mass * (h.y * h.y + h.z * h.z);
        const float iy = (1.0f / 3.0f) * out.mass * (h.x * h.x + h.z * h.z);
        const float iz = (1.0f / 3.0f) * out.mass * (h.x * h.x + h.y * h.y);
        out.inertia = glm::mat3(ix, 0.0f, 0.0f,
                                0.0f, iy, 0.0f,
                                0.0f, 0.0f, iz);
        out.inverseInertia = glm::mat3(
            ix > 1e-8f ? 1.0f / ix : 0.0f, 0.0f, 0.0f,
            0.0f, iy > 1e-8f ? 1.0f / iy : 0.0f, 0.0f,
            0.0f, 0.0f, iz > 1e-8f ? 1.0f / iz : 0.0f);
        return out;
    }

    // Numerical integration over the local bounds. Density is implied by the
    // signed-distance interior test at cell centres.
    const glm::vec3 ext = glm::max(g.localMax - g.localMin, glm::vec3(1e-3f));
    const float maxExtent = std::max(ext.x, std::max(ext.y, ext.z));
    const int baseRes = std::clamp(resolution, 6, 48);
    glm::ivec3 counts;
    for (int a = 0; a < 3; ++a) {
        counts[a] = std::max(4, static_cast<int>(std::ceil(
            static_cast<float>(baseRes) * ext[a] / maxExtent)));
    }
    const glm::vec3 step = ext / glm::vec3(counts);
    const float cellVol = step.x * step.y * step.z;
    double volume = 0.0;
    glm::dvec3 firstMoment(0.0);
    double xx = 0.0, yy = 0.0, zz = 0.0;
    double xy = 0.0, xz = 0.0, yz = 0.0;
    for (int iz = 0; iz < counts.z; ++iz) {
        for (int iy = 0; iy < counts.y; ++iy) {
            for (int ix = 0; ix < counts.x; ++ix) {
                const glm::vec3 p = g.localMin + glm::vec3(
                    (static_cast<float>(ix) + 0.5f) * step.x,
                    (static_cast<float>(iy) + 0.5f) * step.y,
                    (static_cast<float>(iz) + 0.5f) * step.z);
                if (g.evaluateLocal(p) > 0.0f) continue;
                volume += cellVol;
                firstMoment += glm::dvec3(p) * static_cast<double>(cellVol);
                const double x = p.x, y = p.y, z = p.z;
                xx += x * x * cellVol;
                yy += y * y * cellVol;
                zz += z * z * cellVol;
                xy += x * y * cellVol;
                xz += x * z * cellVol;
                yz += y * z * cellVol;
            }
        }
    }
    if (volume < 1e-9) {
        return out;
    }
    out.volume = static_cast<float>(volume);
    out.mass = out.volume * rho;
    const glm::dvec3 c = firstMoment / volume;
    out.centerOfMass = glm::vec3(c);
    const double m = static_cast<double>(out.mass);
    const double cmx = c.x, cmy = c.y, cmz = c.z;
    const double cxx = xx / volume - cmx * cmx;
    const double cyy = yy / volume - cmy * cmy;
    const double czz = zz / volume - cmz * cmz;
    const double cxy = xy / volume - cmx * cmy;
    const double cxz = xz / volume - cmx * cmz;
    const double cyz = yz / volume - cmy * cmz;
    const double ixx = m * (cyy + czz);
    const double iyy = m * (cxx + czz);
    const double izz = m * (cxx + cyy);
    const double ixy = -m * cxy;
    const double ixz = -m * cxz;
    const double iyz = -m * cyz;
    out.inertia = glm::mat3(
        static_cast<float>(ixx), static_cast<float>(ixy), static_cast<float>(ixz),
        static_cast<float>(ixy), static_cast<float>(iyy), static_cast<float>(iyz),
        static_cast<float>(ixz), static_cast<float>(iyz), static_cast<float>(izz));
    const double det =
        ixx * (iyy * izz - iyz * iyz) -
        ixy * (ixy * izz - iyz * ixz) +
        ixz * (ixy * iyz - iyy * ixz);
    if (std::fabs(det) > 1e-12) {
        const double invDet = 1.0 / det;
        const double a = (iyy * izz - iyz * iyz) * invDet;
        const double b = (ixz * iyz - ixy * izz) * invDet;
        const double cc = (ixy * iyz - ixz * iyy) * invDet;
        const double d = (ixx * izz - ixz * ixz) * invDet;
        const double e = (ixy * ixz - ixx * iyz) * invDet;
        const double f = (ixx * iyy - ixy * ixy) * invDet;
        out.inverseInertia = glm::mat3(
            static_cast<float>(a), static_cast<float>(b), static_cast<float>(cc),
            static_cast<float>(b), static_cast<float>(d), static_cast<float>(e),
            static_cast<float>(cc), static_cast<float>(e), static_cast<float>(f));
    } else {
        const float inv = out.mass > 1e-8f ? 1.0f / out.mass : 0.0f;
        out.inverseInertia = glm::mat3(inv);
    }
    return out;
}

void SdfGeometryLibrary::restoreRaw(std::vector<SdfLocalGeometry> geometries) {
    geometries_ = std::move(geometries);
    uint32_t maxId = 0u;
    for (const SdfLocalGeometry& g : geometries_)
        maxId = std::max(maxId, g.id);
    nextId_ = maxId + 1u;
}
