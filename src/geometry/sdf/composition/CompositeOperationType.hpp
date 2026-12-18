#pragma once

#include <cstdint>
#include <string_view>

// Operation ids match SdfOpType (UNION..SMOOTH_SUBTRACTION) so a compiled
// instruction can reuse the existing GLSL combinators without remapping.
enum class CompositeOperationType : uint32_t {
    Union = 0,
    Intersection = 1,
    Subtraction = 2,
    SmoothUnion = 3,
    SmoothIntersection = 4,
    SmoothSubtraction = 5,
    // Linear interpolation of exactly two operands (reuses SDF_OP_INTERPOLATION).
    Blend = 6,
};

constexpr bool isSmoothOperation(CompositeOperationType type) {
    return type == CompositeOperationType::SmoothUnion ||
           type == CompositeOperationType::SmoothIntersection ||
           type == CompositeOperationType::SmoothSubtraction;
}

constexpr std::string_view compositeOperationName(CompositeOperationType type) {
    switch (type) {
        case CompositeOperationType::Union: return "Union";
        case CompositeOperationType::Intersection: return "Intersection";
        case CompositeOperationType::Subtraction: return "Subtraction";
        case CompositeOperationType::SmoothUnion: return "SmoothUnion";
        case CompositeOperationType::SmoothIntersection: return "SmoothIntersection";
        case CompositeOperationType::SmoothSubtraction: return "SmoothSubtraction";
        case CompositeOperationType::Blend: return "Blend";
    }
    return "Unknown";
}
