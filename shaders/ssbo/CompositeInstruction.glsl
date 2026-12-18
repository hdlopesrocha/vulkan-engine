#ifndef COMPOSITE_INSTRUCTION_GLSL
#define COMPOSITE_INSTRUCTION_GLSL

// std430 struct of scalars: base alignment 4, array stride 20 bytes.
// Mirrors src/render/gpu/ssbo/CompositeInstruction.hpp.
struct CompositeInstruction {
    uint opcode;
    uint operandStart;
    uint operandCount;
    uint destination;
    uint parameterIndex;
};

const uint COMPOSITE_OP_PRIMITIVE = 0u;
const uint COMPOSITE_OP_UNION = 1u;
const uint COMPOSITE_OP_INTERSECTION = 2u;
const uint COMPOSITE_OP_SUBTRACTION = 3u;
const uint COMPOSITE_OP_SMOOTH_UNION = 4u;
const uint COMPOSITE_OP_SMOOTH_INTERSECTION = 5u;
const uint COMPOSITE_OP_SMOOTH_SUBTRACTION = 6u;
const uint COMPOSITE_OP_BLEND = 7u;

#endif // COMPOSITE_INSTRUCTION_GLSL
