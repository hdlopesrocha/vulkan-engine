#include "src/geometry/physics/SdfLocalGeometry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

float sdBox(const glm::vec3& p, const glm::vec3& half) {
    const glm::vec3 q = glm::abs(p) - half;
    const glm::vec3 qmax = glm::max(q, glm::vec3(0.0f));
    return glm::length(qmax) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.0f);
}

SdfBrickWallSdf makeWall(const SdfWallDestructionSettings::Wall& wall) {
    return SdfBrickWallSdf(wall);
}

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
    const float len = glm::length(v);
    return (len > 1e-8f) ? v / len : fallback;
}

}  // namespace

float SdfLocalGeometry::evaluateLocal(const glm::vec3& local) const {
    switch (type) {
        case SdfLocalShapeType::Sphere:
            return glm::length(local) - radius;
        case SdfLocalShapeType::Box:
            return sdBox(local, halfExtents);
        case SdfLocalShapeType::BrickWall: {
            const SdfBrickWallSdf wallSdf = makeWall(wall);
            float d = wallSdf.distance(local);
            if (cutEnabled) {
                const glm::vec3 center = (cutMin + cutMax) * 0.5f;
                const glm::vec3 half = glm::max((cutMax - cutMin) * 0.5f,
                                                glm::vec3(1e-4f));
                const float cut = sdBox(local - center, half);
                d = std::max(d, -cut);
            }
            return d;
        }
        case SdfLocalShapeType::BrickWallFragment: {
            const glm::vec3 pWall = local + homeCenter;
            const SdfBrickWallSdf wallSdf = makeWall(wall);
            float d = wallSdf.distance(pWall);
            for (const glm::vec4& plane : planes) {
                const float pd = glm::dot(glm::vec3(plane), local) - plane.w;
                if (pd > d) d = pd;
            }
            if (carveEnabled && carveRadius > 0.0f) {
                // Projectile path tunnel through the wall thickness (cylindrical
                // cavity along the wall-normal Z axis): material in the ball's
                // path is crushed out of the Voronoi fragments while fragments
                // outside the tunnel still collide with the sphere.
                const glm::vec2 radial(pWall.x - carveCenterWall.x,
                                       pWall.y - carveCenterWall.y);
                const float cavity = glm::length(radial) - carveRadius;
                d = std::max(d, -cavity);
            }
            return d;
        }
    }
    return 1.0f;
}

glm::vec3 SdfLocalGeometry::gradientLocal(const glm::vec3& local, float eps) const {
    const float e = std::max(eps, 1e-4f);
    const float dx = evaluateLocal(local + glm::vec3(e, 0.0f, 0.0f)) -
                     evaluateLocal(local - glm::vec3(e, 0.0f, 0.0f));
    const float dy = evaluateLocal(local + glm::vec3(0.0f, e, 0.0f)) -
                     evaluateLocal(local - glm::vec3(0.0f, e, 0.0f));
    const float dz = evaluateLocal(local + glm::vec3(0.0f, 0.0f, e)) -
                     evaluateLocal(local - glm::vec3(0.0f, 0.0f, e));
    return safeNormalize(glm::vec3(dx, dy, dz), glm::vec3(0.0f, 1.0f, 0.0f));
}

uint32_t SdfLocalGeometry::materialAtLocal(const glm::vec3& local) const {
    switch (type) {
        case SdfLocalShapeType::Sphere:
            return 3u;
        case SdfLocalShapeType::Box:
            return 4u;
        case SdfLocalShapeType::BrickWall:
        case SdfLocalShapeType::BrickWallFragment: {
            const glm::vec3 pWall = (type == SdfLocalShapeType::BrickWall)
                ? local : local + homeCenter;
            const SdfBrickWallSdf wallSdf = makeWall(wall);
            const SdfBrickWallSdf::Sample s = wallSdf.sample(pWall);
            if (s.material == SdfBrickWallSdf::Material::Brick) return 1u;
            if (s.material == SdfBrickWallSdf::Material::Mortar) return 2u;
            return 0u;
        }
    }
    return 0u;
}

float SdfLocalGeometry::brickVariationAtLocal(const glm::vec3& local) const {
    const glm::vec3 pWall = (type == SdfLocalShapeType::BrickWall)
        ? local : local + homeCenter;
    return makeWall(wall).sample(pWall).brickVariation;
}

void SdfLocalGeometry::recomputeLocalBounds() {
    switch (type) {
        case SdfLocalShapeType::Sphere:
            localMin = glm::vec3(-radius);
            localMax = glm::vec3(radius);
            break;
        case SdfLocalShapeType::Box:
            localMin = -halfExtents;
            localMax = halfExtents;
            break;
        case SdfLocalShapeType::BrickWall:
            localMin = glm::vec3(-wall.width * 0.5f, -wall.height * 0.5f,
                                 -wall.thickness * 0.5f);
            localMax = -localMin;
            break;
        case SdfLocalShapeType::BrickWallFragment:
            break;
    }
}
