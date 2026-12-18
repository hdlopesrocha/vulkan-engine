#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <unordered_set>

namespace {

bool validOperand(const CompositeBrush& brush, const BrushOperand& operand) {
    return operand.isOperation ? operand.index < brush.operationCount()
                               : operand.index < brush.primitiveCount();
}

float operationSmoothK(const OperationNode& node) {
    if (const auto* smooth = std::get_if<SmoothOperationParameters>(&node.parameters))
        return smooth->k;
    return 0.0f;
}

float operationBlendFactor(const OperationNode& node) {
    if (const auto* blend = std::get_if<BlendParameters>(&node.parameters))
        return blend->factor;
    return 0.0f;
}

// Both smooth operations and Blend store one scalar in the GPU parameter array.
bool hasOperationParameter(CompositeOperationType type) {
    return isSmoothOperation(type) || type == CompositeOperationType::Blend;
}

float operationScalar(const OperationNode& node) {
    return isSmoothOperation(node.type) ? operationSmoothK(node)
                                         : operationBlendFactor(node);
}

// CompositeOperationType uses SDF_OP_* ids (Union = 0), while opcode 0 is
// reserved for EVAL_PRIMITIVE in the GPU program.
CompositeOpcode opcodeFor(CompositeOperationType type) {
    return static_cast<CompositeOpcode>(static_cast<uint32_t>(type) + 1u);
}

float tetraBevel(const CompositePrimitive& primitive) {
    if (primitive.sdfType != 11) return 0.0f;
    const glm::vec3 a = glm::abs(primitive.scale);
    const float minScale = std::min({a.x, a.y, a.z});
    const float sampleSize = std::min(primitive.minSize,
                                      std::max(minScale * (1.0f / 64.0f), 0.5f));
    return std::min(std::max(sampleSize, 0.0f), 0.15f * minScale);
}

CompositePrimitiveGpu toGpu(const CompositePrimitive& primitive) {
    CompositePrimitiveGpu gpu;
    gpu.translate = glm::vec4(primitive.translate, 1.0f);
    gpu.scale = glm::vec4(primitive.scale, 0.0f);
    gpu.rotation = glm::vec4(primitive.rot.x, primitive.rot.y,
                             primitive.rot.z, primitive.rot.w);
    switch (primitive.sdfType) {
        case 2: // Capsule
        case 9: // Tapered capsule
            gpu.params0 = glm::vec4(primitive.capsuleA, primitive.capsuleRadius);
            gpu.params1 = glm::vec4(primitive.capsuleB, 0.0f);
            break;
        case 5: // Torus
            gpu.params0 = glm::vec4(primitive.torusRadii, 0.0f, 0.0f);
            break;
        case 8: // Tapered cylinder
            gpu.params0 = glm::vec4(primitive.taperedCylinderRadii, 0.0f, 0.0f);
            break;
        case 12: // Prism
            gpu.params0 = glm::vec4(static_cast<float>(primitive.prismSides),
                                    primitive.prismRadius, primitive.prismHalfDepth, 0.0f);
            break;
        default:
            break;
    }
    if (primitive.sdfType == 9) gpu.params1.w = primitive.taperedCapsuleRadii.y;
    gpu.effect0 = glm::vec4(primitive.effectAmplitude, primitive.effectFrequency,
                            primitive.effectThreshold, primitive.effectCellSize);
    gpu.effect1 = glm::vec4(primitive.effectBrightness, primitive.effectContrast, 0.0f, 0.0f);
    gpu.sweepStart = glm::vec4(primitive.previousTranslate, 1.0f);
    gpu.flags = glm::uvec4(
        static_cast<uint32_t>(std::clamp(primitive.sdfType, 0, 12)),
        primitive.useEffect ? static_cast<uint32_t>(std::clamp(primitive.effectType, 0, 5)) + 1u : 0u,
        static_cast<uint32_t>(std::max(primitive.materialIndex, 0)),
        primitive.sweepMode ? 1u : 0u);
    gpu.bevel = glm::vec4(tetraBevel(primitive), 0.0f, 0.0f, 0.0f);
    return gpu;
}

struct Validator {
    const CompositeBrush& brush;
    CompositeBrushValidation result;

    bool fail(const char* message, uint32_t index = 0) {
        result.valid = false;
        result.message = message;
        result.elementIndex = index;
        return false;
    }

    bool operandCount(const OperationNode& node, uint32_t index) {
        const size_t count = node.operands.size();
        if (node.type == CompositeOperationType::Subtraction ||
            node.type == CompositeOperationType::SmoothSubtraction) {
            if (count != 2) return fail("subtraction requires exactly two operands", index);
        } else if (node.type == CompositeOperationType::Blend) {
            if (count != 2) return fail("blend requires exactly two operands", index);
        } else if (count < 2) {
            return fail("union/intersection requires at least two operands", index);
        }
        return true;
    }

    bool parameters(const OperationNode& node, uint32_t index) {
        if (hasOperationParameter(node.type)) {
            const float scalar = operationScalar(node);
            if (!std::isfinite(scalar))
                return fail("operation parameter is not finite", index);
        }
        return true;
    }

    // 0 = unvisited, 1 = on the current path, 2 = fully checked.
    bool walk(uint32_t opIndex, std::vector<uint8_t>& state, uint32_t depth) {
        if (depth > kMaxCompositeDepth) return fail("composition nesting limit exceeded", opIndex);
        if (state[opIndex] == 1) return fail("cyclic composition reference", opIndex);
        if (state[opIndex] == 2) return true;
        const OperationNode* node = brush.operation(opIndex);
        if (!node) return fail("invalid operation reference", opIndex);
        if (!operandCount(*node, opIndex) || !parameters(*node, opIndex)) return false;
        state[opIndex] = 1;
        for (const BrushOperand& operand : node->operands) {
            if (!validOperand(brush, operand))
                return fail("invalid operand reference", opIndex);
            if (operand.isOperation && !walk(operand.index, state, depth + 1)) return false;
        }
        state[opIndex] = 2;
        return true;
    }

    CompositeBrushValidation run() {
        result = CompositeBrushValidation{};
        if (!brush.hasRoot()) {
            fail("composition has no root operand");
            return result;
        }
        if (!validOperand(brush, brush.root())) {
            fail("invalid root operand reference");
            return result;
        }
        std::vector<uint8_t> state(brush.operationCount(), 0);
        if (brush.root().isOperation && !walk(brush.root().index, state, 0)) return result;
        // Validate every operation, including unreachable ones, so edits cannot
        // leave a latent invalid node that would fail after a root change.
        for (uint32_t i = 0; i < brush.operationCount(); ++i) {
            const OperationNode* node = brush.operation(i);
            if (!node || !operandCount(*node, i) || !parameters(*node, i)) return result;
            for (const BrushOperand& operand : node->operands) {
                if (!validOperand(brush, operand)) {
                    fail("invalid operand reference", i);
                    return result;
                }
            }
            if (!walk(i, state, 0)) return result;
        }
        for (uint32_t i = 0; i < brush.primitiveCount(); ++i) {
            if (brush.primitive(i)->sdfType < 0 || brush.primitive(i)->sdfType > 12) {
                fail("invalid primitive sdfType", i);
                return result;
            }
        }
        result.valid = true;
        result.message.clear();
        return result;
    }
};

struct Flattener {
    const CompositeBrush& brush;
    CompiledCompositeBrush compiled;
    uint32_t nextSlot = 0;

    bool fail(CompositeBrushValidation& result, const char* message, uint32_t index = 0) {
        compiled.clear();
        result.valid = false;
        result.message = message;
        result.elementIndex = index;
        return false;
    }

    bool reserve(uint32_t count, uint32_t& first, CompositeBrushValidation& result) {
        if (count == 0 || nextSlot + count > kMaxCompositeSlots)
            return fail(result, "composition instruction limit exceeded");
        first = nextSlot;
        nextSlot += count;
        return true;
    }

    // `destination` is chosen by the caller, which reserves a contiguous slot
    // window for all operands of an operation before emitting their subtrees.
    // That keeps each operand range [first, first + count) valid even when one
    // operand is a deep subtree and another is a single primitive.
    bool emit(const BrushOperand& operand, uint32_t destination, uint32_t depth,
              CompositeBrushValidation& result) {
        if (depth > kMaxCompositeDepth) return fail(result, "composition nesting limit exceeded");
        if (!validOperand(brush, operand)) return fail(result, "invalid operand reference");

        if (!operand.isOperation) {
            const CompositePrimitive* primitive = brush.primitive(operand.index);
            if (!primitive) return fail(result, "invalid primitive reference", operand.index);
            // The instruction must reference the GPU record index, not the CPU
            // arena index: one operand may be emitted several times.
            const uint32_t record = static_cast<uint32_t>(compiled.primitives.size());
            compiled.primitives.push_back(toGpu(*primitive));
            compiled.instructions.push_back(
                {static_cast<uint32_t>(CompositeOpcode::Primitive), record, 0,
                 destination, 0});
            return true;
        }

        const OperationNode* node = brush.operation(operand.index);
        if (!node) return fail(result, "invalid operation reference", operand.index);
        if (node->operands.size() > kMaxCompositeSlots)
            return fail(result, "composition instruction limit exceeded", operand.index);

        uint32_t firstSlot = 0;
        if (!reserve(static_cast<uint32_t>(node->operands.size()), firstSlot, result))
            return false;
        // Post-order: child instructions are appended before this node, so
        // their results are already in the stack when the operation executes.
        for (size_t i = 0; i < node->operands.size(); ++i) {
            if (!emit(node->operands[i], firstSlot + static_cast<uint32_t>(i),
                      depth + 1, result))
                return false;
        }

        uint32_t parameterIndex = 0;
        if (hasOperationParameter(node->type)) {
            parameterIndex = static_cast<uint32_t>(compiled.parameters.size());
            compiled.parameters.push_back(
                glm::vec4(operationScalar(*node), 0.0f, 0.0f, 0.0f));
        }
        compiled.instructions.push_back(
            {static_cast<uint32_t>(opcodeFor(node->type)), firstSlot,
             static_cast<uint32_t>(node->operands.size()), destination, parameterIndex});
        return true;
    }
};

} // namespace

CompositeBrushValidation validateCompositeBrush(const CompositeBrush& brush) {
    return Validator{brush, {}}.run();
}

CompiledCompositeBrush compileCompositeBrush(const CompositeBrush& brush) {
    CompiledCompositeBrush compiled;
    CompositeBrushValidation validation = validateCompositeBrush(brush);
    if (!validation.valid) return compiled;

    Flattener flattener{brush, std::move(compiled), 0};
    uint32_t resultSlot = 0;
    if (!flattener.reserve(1, resultSlot, validation) ||
        !flattener.emit(brush.root(), resultSlot, 0, validation))
        return {};
    flattener.compiled.resultSlot = resultSlot;
    flattener.compiled.sourceRevision = brush.revision();
    flattener.compiled.valid = true;
    return flattener.compiled;
}
