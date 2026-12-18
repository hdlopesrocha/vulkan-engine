#include "src/geometry/sdf/composition/CompositeBrushEvaluator.hpp"

#include <algorithm>
#include <cmath>

#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"

namespace {

// Conservative stand-in for a primitive that could not be constructed (e.g.
// SVG without a loader): infinitely far outside, so unions ignore it.
constexpr float kNoPrimitive = 1.0e6f;

float smoothUnion(float a, float b, float k) {
    const float kk = std::clamp(k, 0.0f, 2.0f);
    if (kk <= 1.0e-6f) return std::min(a, b);
    const float h = std::clamp(0.5f + 0.5f * (b - a) / kk, 0.0f, 1.0f);
    return glm::mix(b, a, h) - kk * h * (1.0f - h);
}

float smoothIntersection(float a, float b, float k) {
    const float kk = std::clamp(k, 0.0f, 2.0f);
    if (kk <= 1.0e-6f) return std::max(a, b);
    const float h = std::clamp(0.5f - 0.5f * (b - a) / kk, 0.0f, 1.0f);
    return glm::mix(b, a, h) + kk * h * (1.0f - h);
}

// Matches GLSL opSmoothSubtraction(cut, base, k): remove cut from base.
float smoothSubtraction(float base, float cut, float k) {
    const float kk = std::clamp(k, 0.0f, 2.0f);
    if (kk <= 1.0e-6f) return std::max(base, -cut);
    const float h = std::clamp(0.5f - 0.5f * (base + cut) / kk, 0.0f, 1.0f);
    return glm::mix(base, -cut, h) + kk * h * (1.0f - h);
}

float smoothK(const OperationNode& node) {
    if (const auto* smooth = std::get_if<SmoothOperationParameters>(&node.parameters))
        return smooth->k;
    return 0.0f;
}

float blendFactor(const OperationNode& node) {
    if (const auto* blend = std::get_if<BlendParameters>(&node.parameters))
        return blend->factor;
    return 0.0f;
}

} // namespace

CompositeBrushEvaluator::CompositeBrushEvaluator(const CompositeBrush& brush,
                                                 SvgShapeLoader loader)
    : brush_(brush) {
    if (!validateCompositeBrush(brush_)) return;
    functions_.reserve(brush_.primitiveCount());
    for (const CompositePrimitive& primitive : brush_.primitives()) {
        const Transformation model(primitive.scale, primitive.translate, primitive.rot);
        functions_.emplace_back(primitive, model, primitive.minSize, loader);
        const BrushSdfFunctionBundle& bundle = functions_.back();
        if (!bundle.valid()) continue;
        BoundingSphere sphere = bundle.function().getBoundingSphere();
        if (primitive.useEffect) sphere.radius += std::abs(primitive.effectAmplitude);
        if (sphere.radius <= 0.0f) {
            sphere.center = primitive.translate;
            sphere.radius = glm::length(primitive.scale);
        }
        if (bounds_.radius <= 0.0f) {
            bounds_ = sphere;
        } else {
            const glm::vec3 delta = sphere.center - bounds_.center;
            const float distance = glm::length(delta);
            if (distance + sphere.radius > bounds_.radius) {
                const float outer = std::max(bounds_.radius, distance + sphere.radius);
                if (distance > 1.0e-6f) {
                    bounds_.center = bounds_.center + (delta / distance) *
                                     (outer - bounds_.radius);
                }
                bounds_.radius = outer;
            }
        }
    }
    valid_ = true;
}

float CompositeBrushEvaluator::evaluateOperand(const BrushOperand& operand,
                                               const glm::vec3& p,
                                               uint32_t depth) const {
    if (depth > kMaxCompositeDepth) return kNoPrimitive;
    if (operand.isOperation) {
        const OperationNode* node = brush_.operation(operand.index);
        if (!node || node->operands.empty()) return kNoPrimitive;
        float result = evaluateOperand(node->operands.front(), p, depth + 1);
        for (size_t i = 1; i < node->operands.size(); ++i) {
            const float next = evaluateOperand(node->operands[i], p, depth + 1);
            switch (node->type) {
                case CompositeOperationType::Union:
                    result = std::min(result, next);
                    break;
                case CompositeOperationType::Intersection:
                    result = std::max(result, next);
                    break;
                case CompositeOperationType::Subtraction:
                    if (i == 1) result = std::max(result, -next);
                    break;
                case CompositeOperationType::SmoothUnion:
                    result = smoothUnion(result, next, smoothK(*node));
                    break;
                case CompositeOperationType::SmoothIntersection:
                    result = smoothIntersection(result, next, smoothK(*node));
                    break;
                case CompositeOperationType::SmoothSubtraction:
                    if (i == 1) result = smoothSubtraction(result, next, smoothK(*node));
                    break;
                case CompositeOperationType::Blend:
                    if (i == 1) {
                        const float t = std::clamp(blendFactor(*node), 0.0f, 1.0f);
                        result = glm::mix(result, next, t);
                    }
                    break;
            }
        }
        return result;
    }
    if (operand.index >= functions_.size() || !functions_[operand.index].valid())
        return kNoPrimitive;
    return functions_[operand.index].function().distance(p);
}

float CompositeBrushEvaluator::evaluate(const glm::vec3& p) const {
    if (!valid_ || !brush_.hasRoot()) return kNoPrimitive;
    return evaluateOperand(brush_.root(), p, 0);
}
