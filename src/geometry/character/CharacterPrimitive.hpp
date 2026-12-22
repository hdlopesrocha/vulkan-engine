#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterPrimitiveKind.hpp"

// One organic SDF primitive in template-local / bone-local space.
// TaperedCapsule: local axis Y from -radii.z to +radii.z, radii.x at -Y,
// radii.y at +Y. Ellipsoid: radii = semi-axes. Sphere: radius = radii.x.
struct CharacterPrimitive {
    CharacterPrimitiveKind kind = CharacterPrimitiveKind::Ellipsoid;
    glm::vec3 center{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 radii{0.1f, 0.1f, 0.1f};
    CharacterMaterialStyle style = CharacterMaterialStyle::Skin;
};
