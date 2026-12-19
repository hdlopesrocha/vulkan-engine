#pragma once

enum class AnimationValueType {
    Float = 0,
    Vec2,
    Vec3,
    Vec4,
    Color,
    Quat,
    Bool,
    Int
};

inline int animationValueComponentCount(AnimationValueType type) {
    switch (type) {
        case AnimationValueType::Float: return 1;
        case AnimationValueType::Vec2: return 2;
        case AnimationValueType::Vec3: return 3;
        case AnimationValueType::Vec4: return 4;
        case AnimationValueType::Color: return 4;
        case AnimationValueType::Quat: return 4;
        case AnimationValueType::Bool: return 1;
        case AnimationValueType::Int: return 1;
    }
    return 1;
}

inline const char* animationValueTypeName(AnimationValueType type) {
    switch (type) {
        case AnimationValueType::Float: return "float";
        case AnimationValueType::Vec2: return "vec2";
        case AnimationValueType::Vec3: return "vec3";
        case AnimationValueType::Vec4: return "vec4";
        case AnimationValueType::Color: return "color";
        case AnimationValueType::Quat: return "quat";
        case AnimationValueType::Bool: return "bool";
        case AnimationValueType::Int: return "int";
    }
    return "float";
}
