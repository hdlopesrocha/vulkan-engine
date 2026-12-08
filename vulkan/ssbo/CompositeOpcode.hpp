#pragma once

#include <cstdint>

// Opcodes of the flattened GPU program. The first seven values match the
// SDF_OP_* ids in shaders/types/SdfOpType.glsl; EVAL_PRIMITIVE is composition
// specific. Keep in sync with shaders/ssbo/CompositeInstruction.glsl.
enum class CompositeOpcode : uint32_t {
    Primitive = 0,
    Union = 1,
    Intersection = 2,
    Subtraction = 3,
    SmoothUnion = 4,
    SmoothIntersection = 5,
    SmoothSubtraction = 6,
};
