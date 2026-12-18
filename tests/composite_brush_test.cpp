// Recursive composite SDF brushes: CPU evaluation, CPU->GPU compilation,
// validation, serialization and dirty-state caching.
//
// The GPU-evaluation checks run a line-by-line CPU twin of the GLSL evaluator
// in shaders/includes/brush/CompositeBrushSdf.glsl over the compiled instruction
// buffer. The real Vulkan compute path is exercised by
// shared CompositeBrushSdf.glsl interpreter (see docs).
//
// Build/run: scripts/test_composite_brush.sh

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"
#include "src/geometry/sdf/composition/CompositeBrushEvaluator.hpp"
#include "src/geometry/sdf/composition/CompositeBrushSerializer.hpp"
#include "src/geometry/sdf/gpu_types/CompositeInstruction.hpp"

namespace {

int failures = 0;
int checks = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void near(float a, float b, float tolerance, const char* what) {
    check(std::fabs(a - b) <= tolerance, what);
}

CompositePrimitive primitive(int type, glm::vec3 center, glm::vec3 scale) {
    CompositePrimitive p;
    p.sdfType = type;
    p.translate = center;
    p.scale = scale;
    p.minSize = 4.0f;
    return p;
}

uint32_t addP(CompositeBrush& brush, int type, glm::vec3 center, glm::vec3 scale) {
    return brush.addPrimitive(primitive(type, center, scale));
}

uint32_t addOp(CompositeBrush& brush, CompositeOperationType type,
               std::initializer_list<BrushOperand> operands, float k = 0.0f) {
    OperationNode::Parameters parameters = UnionParameters{};
    if (type == CompositeOperationType::Intersection) parameters = IntersectionParameters{};
    if (type == CompositeOperationType::Subtraction) parameters = SubtractionParameters{};
    if (isSmoothOperation(type)) parameters = SmoothOperationParameters{k};
    if (type == CompositeOperationType::Blend) parameters = BlendParameters{k};
    return brush.addOperation(type, std::span<const BrushOperand>(operands.begin(), operands.size()),
                              parameters);
}

// ── CPU twin of the GLSL primitive evaluator (sphere/box/cylinder/cone) ─────
glm::vec3 rotateInv(glm::vec3 v, glm::quat q) {
    glm::vec3 qv{-q.x, -q.y, -q.z};
    return v + 2.0f * glm::cross(qv, glm::cross(qv, v) + q.w * v);
}

float sdBox(glm::vec3 p, glm::vec3 half) {
    glm::vec3 d = glm::abs(p) - half;
    return glm::length(glm::max(d, glm::vec3(0.0f))) +
           glm::min(glm::max(d.x, glm::max(d.y, d.z)), 0.0f);
}

float sdCylinder(glm::vec3 p, float r, float h) {
    glm::vec2 d(glm::length(glm::vec2(p.x, p.z)) - r, std::abs(p.y) - h);
    return std::min(std::max(d.x, d.y), 0.0f) + glm::length(glm::max(d, glm::vec2(0.0f)));
}

float sdConeUnit(glm::vec3 p) {
    const glm::vec2 q(1.0f, -1.0f);
    glm::vec2 w(glm::length(glm::vec2(p.x, p.z)), p.y);
    glm::vec2 a = w - q * glm::clamp(glm::dot(w, q) / glm::dot(q, q), 0.0f, 1.0f);
    glm::vec2 b = w - q * glm::vec2(glm::clamp(w.x / q.x, 0.0f, 1.0f), 1.0f);
    float k = q.y < 0.0f ? -1.0f : 1.0f;
    float d = std::min(glm::dot(a, a), glm::dot(b, b));
    float s = std::max(k * (w.x * q.y - w.y * q.x), k * (w.y - q.y));
    return std::sqrt(d) * (s < 0.0f ? -1.0f : 1.0f);
}

float gpuPrimitiveDistance(const CompositePrimitiveGpu& p, glm::vec3 world) {
    glm::vec3 local = rotateInv(world - glm::vec3(p.translate), glm::quat(
        p.rotation.w, p.rotation.x, p.rotation.y, p.rotation.z));
    glm::vec3 s = glm::max(glm::abs(glm::vec3(p.scale)), glm::vec3(1e-6f));
    float minS = std::min(s.x, std::min(s.y, s.z));
    glm::vec3 q = local / s;
    switch (p.flags.x) {
        case 0: return (glm::length(glm::abs(q)) - 1.0f) * minS;
        case 1: return sdBox(local, s);
        case 6: return sdConeUnit(q - glm::vec3(0.0f, 1.0f, 0.0f)) * minS;
        case 7: return sdCylinder(q, 0.5f, 1.0f) * minS;
        default: return 1.0e6f;
    }
}

float smoothUnion(float a, float b, float k) {
    float kk = glm::clamp(k, 0.0f, 2.0f);
    if (kk <= 1e-6f) return std::min(a, b);
    float h = glm::clamp(0.5f + 0.5f * (b - a) / kk, 0.0f, 1.0f);
    return glm::mix(b, a, h) - kk * h * (1.0f - h);
}

float smoothIntersection(float a, float b, float k) {
    float kk = glm::clamp(k, 0.0f, 2.0f);
    if (kk <= 1e-6f) return std::max(a, b);
    float h = glm::clamp(0.5f - 0.5f * (b - a) / kk, 0.0f, 1.0f);
    return glm::mix(b, a, h) + kk * h * (1.0f - h);
}

float smoothSubtract(float base, float cut, float k) {
    float kk = glm::clamp(k, 0.0f, 2.0f);
    if (kk <= 1e-6f) return std::max(base, -cut);
    float h = glm::clamp(0.5f - 0.5f * (base + cut) / kk, 0.0f, 1.0f);
    return glm::mix(base, -cut, h) + kk * h * (1.0f - h);
}

// Mirrors compositeBrushDistance() in the GLSL include exactly.
float interpretGpu(const CompiledCompositeBrush& program, glm::vec3 p) {
    std::vector<float> stack(256, 1.0e6f);
    for (const CompositeInstruction& ins : program.instructions) {
        if (ins.destination >= 256) continue;
        if (ins.opcode == static_cast<uint32_t>(CompositeOpcode::Primitive)) {
            if (ins.operandStart < program.primitives.size())
                stack[ins.destination] = gpuPrimitiveDistance(program.primitives[ins.operandStart], p);
            continue;
        }
        uint32_t start = std::min(ins.operandStart, 255u);
        uint32_t count = std::min(ins.operandCount, 256u - start);
        if (count < 2) {
            stack[ins.destination] = 1.0e6f;
            continue;
        }
        float k = ins.parameterIndex < program.parameters.size()
                      ? program.parameters[ins.parameterIndex].x : 0.0f;
        float result = stack[start];
        switch (static_cast<CompositeOpcode>(ins.opcode)) {
            case CompositeOpcode::Union:
                for (uint32_t i = 1; i < count; ++i) result = std::min(result, stack[start + i]);
                break;
            case CompositeOpcode::Intersection:
                for (uint32_t i = 1; i < count; ++i) result = std::max(result, stack[start + i]);
                break;
            case CompositeOpcode::Subtraction:
                // GLSL: sdfCombine(cut, base, SDF_OP_SUBTRACTION) = max(base, -cut)
                result = std::max(stack[start], -stack[start + 1]);
                break;
            case CompositeOpcode::SmoothUnion:
                for (uint32_t i = 1; i < count; ++i) result = smoothUnion(result, stack[start + i], k);
                break;
            case CompositeOpcode::SmoothIntersection:
                for (uint32_t i = 1; i < count; ++i) result = smoothIntersection(result, stack[start + i], k);
                break;
            case CompositeOpcode::SmoothSubtraction:
                result = smoothSubtract(stack[start], stack[start + 1], k);
                break;
            case CompositeOpcode::Blend:
                result = glm::mix(stack[start], stack[start + 1], glm::clamp(k, 0.0f, 1.0f));
                break;
            default: break;
        }
        stack[ins.destination] = result;
    }
    return stack[std::min(program.resultSlot, 255u)];
}

void compareCpuGpu(const CompositeBrush& brush, const char* what) {
    CompositeBrushEvaluator cpu(brush);
    CompiledCompositeBrush program = compileCompositeBrush(brush);
    check(cpu.valid() && program.valid, "evaluator and compiler accept composition");
    if (!cpu.valid() || !program.valid) return;
    float worst = 0.0f;
    for (int i = -8; i <= 8; ++i) {
        for (int j = -8; j <= 8; ++j) {
            glm::vec3 p(static_cast<float>(i) * 7.5f, static_cast<float>(j) * 6.0f, 0.0f);
            worst = std::max(worst, std::fabs(cpu.evaluate(p) - interpretGpu(program, p)));
        }
    }
    check(worst < 2.0e-4f, what);
}

} // namespace

int main() {
    // ── CPU evaluation ──────────────────────────────────────────────────────
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t b = addP(brush, 0, glm::vec3(40, 0, 0), glm::vec3(10));
        uint32_t c = addP(brush, 0, glm::vec3(0, 40, 0), glm::vec3(10));
        uint32_t op = addOp(brush, CompositeOperationType::Union,
                            {BrushOperand::primitive(a), BrushOperand::primitive(b),
                             BrushOperand::primitive(c)});
        brush.setRoot(BrushOperand::operation(op));
        CompositeBrushEvaluator evaluator(brush);
        check(evaluator.evaluate(glm::vec3(0)) < 0.0f, "union: first sphere inside");
        check(evaluator.evaluate(glm::vec3(40, 0, 0)) < 0.0f, "union: second sphere inside");
        check(evaluator.evaluate(glm::vec3(0, 40, 0)) < 0.0f, "union: third sphere inside");
        check(evaluator.evaluate(glm::vec3(15, 15, 0)) > 0.0f, "union: gap outside");
    }
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(20));
        uint32_t b = addP(brush, 1, glm::vec3(0), glm::vec3(20));
        uint32_t op = addOp(brush, CompositeOperationType::Intersection,
                            {BrushOperand::primitive(a), BrushOperand::primitive(b)});
        brush.setRoot(BrushOperand::operation(op));
        CompositeBrushEvaluator evaluator(brush);
        check(evaluator.evaluate(glm::vec3(0)) < 0.0f, "intersection: center inside both");
        check(evaluator.evaluate(glm::vec3(25, 0, 0)) > 0.0f, "intersection: outside one operand");
    }
    {
        CompositeBrush brush;
        uint32_t base = addP(brush, 0, glm::vec3(0), glm::vec3(20));
        uint32_t cut = addP(brush, 0, glm::vec3(0), glm::vec3(8));
        uint32_t op = addOp(brush, CompositeOperationType::Subtraction,
                            {BrushOperand::primitive(base), BrushOperand::primitive(cut)});
        brush.setRoot(BrushOperand::operation(op));
        CompositeBrushEvaluator evaluator(brush);
        check(evaluator.evaluate(glm::vec3(0)) > 0.0f, "subtraction: cut center removed");
        check(evaluator.evaluate(glm::vec3(15, 0, 0)) < 0.0f, "subtraction: shell remains");
    }
    {
        // SUBTRACTION of two complete UNION operations.
        CompositeBrush brush;
        uint32_t a0 = addP(brush, 0, glm::vec3(0), glm::vec3(20));
        uint32_t a1 = addP(brush, 7, glm::vec3(30, 0, 0), glm::vec3(20));
        uint32_t b0 = addP(brush, 0, glm::vec3(0), glm::vec3(8));
        uint32_t b1 = addP(brush, 1, glm::vec3(30, 0, 0), glm::vec3(8));
        uint32_t u1 = addOp(brush, CompositeOperationType::Union,
                            {BrushOperand::primitive(a0), BrushOperand::primitive(a1)});
        uint32_t u2 = addOp(brush, CompositeOperationType::Union,
                            {BrushOperand::primitive(b0), BrushOperand::primitive(b1)});
        uint32_t sub = addOp(brush, CompositeOperationType::Subtraction,
                             {BrushOperand::operation(u1), BrushOperand::operation(u2)});
        brush.setRoot(BrushOperand::operation(sub));
        CompositeBrushEvaluator evaluator(brush);
        check(evaluator.evaluate(glm::vec3(0)) > 0.0f, "composite subtraction: first cut removed");
        check(evaluator.evaluate(glm::vec3(30, 0, 0)) > 0.0f, "composite subtraction: second cut removed");
        check(evaluator.evaluate(glm::vec3(15, 0, 0)) < 0.0f, "composite subtraction: base remains");
    }
    {
        // Nested union, nested intersection, smooth ops with independent k.
        CompositeBrush brush;
        uint32_t s0 = addP(brush, 0, glm::vec3(0), glm::vec3(20));
        uint32_t s1 = addP(brush, 0, glm::vec3(6, 0, 0), glm::vec3(20));
        uint32_t c0 = addP(brush, 7, glm::vec3(40, 0, 0), glm::vec3(20));
        uint32_t c1 = addP(brush, 1, glm::vec3(40, 0, 0), glm::vec3(20));
        uint32_t innerUnion = addOp(brush, CompositeOperationType::Union,
                                    {BrushOperand::primitive(s0), BrushOperand::primitive(s1)});
        uint32_t innerIntersection = addOp(brush, CompositeOperationType::Intersection,
                                           {BrushOperand::primitive(c0), BrushOperand::primitive(c1)});
        uint32_t outer = addOp(brush, CompositeOperationType::Union,
                               {BrushOperand::operation(innerUnion),
                                BrushOperand::operation(innerIntersection)});
        brush.setRoot(BrushOperand::operation(outer));
        CompositeBrushEvaluator evaluator(brush);
        check(evaluator.evaluate(glm::vec3(0)) < 0.0f, "nested union/intersection: inside first");
        check(evaluator.evaluate(glm::vec3(40, 0, 0)) < 0.0f, "nested union/intersection: inside second");
        check(evaluator.evaluate(glm::vec3(0, 40, 0)) > 0.0f, "nested union/intersection: gap outside");
    }
    {
        // Multiple levels + independent smooth k values.
        CompositeBrush brush;
        uint32_t p0 = addP(brush, 0, glm::vec3(0), glm::vec3(20));
        uint32_t p1 = addP(brush, 0, glm::vec3(12, 0, 0), glm::vec3(20));
        uint32_t cut = addP(brush, 0, glm::vec3(6, 0, 0), glm::vec3(4));
        uint32_t smoothUnion = addOp(brush, CompositeOperationType::SmoothUnion,
                                     {BrushOperand::primitive(p0), BrushOperand::primitive(p1)}, 1.5f);
        uint32_t smoothSub = addOp(brush, CompositeOperationType::SmoothSubtraction,
                                   {BrushOperand::operation(smoothUnion),
                                    BrushOperand::primitive(cut)}, 0.4f);
        brush.setRoot(BrushOperand::operation(smoothSub));
        CompositeBrushEvaluator evaluator(brush);
        float d = evaluator.evaluate(glm::vec3(6, 0, 0));
        check(std::isfinite(d) && d > 0.0f, "mixed nesting: smooth subtraction removes the cut");
        check(brush.operation(smoothUnion)->revision != brush.operation(smoothSub)->revision ||
              brush.revision() > 0, "operation revisions tracked");
    }

    {
        // Blend is a linear mix of two shape fields with an independent factor.
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(20));
        uint32_t b = addP(brush, 1, glm::vec3(30, 0, 0), glm::vec3(20));
        uint32_t blend = addOp(brush, CompositeOperationType::Blend,
                               {BrushOperand::primitive(a), BrushOperand::primitive(b)}, 0.25f);
        brush.setRoot(BrushOperand::operation(blend));
        CompositeBrushEvaluator evaluator(brush);
        const glm::vec3 p(30, 0, 0);
        const float da = evaluator.evaluate(p);
        brush.setParameters(blend, BlendParameters{0.75f});
        const float db = evaluator.evaluate(p);
        check(std::isfinite(da) && std::isfinite(db) && std::fabs(db - da) > 1.0e-3f,
              "blend: factor changes the field");
        CompiledCompositeBrush program = compileCompositeBrush(brush);
        check(program.valid && program.parameters.size() == 1, "blend: one parameter record");
        near(program.parameters[0].x, 0.75f, 1e-6f,
             "blend: factor stored in GPU parameters");
        check(program.instructions.back().opcode ==
                  static_cast<uint32_t>(CompositeOpcode::Blend) &&
              program.instructions.back().operandCount == 2,
              "blend: opcode and two operands");
    }

    // ── Compilation ─────────────────────────────────────────────────────────
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t b = addP(brush, 1, glm::vec3(20), glm::vec3(10));
        uint32_t op = addOp(brush, CompositeOperationType::Union,
                            {BrushOperand::primitive(a), BrushOperand::primitive(b)});
        brush.setRoot(BrushOperand::operation(op));
        CompiledCompositeBrush program = compileCompositeBrush(brush);
        check(program.valid && program.instructions.size() == 3, "union: three instructions");
        check(program.instructions[0].opcode == static_cast<uint32_t>(CompositeOpcode::Primitive) &&
              program.instructions[1].opcode == static_cast<uint32_t>(CompositeOpcode::Primitive),
              "union: primitives emitted first");
        const CompositeInstruction& u = program.instructions[2];
        check(u.opcode == static_cast<uint32_t>(CompositeOpcode::Union) &&
              u.operandStart == 1 && u.operandCount == 2 && u.destination == 0,
              "union: operand range and destination");
        check(program.resultSlot == 0, "union: result slot");
    }
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t b = addP(brush, 1, glm::vec3(20), glm::vec3(10));
        uint32_t op = addOp(brush, CompositeOperationType::Subtraction,
                            {BrushOperand::primitive(a), BrushOperand::primitive(b)});
        brush.setRoot(BrushOperand::operation(op));
        CompiledCompositeBrush program = compileCompositeBrush(brush);
        check(program.valid && program.instructions.size() == 3, "subtraction: three instructions");
        check(program.instructions[2].opcode == static_cast<uint32_t>(CompositeOpcode::Subtraction) &&
              program.instructions[2].operandCount == 2, "subtraction: exactly two operands");
    }
    {
        // Post-order for nested operations (the example from the spec).
        CompositeBrush brush;
        uint32_t sph = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t box = addP(brush, 1, glm::vec3(0), glm::vec3(10));
        uint32_t cyl = addP(brush, 7, glm::vec3(0), glm::vec3(10));
        uint32_t cone = addP(brush, 6, glm::vec3(0), glm::vec3(10));
        uint32_t uni = addOp(brush, CompositeOperationType::Union,
                             {BrushOperand::primitive(sph), BrushOperand::primitive(box),
                              BrushOperand::primitive(cyl)});
        uint32_t inter = addOp(brush, CompositeOperationType::Intersection,
                               {BrushOperand::primitive(sph), BrushOperand::primitive(cone)});
        uint32_t sub = addOp(brush, CompositeOperationType::Subtraction,
                             {BrushOperand::operation(uni), BrushOperand::operation(inter)});
        brush.setRoot(BrushOperand::operation(sub));
        CompiledCompositeBrush program = compileCompositeBrush(brush);
        check(program.valid && program.instructions.size() == 8, "nested: eight instructions");
        const uint32_t ops[] = {0, 0, 0, 1, 0, 0, 2, 3};
        bool order = program.instructions.size() == 8;
        for (size_t i = 0; order && i < 8; ++i)
            order = program.instructions[i].opcode == ops[i];
        check(order, "nested: post-order opcode sequence");
        check(program.instructions[3].operandStart == 3 && program.instructions[3].operandCount == 3,
              "nested: union range");
        check(program.instructions[6].operandStart == 6 && program.instructions[6].operandCount == 2,
              "nested: intersection range");
        check(program.instructions[7].operandStart == 1 && program.instructions[7].operandCount == 2,
              "nested: subtraction references child results");
        check(program.resultSlot == 0, "nested: final result slot");
    }
    {
        // Parameter references are independent per operation.
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t b = addP(brush, 0, glm::vec3(5), glm::vec3(10));
        uint32_t c = addP(brush, 0, glm::vec3(40), glm::vec3(10));
        uint32_t u = addOp(brush, CompositeOperationType::SmoothUnion,
                           {BrushOperand::primitive(a), BrushOperand::primitive(b)}, 1.25f);
        uint32_t s = addOp(brush, CompositeOperationType::SmoothSubtraction,
                           {BrushOperand::operation(u), BrushOperand::primitive(c)}, 0.75f);
        brush.setRoot(BrushOperand::operation(s));
        CompiledCompositeBrush program = compileCompositeBrush(brush);
        check(program.valid && program.parameters.size() == 2, "smooth: two parameter records");
        near(program.parameters[0].x, 1.25f, 1e-6f, "smooth: first k");
        near(program.parameters[1].x, 0.75f, 1e-6f, "smooth: second k");
        check(program.instructions[2].parameterIndex == 0 &&
              program.instructions[4].parameterIndex == 1, "smooth: parameter references");
    }

    // ── Validation ──────────────────────────────────────────────────────────
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t op = addOp(brush, CompositeOperationType::Union, {BrushOperand::primitive(a)});
        brush.setRoot(BrushOperand::operation(op));
        check(!validateCompositeBrush(brush), "validation: union with one operand rejected");
        check(!compileCompositeBrush(brush).valid, "compiler: invalid composition rejected");
    }
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t op = addOp(brush, CompositeOperationType::Subtraction,
                            {BrushOperand::primitive(a), BrushOperand::primitive(a),
                             BrushOperand::primitive(a)});
        brush.setRoot(BrushOperand::operation(op));
        check(!validateCompositeBrush(brush), "validation: three-operand subtraction rejected");
    }
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t bad = addOp(brush, CompositeOperationType::Blend,
                             {BrushOperand::primitive(a)});
        brush.setRoot(BrushOperand::operation(bad));
        check(!validateCompositeBrush(brush), "validation: one-operand blend rejected");
    }
    {
        CompositeBrush brush;
        uint32_t op = addOp(brush, CompositeOperationType::Union,
                            {BrushOperand::primitive(99), BrushOperand::primitive(98)});
        brush.setRoot(BrushOperand::operation(op));
        check(!validateCompositeBrush(brush), "validation: invalid primitive references rejected");
    }
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t op = addOp(brush, CompositeOperationType::Union,
                            {BrushOperand::primitive(a), BrushOperand::operation(99)});
        brush.setRoot(BrushOperand::operation(op));
        check(!validateCompositeBrush(brush), "validation: invalid operation reference rejected");
    }
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t first = addOp(brush, CompositeOperationType::Union, {});
        brush.setOperand(first, 0, BrushOperand::operation(first));
        brush.appendOperand(first, BrushOperand::primitive(a));
        brush.setRoot(BrushOperand::operation(first));
        check(!validateCompositeBrush(brush), "validation: cyclic reference rejected");
        CompiledCompositeBrush program = compileCompositeBrush(brush);
        check(!program.valid, "compiler: cyclic composition rejected");
    }

    // ── Prism primitive (sdfType 12) ────────────────────────────────────────
    {
        CompositeBrush brush;
        CompositePrimitive p = primitive(12, glm::vec3(0), glm::vec3(4));
        p.prismSides = 5;
        p.prismRadius = 2.5f;
        p.prismHalfDepth = 1.25f;
        uint32_t index = brush.addPrimitive(p);
        brush.setRoot(BrushOperand::primitive(index));
        check(validateCompositeBrush(brush).valid,
              "validation: prism sdfType 12 accepted");
        CompiledCompositeBrush program = compileCompositeBrush(brush);
        check(program.valid && program.primitives.size() == 1,
              "prism: compiled primitive record");
        if (program.valid && program.primitives.size() == 1) {
            const CompositePrimitiveGpu& gpu = program.primitives[0];
            check(gpu.flags.x == 12u, "prism: GPU sdfType flag");
            near(gpu.params0.x, 5.0f, 1e-6f, "prism: sides packed in params0.x");
            near(gpu.params0.y, 2.5f, 1e-6f, "prism: radius packed in params0.y");
            near(gpu.params0.z, 1.25f, 1e-6f, "prism: half depth packed in params0.z");
            near(gpu.params0.w, 0.0f, 1e-6f, "prism: params0.w zero");
        }
        CompositeBrushEvaluator evaluator(brush);
        check(evaluator.valid(), "prism: CPU evaluator accepts primitive");
        if (evaluator.valid()) {
            const float center = evaluator.evaluate(glm::vec3(0.0f));
            const float outside = evaluator.evaluate(glm::vec3(100.0f, 0.0f, 0.0f));
            check(std::isfinite(center) && center < 0.0f,
                  "prism: center inside (negative distance)");
            check(std::isfinite(outside) && outside > 0.0f,
                  "prism: outside is positive");
        }
    }
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 13, glm::vec3(0), glm::vec3(10));
        brush.setRoot(BrushOperand::primitive(a));
        check(!validateCompositeBrush(brush), "validation: sdfType 13 rejected");
    }

    // ── Caching ─────────────────────────────────────────────────────────────
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t b = addP(brush, 0, glm::vec3(20), glm::vec3(10));
        uint32_t op = addOp(brush, CompositeOperationType::Union,
                            {BrushOperand::primitive(a), BrushOperand::primitive(b)});
        brush.setRoot(BrushOperand::operation(op));
        CompiledCompositeBrush program = compileCompositeBrush(brush);
        check(program.isUpToDateWith(brush), "cache: unchanged program is up to date");
        const uint64_t revision = program.sourceRevision;
        CompositePrimitive moved = *brush.primitive(b);
        moved.translate += glm::vec3(7.0f);
        brush.setPrimitive(b, moved);
        check(!program.isUpToDateWith(brush), "cache: primitive edit invalidates program");
        program = compileCompositeBrush(brush);
        check(program.isUpToDateWith(brush) && program.sourceRevision > revision,
              "cache: recompilation refreshes revision");
        brush.setParameters(op, SmoothOperationParameters{0.8f});
        brush.operation(op)->type = CompositeOperationType::SmoothUnion;
        check(!program.isUpToDateWith(brush), "cache: parameter edit invalidates program");
    }

    // ── Serialization ───────────────────────────────────────────────────────
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(10));
        uint32_t b = addP(brush, 8, glm::vec3(20), glm::vec3(10));
        uint32_t u = addOp(brush, CompositeOperationType::SmoothUnion,
                           {BrushOperand::primitive(a), BrushOperand::primitive(b)}, 1.1f);
        uint32_t c = addP(brush, 0, glm::vec3(20), glm::vec3(4));
        uint32_t sub = addOp(brush, CompositeOperationType::Subtraction,
                             {BrushOperand::operation(u), BrushOperand::primitive(c)});
        uint32_t d = addP(brush, 7, glm::vec3(0, 30, 0), glm::vec3(8));
        uint32_t blend = addOp(brush, CompositeOperationType::Blend,
                               {BrushOperand::operation(sub), BrushOperand::primitive(d)}, 0.3f);
        brush.setRoot(BrushOperand::operation(blend));

        std::vector<uint8_t> bytes = serializeCompositeBrush(brush);
        check(bytes.size() >= 12 &&
                  std::memcmp(bytes.data(), "CMPSDFB2", 8) == 0,
              "serialization: v2 magic");
        uint32_t version = 0;
        if (bytes.size() >= 12) std::memcpy(&version, bytes.data() + 8, sizeof(version));
        check(version == 2, "serialization: version 2");
        CompositeBrush loaded;
        check(deserializeCompositeBrush(bytes, loaded), "serialization: valid round trip");
        check(loaded.primitiveCount() == brush.primitiveCount() &&
              loaded.operationCount() == brush.operationCount(), "serialization: counts preserved");
        CompiledCompositeBrush before = compileCompositeBrush(brush);
        CompiledCompositeBrush after = compileCompositeBrush(loaded);
        check(before.valid && after.valid && before.instructions.size() == after.instructions.size(),
              "serialization: compiled program shape preserved");
        bool same = before.instructions.size() == after.instructions.size();
        for (size_t i = 0; same && i < before.instructions.size(); ++i) {
            const CompositeInstruction& x = before.instructions[i];
            const CompositeInstruction& y = after.instructions[i];
            same = x.opcode == y.opcode && x.operandStart == y.operandStart &&
                   x.operandCount == y.operandCount && x.destination == y.destination &&
                   x.parameterIndex == y.parameterIndex;
        }
        check(same, "serialization: instruction stream preserved");
        check(deserializeCompositeBrush(std::span<const uint8_t>(bytes.data(), 4), loaded) == false,
              "serialization: truncated data rejected");
        bytes[16] ^= 0xff; // corrupt primitive count
        check(!deserializeCompositeBrush(bytes, loaded), "serialization: malformed data rejected");

        CompositeBrush rejected;
        std::vector<uint8_t> trailing = serializeCompositeBrush(brush);
        trailing.push_back(0);
        check(!deserializeCompositeBrush(trailing, rejected),
              "serialization: trailing bytes rejected");
        std::vector<uint8_t> badMagic = serializeCompositeBrush(brush);
        badMagic[7] = '1';
        check(!deserializeCompositeBrush(badMagic, rejected),
              "serialization: bad magic rejected");
        std::vector<uint8_t> badVersion = serializeCompositeBrush(brush);
        const uint32_t oldVersion = 1;
        std::memcpy(badVersion.data() + 8, &oldVersion, sizeof(oldVersion));
        check(!deserializeCompositeBrush(badVersion, rejected),
              "serialization: bad version rejected");
    }
    {
        CompositeBrush brush;
        CompositePrimitive p = primitive(12, glm::vec3(1, 2, 3), glm::vec3(5));
        p.prismSides = 8;
        p.prismRadius = 3.5f;
        p.prismHalfDepth = 0.75f;
        uint32_t index = brush.addPrimitive(p);
        brush.setRoot(BrushOperand::primitive(index));
        std::vector<uint8_t> bytes = serializeCompositeBrush(brush);
        CompositeBrush loaded;
        check(deserializeCompositeBrush(bytes, loaded),
              "serialization: prism round trip succeeds");
        check(loaded.primitiveCount() == 1 && loaded.hasRoot(),
              "serialization: prism model shape preserved");
        if (loaded.primitiveCount() == 1) {
            const CompositePrimitive* q = loaded.primitive(0);
            check(q && q->sdfType == 12, "serialization: prism sdfType preserved");
            check(q && q->prismSides == 8, "serialization: prism sides preserved");
            check(q && q->prismRadius == 3.5f, "serialization: prism radius preserved");
            check(q && q->prismHalfDepth == 0.75f,
                  "serialization: prism half depth preserved");
        }
    }

    // ── CPU vs GPU-interpreter agreement ────────────────────────────────────
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(20));
        uint32_t b = addP(brush, 1, glm::vec3(8, 0, 0), glm::vec3(20));
        uint32_t c = addP(brush, 7, glm::vec3(-8, 0, 0), glm::vec3(20));
        uint32_t d = addP(brush, 6, glm::vec3(0, 8, 0), glm::vec3(20));
        uint32_t u = addOp(brush, CompositeOperationType::Union,
                           {BrushOperand::primitive(a), BrushOperand::primitive(b),
                            BrushOperand::primitive(c)});
        uint32_t i = addOp(brush, CompositeOperationType::Intersection,
                           {BrushOperand::primitive(d), BrushOperand::operation(u)});
        uint32_t cut = addP(brush, 0, glm::vec3(0), glm::vec3(5));
        uint32_t root = addOp(brush, CompositeOperationType::Subtraction,
                              {BrushOperand::operation(i), BrushOperand::primitive(cut)});
        brush.setRoot(BrushOperand::operation(root));
        compareCpuGpu(brush, "GPU mirror: mixed recursive composition agrees with CPU");
    }
    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(20));
        uint32_t b = addP(brush, 1, glm::vec3(8, 0, 0), glm::vec3(20));
        uint32_t u = addOp(brush, CompositeOperationType::SmoothUnion,
                           {BrushOperand::primitive(a), BrushOperand::primitive(b)}, 1.25f);
        uint32_t c = addP(brush, 7, glm::vec3(0, 10, 0), glm::vec3(6));
        uint32_t s = addOp(brush, CompositeOperationType::SmoothSubtraction,
                           {BrushOperand::operation(u), BrushOperand::primitive(c)}, 0.75f);
        brush.setRoot(BrushOperand::operation(s));
        compareCpuGpu(brush, "GPU mirror: smooth operations agree with CPU");
    }

    {
        CompositeBrush brush;
        uint32_t a = addP(brush, 0, glm::vec3(0), glm::vec3(20));
        uint32_t b = addP(brush, 1, glm::vec3(10, 0, 0), glm::vec3(20));
        uint32_t u = addOp(brush, CompositeOperationType::Union,
                           {BrushOperand::primitive(a), BrushOperand::primitive(b)});
        uint32_t c = addP(brush, 7, glm::vec3(-10, 0, 0), glm::vec3(14));
        uint32_t root = addOp(brush, CompositeOperationType::Blend,
                              {BrushOperand::operation(u), BrushOperand::primitive(c)}, 0.4f);
        brush.setRoot(BrushOperand::operation(root));
        compareCpuGpu(brush, "GPU mirror: blend agrees with CPU");
    }

    std::printf("composite brush test: %d checks, %d failure(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
