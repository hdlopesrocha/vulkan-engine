#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

// Crenellated curtain-wall SDF.
//
// Local frame: +X runs along the wall, y = 0 is the wall base, z = 0 is the
// wall centreline. The wall body is a box of `length` x `height` x
// `thickness`; the wall-walk is its top face. Merlons sit on one outer edge
// (local +Z when `parapetOnPositiveZ` is true), separated by crenel gaps, and
// an optional low inner parapet runs along the opposite edge.
//
// This is a generic castle primitive: it removes the need to stamp one box per
// merlon (a 40 m wall would otherwise need ~15 extra octree applies) while
// keeping the crenellation pitch and the walk profile visible in the SDF.
// Parameters are metres and the model transform should be translation +
// rotation only (scale 1); uniform scale is supported and scales every
// parameter together.
//
// `bias` is the octree leaf size, as for the other primitives.
class CrenellatedWallDistanceFunction : public SignedDistanceFunction {
public:
    CrenellatedWallDistanceFunction(const Transformation &model, float bias,
                                    float length, float height, float thickness,
                                    float merlonHeight = 1.5f,
                                    float merlonWidth = 1.3f,
                                    float merlonGap = 1.3f,
                                    bool parapetOnPositiveZ = true,
                                    float innerParapetHeight = 0.35f);

    virtual ~CrenellatedWallDistanceFunction() = default;
    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;

private:
    float m_length = 1.0f;
    float m_height = 1.0f;
    float m_thickness = 1.0f;
    float m_merlonHeight = 0.0f;
    float m_merlonWidth = 0.0f;
    float m_merlonGap = 0.0f;
    float m_innerParapetHeight = 0.0f;
    bool m_parapetOnPositiveZ = true;
    int m_merlonCount = 0;
    float m_firstMerlonX = 0.0f;
};
