#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// Rigid local-space transform used by the Task 04 articulation layer. Maps a
// rest local-space point in metres to a posed local-space point in metres:
//   p_posed = rotation * p_rest + translation.
struct WildlifeTransform {
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 translation{0.0f, 0.0f, 0.0f};

    glm::vec3 applyPoint(const glm::vec3& p) const;
    glm::vec3 applyVector(const glm::vec3& v) const;
    bool isIdentity(float eps = 1.0e-6f) const;
};

WildlifeTransform wildlifeTransformIdentity();
WildlifeTransform wildlifeTransformCompose(const WildlifeTransform& parent,
                                           const WildlifeTransform& local);
WildlifeTransform wildlifeTransformInverse(const WildlifeTransform& t);
WildlifeTransform wildlifeTransformAroundPivot(const glm::vec3& pivot,
                                               const glm::quat& rotation);
WildlifeTransform wildlifeTransformFromPivotOffset(const glm::vec3& pivot,
                                                   const glm::quat& rotation,
                                                   const glm::vec3& offset);
