#pragma once
#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/BoundingVolume.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"

class HeightFieldSurface;

class SignedDistanceFunction {
protected:
    // Bounding sphere used by the shared check()/isContained() implementations.
    // Derived primitives fill it in their constructor body (getSphere() must be
    // called after the base is constructed so it can read getCenter()).
    BoundingSphere m_sphere;
    glm::vec3 m_center{};
    Transformation m_model{};
    SignedDistanceFunction() {}
    SignedDistanceFunction(const Transformation &model) : m_model(model) {}
    SignedDistanceFunction(const glm::vec3 &center, const Transformation &model) : m_center(center), m_model(model) {}

    // Shared isotropic bounding sphere (radius = |scale| * sqrt(0.5) + bias).
    // Deliberately a helper instead of the default getSphere() body: subclasses
    // that do not override getSphere() must keep returning an empty sphere.
    static BoundingSphere isotropicSphere(const glm::vec3 &center, const Transformation &model, float bias) {
        return BoundingSphere(center, glm::length(model.scale) * glm::sqrt(0.5f) + bias);
    }
public:
    virtual ~SignedDistanceFunction() = default;
    virtual float distance(const glm::vec3 &p) const = 0;
    virtual glm::vec3 getCenter() const { return m_center; }
    glm::quat getRotation() const { return m_model.quaternion; }
    glm::vec3 getScale() const { return m_model.scale; }

    // Unbounded fields (an infinite heightfield) have no finite root box to
    // grow to: Octree::expand keeps the current root and finite clips arrive
    // as composed shapes (see IntersectedDistanceFunction).
    virtual bool isInfinite() const { return false; }

    // Non-null when the octree may cache this shape's expensive heightfield
    // sample per (x, z) (see HeightFieldSurface/ShapeSdfCache). Heightmap-only
    // shapes return this; a composed clip forwards the capability while still
    // applying the clip's y-dependent distance per query.
    virtual const HeightFieldSurface * heightFieldSurface() const { return nullptr; }

    virtual ContainmentType check(const BoundingCube &cube) const { return m_sphere.test(cube); }
    virtual bool isContained(const BoundingCube &cube) const { return cube.contains(m_sphere); }
    virtual BoundingSphere getSphere(const Transformation &/*model*/, float /*bias*/) const { return BoundingSphere(); }
    // Conservative bound already computed by the constructor. Composition
    // wrappers use this to merge child bounds without knowing their models.
    const BoundingSphere& getBoundingSphere() const { return m_sphere; }
};

 