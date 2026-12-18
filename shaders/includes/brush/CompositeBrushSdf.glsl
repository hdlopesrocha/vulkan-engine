#ifndef COMPOSITE_BRUSH_SDF_GLSL
#define COMPOSITE_BRUSH_SDF_GLSL

// Linear evaluator for a compiled recursive brush composition.
//
// The recursive CPU tree is compiled (post-order) into a flat instruction
// buffer: every instruction writes its result into a numbered stack slot and
// operand references are contiguous slot ranges. No recursion and no pointer
// chasing happens in the shader. The same include is used by the brush preview
// raymarcher, the solid-surface PAINT/REMOVE test and the compute evaluator.

#include "../../ssbo/CompositeInstruction.glsl"
#include "../../ssbo/CompositePrimitiveGpu.glsl"
#include "../sdf/operations/Combine.glsl"
#include "BrushSdf.glsl"

// Must match kMaxCompositeSlots in src/geometry/sdf/composition/CompositeBrushCompiler.hpp.
const uint COMPOSITE_MAX_STACK = 256u;
const float COMPOSITE_NO_PRIMITIVE = 1.0e6;

layout(std430, set = 1, binding = 1) readonly buffer CompositeInstructionsBlock {
    CompositeInstruction compositeInstructions[];
};
layout(std430, set = 1, binding = 2) readonly buffer CompositeParametersBlock {
    vec4 compositeParameters[];
};
layout(std430, set = 1, binding = 3) readonly buffer CompositePrimitivesBlock {
    CompositePrimitiveGpu compositePrimitives[];
};

float compositePrimitiveDistance(vec3 p, uint index) {
    if (index >= compositePrimitives.length()) return COMPOSITE_NO_PRIMITIVE;
    CompositePrimitiveGpu prim = compositePrimitives[index];

    vec3 sampleP;
    float bias;
    float divisor;
    brushEffectWarp(p, p - prim.translate.xyz, prim.effect0, prim.effect1,
                    prim.flags.y, sampleP, bias, divisor);

    // Existing single-primitive evaluator, now called with the composite
    // record's fields instead of the global BrushSdfBlock.
    float raw = brushRawDistanceShape(sampleP, prim.translate.xyz, prim.sweepStart.xyz,
                                      prim.scale.xyz, prim.rotation, prim.flags.x,
                                      prim.params0, prim.params1, prim.flags.w != 0u,
                                      prim.bevel.x);
    return (raw + bias) / divisor;
}

float compositeBrushDistance(vec3 p) {
    const uint count = min(brush.xComposite.y, uint(compositeInstructions.length()));
    if (count == 0u) return COMPOSITE_NO_PRIMITIVE;

    float stack[COMPOSITE_MAX_STACK];
    for (uint i = 0u; i < count; ++i) {
        CompositeInstruction ins = compositeInstructions[i];
        if (ins.destination >= COMPOSITE_MAX_STACK) continue;

        if (ins.opcode == COMPOSITE_OP_PRIMITIVE) {
            stack[ins.destination] = compositePrimitiveDistance(p, ins.operandStart);
            continue;
        }

        const uint start = min(ins.operandStart, COMPOSITE_MAX_STACK - 1u);
        const uint operands = min(ins.operandCount, COMPOSITE_MAX_STACK - start);
        if (operands < 2u) {
            stack[ins.destination] = COMPOSITE_NO_PRIMITIVE;
            continue;
        }

        const float k = ins.parameterIndex < compositeParameters.length()
                            ? compositeParameters[ins.parameterIndex].x
                            : 0.0f;
        // Opcode 0 is EVAL_PRIMITIVE; the SDF_OP_* ids start at union = 0.
        const uint sdfOp = ins.opcode - 1u;
        float result = stack[start];
        if (ins.opcode == COMPOSITE_OP_BLEND) {
            // Linear mix of two shapes. The compiler enforces two operands;
            // opInterpolation clamps k to [0,1] so the field stays Lipschitz.
            result = sdfCombine(stack[start], stack[start + 1u],
                                SDF_OP_INTERPOLATION, k);
        } else if (ins.opcode == COMPOSITE_OP_SUBTRACTION ||
                   ins.opcode == COMPOSITE_OP_SMOOTH_SUBTRACTION) {
            // CPU convention: base - cut = max(base, -cut). The existing GLSL
            // combinator subtracts its first argument from the second.
            result = sdfCombine(stack[start + 1u], stack[start],
                                ins.opcode == COMPOSITE_OP_SUBTRACTION
                                    ? SDF_OP_SUBTRACTION
                                    : SDF_OP_SMOOTH_SUBTRACTION,
                                k);
        } else {
            for (uint j = 1u; j < operands; ++j) {
                result = sdfCombine(result, stack[start + j], sdfOp, k);
            }
        }
        stack[ins.destination] = result;
    }

    const uint resultSlot = min(brush.xComposite.z, COMPOSITE_MAX_STACK - 1u);
    return stack[resultSlot];
}

#endif // COMPOSITE_BRUSH_SDF_GLSL
