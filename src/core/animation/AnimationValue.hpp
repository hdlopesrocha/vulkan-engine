#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/AnimationValueType.hpp"

// Typed keyframe value. Numeric components live in a vec4 so interpolation and
// modifiers run component-wise for every value type; quaternions store xyzw.
struct AnimationValue {
    AnimationValueType type = AnimationValueType::Float;
    glm::vec4 v = glm::vec4(0.0f);

    AnimationValue() = default;
    AnimationValue(AnimationValueType t, const glm::vec4& value) : type(t), v(value) {}

    static AnimationValue fromFloat(float value);
    static AnimationValue fromVec2(const glm::vec2& value);
    static AnimationValue fromVec3(const glm::vec3& value);
    static AnimationValue fromVec4(const glm::vec4& value);
    static AnimationValue fromColor(const glm::vec3& rgb, float alpha = 1.0f);
    static AnimationValue fromQuat(const glm::quat& q);
    static AnimationValue fromBool(bool value);
    static AnimationValue fromInt(int value);

    int componentCount() const { return animationValueComponentCount(type); }
    float component(int index) const;
    void setComponent(int index, float value);
    glm::vec3 vec3() const { return glm::vec3(v); }
    glm::quat quat() const { return glm::quat(v.w, v.x, v.y, v.z); }
    bool boolValue() const { return v.x >= 0.5f; }
    int intValue() const { return static_cast<int>(v.x >= 0.0f ? v.x + 0.5f : v.x - 0.5f); }
    AnimationValue withType(AnimationValueType targetType) const;
    AnimationValue normalized() const;
    bool nearlyEquals(const AnimationValue& other, float epsilon = 1e-5f) const;
};
