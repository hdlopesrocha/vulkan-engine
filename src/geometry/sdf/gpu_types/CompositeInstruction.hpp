#pragma once

#include <glm/glm.hpp>

#include "src/geometry/sdf/gpu_types/CompositeOpcode.hpp"

// One compact GPU instruction. std430 base alignment is 4 for a struct of
// scalars, so the array stride is exactly 20 bytes (mirrored by the GLSL twin).
//
//   opcode        : CompositeOpcode (or OP_EVAL_PRIMITIVE)
//   operandStart  : primitive record index, or first operand stack slot
//   operandCount  : 0 for primitives, otherwise number of contiguous operands
//   destination   : stack slot that receives this instruction's result
//   parameterIndex: index into the composite parameter array (smooth/blend ops)
struct CompositeInstruction {
    uint32_t opcode = 0;
    uint32_t operandStart = 0;
    uint32_t operandCount = 0;
    uint32_t destination = 0;
    uint32_t parameterIndex = 0;
};

static_assert(sizeof(CompositeInstruction) == 20,
              "CompositeInstruction must match the std430 GLSL twin (5 x uint32)");
