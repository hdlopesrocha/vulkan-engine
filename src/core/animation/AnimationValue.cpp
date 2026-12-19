#include "src/core/animation/AnimationValue.hpp"

#include <cmath>

AnimationValue AnimationValue::fromFloat(float value) {
    return AnimationValue(AnimationValueType::Float, glm::vec4(value, 0, 0, 0));
}
AnimationValue AnimationValue::fromVec2(const glm::vec2& value) {
    return AnimationValue(AnimationValueType::Vec2, glm::vec4(value.x, value.y, 0, 0));
}
AnimationValue AnimationValue::fromVec3(const glm::vec3& value) {
    return AnimationValue(AnimationValueType::Vec3, glm::vec4(value.x, value.y, value.z, 0));
}
AnimationValue AnimationValue::fromVec4(const glm::vec4& value) {
    return AnimationValue(AnimationValueType::Vec4, value);
}
AnimationValue AnimationValue::fromColor(const glm::vec3& rgb, float alpha) {
    return AnimationValue(AnimationValueType::Color, glm::vec4(rgb.x, rgb.y, rgb.z, alpha));
}
AnimationValue AnimationValue::fromQuat(const glm::quat& q) {
    const glm::quat n = glm::normalize(q);
    return AnimationValue(AnimationValueType::Quat, glm::vec4(n.x, n.y, n.z, n.w));
}
AnimationValue AnimationValue::fromBool(bool value) {
    return AnimationValue(AnimationValueType::Bool, glm::vec4(value ? 1.0f : 0.0f, 0, 0, 0));
}
AnimationValue AnimationValue::fromInt(int value) {
    return AnimationValue(AnimationValueType::Int, glm::vec4(static_cast<float>(value), 0, 0, 0));
}

float AnimationValue::component(int index) const {
    if (index < 0 || index >= 4) return 0.0f;
    return v[index];
}

void AnimationValue::setComponent(int index, float value) {
    if (index < 0 || index >= 4) return;
    v[index] = value;
}

AnimationValue AnimationValue::withType(AnimationValueType targetType) const {
    return AnimationValue(targetType, v);
}

AnimationValue AnimationValue::normalized() const {
    if (type != AnimationValueType::Quat) return *this;
    glm::vec4 q = v;
    const float len = glm::length(q);
    if (len > 1e-8f) q /= len;
    else q = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    return AnimationValue(AnimationValueType::Quat, q);
}

bool AnimationValue::nearlyEquals(const AnimationValue& other, float epsilon) const {
    if (type != other.type) return false;
    const int n = componentCount();
    for (int i = 0; i < n; ++i) {
        if (std::fabs(component(i) - other.component(i)) > epsilon) return false;
    }
    return true;
}
