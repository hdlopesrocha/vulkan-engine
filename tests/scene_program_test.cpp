// CPU tests for the scene-program expression engine and JSON program runner.
//
// Covers: expression parsing/evaluation (vectors, swizzles, arrays, records,
// builtins, quaternions, bounded recursion/eval budgets, error paths), hash
// parity with the Football Stadium hashU32/hash01, user functions with
// loops/conditionals/returns/action stamps, generic shapes/composites,
// finite repetition + impostor atlas/instances, layer reset semantics,
// procedural-vs-loaded material env override, determinism, `.vkscene`
// sceneConfiguration.program integration and structured error handling.
//
// Build/run: scripts/test_scene_program.sh

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/expr/Expression.hpp"
#include "src/core/expr/ExpressionEvaluator.hpp"
#include "src/core/expr/ExpressionLimits.hpp"
#include "src/core/expr/ExpressionValue.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/math/WindFieldCpu.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/BrushMode.hpp"
#include "src/core/types/SpaceType.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/layers/LayerImpostorAtlas.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/program/SceneProgram.hpp"
#include "src/world/scenes/program/SceneProgramScene.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

void checkNear(double actual, double expected, double tolerance,
               const std::string& what) {
    ++gChecks;
    if (!std::isfinite(actual) || std::fabs(actual - expected) > tolerance) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s (got %.9g, expected %.9g)\n",
                     what.c_str(), actual, expected);
    }
}

bool contains(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

// Reference constants/algorithm copied from the former stadium generator
// (read-only parity test; no stadium loader is linked into this test).
uint32_t referenceHashU32(uint32_t x) {
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

float referenceHash01(uint32_t x) {
    return static_cast<float>(referenceHashU32(x) & 0x00ffffffu) / 16777216.0f;
}

bool evalValue(ExpressionEvaluator& evaluator, const std::string& source,
               ExpressionValue& out, std::string& error) {
    evaluator.resetBudget();
    error.clear();
    return evaluator.evaluateSource(source, out, error);
}

bool evalBool(ExpressionEvaluator& evaluator, const std::string& source,
              bool& out, std::string& error) {
    ExpressionValue value;
    if (!evalValue(evaluator, source, value, error)) return false;
    if (!value.isBool()) {
        error = "not a bool: " + value.describe();
        return false;
    }
    out = value.boolValue();
    return true;
}

bool evalNumber(ExpressionEvaluator& evaluator, const std::string& source,
                double& out, std::string& error) {
    ExpressionValue value;
    if (!evalValue(evaluator, source, value, error)) return false;
    if (!value.isNumber()) {
        error = "not a number: " + value.describe();
        return false;
    }
    out = value.numberValue();
    return true;
}

void testExpressionValuesAndBuiltins() {
    ExpressionEvaluator evaluator;
    std::string error;

    double number = 0.0;
    check(evalNumber(evaluator, "1 + 2 * 3", number, error) &&
              number == 7.0,
          "expression arithmetic precedence");
    check(evalNumber(evaluator, "(1 + 2) * 3", number, error) &&
              number == 9.0,
          "expression parentheses");
    check(evalNumber(evaluator, "-5 + +2", number, error) && number == -3.0,
          "expression unary +/-");
    check(evalNumber(evaluator, "7 / 2", number, error) && number == 3.5,
          "expression division");
    check(evalNumber(evaluator, "-5 % 3", number, error) && number == -2.0,
          "expression fmod remainder");
    check(evalNumber(evaluator, "mod(-5, 3)", number, error) && number == 1.0,
          "expression floor mod builtin");
    check(evalNumber(evaluator, "fract(2.75)", number, error) &&
              std::fabs(number - 0.75) < 1e-12,
          "expression fract");

    bool flag = false;
    check(evalBool(evaluator, "2 < 3 && !(1 == 2) ? true : false", flag, error) &&
              flag,
          "expression comparison/logical/ternary");
    check(evalBool(evaluator, "false && (1 / 0 == 0)", flag, error) && !flag,
          "expression && short-circuit");
    check(evalBool(evaluator, "true || (1 / 0 == 0)", flag, error) && flag,
          "expression || short-circuit");
    check(evalNumber(evaluator, "true ? 11 : (1 / 0)", number, error) &&
              number == 11.0,
          "expression ternary lazy branch");
    check(evalNumber(evaluator, "false ? (1 / 0) : 12", number, error) &&
              number == 12.0,
          "expression ternary false branch");
    check(evalBool(evaluator, "\"abc\" < \"abd\"", flag, error) && flag,
          "expression string comparison");
    check(evalBool(evaluator, "{a: 1, b: 2} == {b: 2, a: 1}", flag, error) &&
              flag,
          "expression record equality unordered keys");

    check(evalNumber(evaluator, "pi", number, error) &&
              std::fabs(number - glm::pi<double>()) < 1e-12,
          "expression constant pi");
    check(evalNumber(evaluator, "halfPi", number, error) &&
              std::fabs(number - glm::half_pi<double>()) < 1e-12,
          "expression constant halfPi");
    check(evalNumber(evaluator, "tau", number, error) &&
              std::fabs(number - glm::two_pi<double>()) < 1e-12,
          "expression constant tau");

    check(evalNumber(evaluator, "radians(180)", number, error) &&
              std::fabs(number - glm::pi<double>()) < 1e-12,
          "expression radians");
    check(evalNumber(evaluator, "degrees(pi / 2)", number, error) &&
              std::fabs(number - 90.0) < 1e-12,
          "expression degrees");
    check(evalNumber(evaluator, "clamp(5, 0, 3)", number, error) &&
              number == 3.0,
          "expression clamp");
    check(evalNumber(evaluator, "mix(2, 6, 0.25)", number, error) &&
              number == 3.0,
          "expression mix");
    check(evalNumber(evaluator, "lerp(2, 6, 0.5)", number, error) &&
              number == 4.0,
          "expression lerp");
    check(evalNumber(evaluator, "smoothstep(0, 1, 0.5)", number, error) &&
              std::fabs(number - 0.5) < 1e-12,
          "expression smoothstep");
    check(evalNumber(evaluator, "step(2, 1.5)", number, error) &&
              number == 0.0,
          "expression step");
    check(evalNumber(evaluator, "min(4, -2)", number, error) && number == -2.0,
          "expression min");
    check(evalNumber(evaluator, "max(4, -2)", number, error) && number == 4.0,
          "expression max");
    check(evalNumber(evaluator, "abs(-3.5)", number, error) && number == 3.5,
          "expression abs");
    check(evalNumber(evaluator, "sign(-3.5)", number, error) && number == -1.0,
          "expression sign");
    check(evalNumber(evaluator, "floor(2.9)", number, error) && number == 2.0,
          "expression floor");
    check(evalNumber(evaluator, "ceil(2.1)", number, error) && number == 3.0,
          "expression ceil");
    check(evalNumber(evaluator, "round(2.6)", number, error) && number == 3.0,
          "expression round");
    check(evalNumber(evaluator, "sqrt(9)", number, error) && number == 3.0,
          "expression sqrt");
    check(evalNumber(evaluator, "pow(2, 10)", number, error) && number == 1024.0,
          "expression pow");
    check(evalNumber(evaluator, "hypot(3, 4)", number, error) && number == 5.0,
          "expression hypot");
    check(evalNumber(evaluator, "atan2(1, 1)", number, error) &&
              std::fabs(number - glm::pi<double>() / 4.0) < 1e-12,
          "expression atan2");
    check(evalNumber(evaluator, "exp(log(5))", number, error) &&
              std::fabs(number - 5.0) < 1e-12,
          "expression exp/log");
    check(evalNumber(evaluator, "sin(pi / 2)", number, error) &&
              std::fabs(number - 1.0) < 1e-12,
          "expression sin");
    check(evalNumber(evaluator, "cos(0)", number, error) && number == 1.0,
          "expression cos");

    ExpressionValue value;
    check(evalValue(evaluator, "vec2(3, 4)", value, error) && value.isVec2(),
          "expression vec2 constructor");
    check(evalNumber(evaluator, "length(vec2(3, 4))", number, error) &&
              number == 5.0,
          "expression length");
    check(evalNumber(evaluator, "dot(vec3(1, 2, 3), vec3(4, 5, 6))", number,
                     error) &&
              number == 32.0,
          "expression dot");
    check(evalValue(evaluator, "cross(vec3(1, 0, 0), vec3(0, 1, 0))", value,
                    error) &&
              value.isVec3() && value.vec3Value() == glm::vec3(0, 0, 1),
          "expression cross");
    check(evalValue(evaluator, "normalize(vec3(0, 3, 4))", value, error) &&
              value.isVec3() &&
              glm::length(value.vec3Value() - glm::vec3(0, 0.6f, 0.8f)) < 1e-6f,
          "expression normalize");
    check(evalValue(evaluator, "vec3(1, 2, 3).zyx", value, error) &&
              value.isVec3() && value.vec3Value() == glm::vec3(3, 2, 1),
          "expression vec3 swizzle");
    check(evalValue(evaluator, "vec4(1, 2, 3, 4).xy", value, error) &&
              value.isVec2() && value.vec2Value() == glm::vec2(1, 2),
          "expression vec4 xy swizzle");
    check(evalValue(evaluator, "vec3(1, 2, 3) * 2", value, error) &&
              value.isVec3() && value.vec3Value() == glm::vec3(2, 4, 6),
          "expression vector scalar multiply");
    check(evalValue(evaluator, "vec3(1, 2, 3) + vec3(1, 1, 1)", value, error) &&
              value.isVec3() && value.vec3Value() == glm::vec3(2, 3, 4),
          "expression vector add");
    check(evalNumber(evaluator, "vec3(4, 5, 6)[1]", number, error) &&
              number == 5.0,
          "expression vector indexing");
    check(evalValue(evaluator, "vec4(vec2(1, 2))", value, error) &&
              value.isVec4() && value.vec4Value() == glm::vec4(1, 2, 0, 0),
          "expression vec4 padding constructor");
    check(evalNumber(evaluator, "clamp(vec2(-1, 5), 0, 2).y", number, error) &&
              number == 2.0,
          "expression vector clamp");

    // Arrays and records.
    check(evalNumber(evaluator, "[1, 2 + 3, 4][1]", number, error) &&
              number == 5.0,
          "expression array literal/index");
    check(evalNumber(evaluator, "len([1, 2, 3]) + len(\"abcd\")", number,
                     error) &&
              number == 7.0,
          "expression len array/string");
    check(evalValue(evaluator, "[1, 2] + [3]", value, error) &&
              value.isArray() && value.arrayItems().size() == 3 &&
              value.arrayItems()[2].numberValue() == 3.0,
          "expression array concatenation");
    check(evalValue(evaluator, "\"ab\" + \"cd\"", value, error) &&
              value.isString() && value.stringValue() == "abcd",
          "expression string concatenation");
    check(evalNumber(evaluator, "{a: 1, nested: {value: 4}}.nested.value",
                     number, error) &&
              number == 4.0,
          "expression nested record field");
    check(evalNumber(evaluator, "record(\"k\", 7).k", number, error) &&
              number == 7.0,
          "expression record() builtin");
    check(evalNumber(evaluator, "len(keys({a: 1, b: 2}))", number, error) &&
              number == 2.0,
          "expression keys");
    check(evalNumber(evaluator, "values({a: 3, b: 4})[1]", number, error) &&
              number == 4.0,
          "expression values");
    check(evalBool(evaluator, "has({a: 1}, \"a\") && !has({a: 1}, \"b\")",
                   flag, error) &&
              flag,
          "expression has");
    check(evalNumber(evaluator, "get({a: 5}, \"a\") + get({}, \"b\", 6)",
                     number, error) &&
              number == 11.0,
          "expression get with default");
    check(evalNumber(evaluator, "get([10, 20], 1)", number, error) &&
              number == 20.0,
          "expression get array");

    // Quaternion helpers.
    check(evalValue(evaluator,
                    "quatRotate(yawQuat(90), vec3(1, 0, 0))", value, error) &&
              value.isVec3() &&
              glm::length(value.vec3Value() - glm::vec3(0, 0, -1)) < 1e-5f,
          "expression yawQuat/quatRotate");
    check(evalValue(evaluator, "rotateYaw(vec3(1, 0, 0), 90)", value, error) &&
              value.isVec3() &&
              glm::length(value.vec3Value() - glm::vec3(0, 0, -1)) < 1e-5f,
          "expression rotateYaw");
    check(evalValue(evaluator, "eulerQuat(0, 0, 0)", value, error) &&
              value.isVec4() &&
              glm::length(value.vec4Value() - glm::vec4(0, 0, 0, 1)) < 1e-6f,
          "expression eulerQuat identity");

    // Hash parity (bit-exact float formula) and deterministic helpers.
    check(evalNumber(evaluator, "hash32(0x51A1D10)", number, error) &&
              number == static_cast<double>(referenceHashU32(0x51A1D10)),
          "expression hash32 matches reference hashU32");
    const uint32_t seed = 0x51A1D10u;
    bool hashParity = true;
    evaluator.pushScope();
    if (!evaluator.declare("seed", ExpressionValue::number(seed), error) ||
        !evaluator.declare("i", ExpressionValue::number(0), error)) {
        hashParity = false;
    }
    for (int i = 0; hashParity && i < 32; ++i) {
        if (!evaluator.assign("i", ExpressionValue::number(i), error) ||
            !evalNumber(evaluator, "hash01(seed + i * 17)", number, error)) {
            hashParity = false;
            break;
        }
        const float reference = referenceHash01(seed + static_cast<uint32_t>(i) * 17u);
        const float actual = static_cast<float>(number);
        if (std::memcmp(&actual, &reference, sizeof(float)) != 0) {
            hashParity = false;
            break;
        }
    }
    evaluator.popScope();
    check(hashParity, "expression hash01 matches reference hash01 bit-exactly");
    check(evalNumber(evaluator, "hash32(1) + 0.0", number, error) && number > 0.0,
          "expression hash32 deterministic non-negative");
    check(evalNumber(evaluator, "hash01(-1)", number, error) &&
              static_cast<float>(number) == referenceHash01(0xFFFFFFFFu),
          "expression hash01 negative conversion wraps to uint32");
    double hashA = 0.0;
    double hashB = 0.0;
    check(evalNumber(evaluator, "hash(0x51A1D10, 7)", hashA, error) &&
              evalNumber(evaluator, "hash(0x51A1D10, 7)", hashB, error) &&
              hashA == hashB && hashA >= 0.0,
          "expression generic hash deterministic");
    check(evalNumber(evaluator, "noise3(vec3(0.3, 0.4, 0.5))", number, error) &&
              std::isfinite(number) &&
              std::fabs(number - static_cast<double>(WindFieldCpu::perlinNoise3D(
                                      glm::vec3(0.3f, 0.4f, 0.5f)))) < 1e-12,
          "expression noise3 matches WindFieldCpu::perlinNoise3D");

    // Scope and value helpers.
    ExpressionEvaluator scoped;
    scoped.pushScope();
    check(scoped.declare("x", ExpressionValue::number(1), error),
          "evaluator declare");
    check(!scoped.declare("x", ExpressionValue::number(2), error),
          "evaluator duplicate declaration rejected");
    check(scoped.assign("x", ExpressionValue::number(3), error),
          "evaluator assign");
    scoped.pushScope();
    check(scoped.declare("x", ExpressionValue::number(4), error),
          "evaluator inner shadow declaration");
    ExpressionValue scopeValue;
    check(scoped.lookup("x", scopeValue) && scopeValue.numberValue() == 4.0,
          "evaluator inner scope shadows outer");
    scoped.popScope();
    check(scoped.lookup("x", scopeValue) && scopeValue.numberValue() == 3.0,
          "evaluator outer scope restored after pop");
    check(!scoped.assign("missing", ExpressionValue::number(1), error) &&
              contains(error, "unknown variable"),
          "evaluator assign unknown variable error");
    scoped.popScope();
}

void testExpressionErrorsAndLimits() {
    std::string error;
    Expression invalid = Expression::compile("1 +", ExpressionLimits{}, &error);
    check(!invalid.valid() && contains(error, "expression parse error"),
          "expression syntax error reports parse position");
    check(!Expression::compile("(1 + 2", ExpressionLimits{}, &error).valid(),
          "expression missing ')' rejected");
    check(!Expression::compile("x = 1", ExpressionLimits{}, &error).valid() &&
              contains(error, "assignment"),
          "expression assignment rejected with clear message");
    check(!Expression::compile("1e999", ExpressionLimits{}, &error).valid(),
          "expression overflow literal rejected");

    ExpressionLimits smallDepth;
    smallDepth.maxParseDepth = 3;
    check(!Expression::compile("((((1))))", smallDepth, &error).valid() &&
              contains(error, "nesting"),
          "expression parse depth limit");
    ExpressionLimits smallNodes;
    smallNodes.maxParseNodes = 2;
    check(!Expression::compile("1 + 2 + 3", smallNodes, &error).valid() &&
              contains(error, "node count"),
          "expression parse node limit");

    ExpressionEvaluator evaluator;
    auto expectEvalError = [&](const std::string& source,
                               const std::string& needle, const char* what) {
        ExpressionValue value;
        std::string evalError;
        const bool ok = evalValue(evaluator, source, value, evalError);
        check(!ok && contains(evalError, needle),
              std::string(what) + " (error: " + evalError + ")");
    };
    expectEvalError("missing + 1", "unknown variable 'missing'",
                    "expression unknown variable error");
    expectEvalError("noSuchFunction(1)", "unknown function 'noSuchFunction'",
                    "expression unknown function error");
    expectEvalError("min(1)", "expects 2 arguments",
                    "expression arity error");
    expectEvalError("1 / 0", "division by zero", "expression division by zero");
    expectEvalError("5 % 0", "modulo by zero", "expression modulo by zero");
    expectEvalError("sqrt(-1)", "non-finite", "expression sqrt domain error");
    expectEvalError("log(0)", "non-finite", "expression log domain error");
    expectEvalError("normalize(vec3(0, 0, 0))", "zero-length",
                    "expression normalize zero vector");
    expectEvalError("[1, 2][5]", "out of range", "expression array index range");
    expectEvalError("{a: 1}.b", "no field 'b'", "expression record field error");
    expectEvalError("1 + true", "cannot combine", "expression type error");
    expectEvalError("1 ? 2 : 3", "expects a bool",
                    "expression ternary condition type");
    expectEvalError("vec2(1, 2, 3)", "components", "expression vec2 arity");
    expectEvalError("record(\"a\")", "key/value",
                    "expression record odd args");
    expectEvalError("record(\"a\", 1, \"a\", 2)", "duplicate key",
                    "expression record duplicate key");
    expectEvalError("vec2(1, 2).z", "outside vec2",
                    "expression swizzle range");

    ExpressionLimits stepLimit;
    stepLimit.maxEvalSteps = 4;
    ExpressionEvaluator limited(stepLimit);
    ExpressionValue value;
    check(!limited.evaluateSource("1 + 2 + 3 + 4", value, error) &&
              contains(error, "step limit"),
          "expression eval step limit");
    check(!limited.evaluateSource("1 + 2 + 3 + 4", value, error) &&
              contains(error, "step limit"),
          "expression cached invalid/limit error repeated");
    limited.resetBudget();
    check(limited.evaluateSource("1 + 2", value, error),
          "expression step budget resets");

    // Directive recursion through the host call and call-depth limit.
    ExpressionLimits callLimit;
    callLimit.maxCallDepth = 4;
    ExpressionEvaluator recursive(callLimit);
    recursive.setHostCall([&](std::string_view name,
                              std::span<const ExpressionValue>,
                              ExpressionValue& result, std::string& evalError) {
        if (name == "recurse") {
            ExpressionValue nested;
            return recursive.evaluateSource("recurse()", nested, evalError);
        }
        if (name == "doubleIt") {
            result = ExpressionValue::number(2.0);
            return true;
        }
        evalError = "unknown function '" + std::string(name) + "'";
        (void)result;
        return false;
    });
    check(!recursive.evaluateSource("recurse()", value, error) &&
              contains(error, "call depth limit"),
          "expression host recursion call-depth limit");
    recursive.resetBudget();
    check(recursive.evaluateSource("doubleIt()", value, error) &&
              value.isNumber() && value.numberValue() == 2.0,
          "expression host function call");
    check(recursive.evaluateSource("call(\"doubleIt\")", value, error) &&
              value.isNumber() && value.numberValue() == 2.0,
          "expression call(\"name\") dispatch");

    // Compile cache: repeated evaluation reuses compiled AST.
    ExpressionEvaluator cached;
    check(cached.evaluateSource("[1, 2, 3][2]", value, error) &&
              value.numberValue() == 3.0,
          "expression cache first evaluation");
    ExpressionLimits tinyNodes;
    tinyNodes.maxParseNodes = 1;
    cached.resetBudget();
    // Same source already compiled under the evaluator's original limits, so
    // cached evaluation still succeeds even if a fresh compile would fail.
    check(cached.evaluateSource("[1, 2, 3][2]", value, error) &&
              value.numberValue() == 3.0,
          "expression cache reuses compiled AST");
    ExpressionEvaluator tiny(tinyNodes);
    check(!tiny.evaluateSource("[1, 2, 3][2]", value, error) &&
              contains(error, "node count"),
          "expression cache respects compile limits for new source");
}

// ── Scene program test helpers ──────────────────────────────────────────────

size_t countNodes(OctreeNode* node, OctreeAllocator& allocator) {
    if (!node) return 0;
    size_t count = 1;
    if (!node->isLeaf()) {
        OctreeNode* children[8] = {};
        node->getChildren(allocator, children);
        for (OctreeNode* child : children) count += countNodes(child, allocator);
    }
    return count;
}

void collectBrushes(OctreeNode* node, OctreeAllocator& allocator,
                    std::set<int>& out) {
    if (!node) return;
    out.insert(node->getBrush());
    if (!node->isLeaf()) {
        OctreeNode* children[8] = {};
        node->getChildren(allocator, children);
        for (OctreeNode* child : children)
            collectBrushes(child, allocator, out);
    }
}

struct ProgramRunResult {
    bool success = false;
    std::string error;
    std::vector<SpaceType> rootTypes;
    std::vector<size_t> nodeCounts;
    std::vector<size_t> updateHandlerCounts;
    std::vector<std::set<int>> brushes;
    std::vector<SceneContentBuilder::LayerImpostorBinding> bindings;
    std::vector<LayerImpostorInstance> instances;
    std::shared_ptr<const LayerImpostorAtlas> atlas;
    float impostorDistance = 0.0f;
};

std::vector<SceneContentBuilder::SceneLayerInfo> makeLayerInfo(
    const std::vector<std::string>& names) {
    std::vector<SceneContentBuilder::SceneLayerInfo> info;
    for (size_t i = 0; i < names.size(); ++i) {
        info.push_back({static_cast<Layer::Id>(i), names[i]});
    }
    return info;
}

ProgramRunResult runLoadedScene(
    SceneProgramScene& scene, const std::vector<std::string>& layerNames) {
    ProgramRunResult result;
    std::vector<SceneContentBuilder::SceneLayerInfo> info = makeLayerInfo(layerNames);
    scene.setSceneLayers(info);

    std::vector<std::unique_ptr<Octree>> trees;
    for (size_t i = 0; i < layerNames.size(); ++i) {
        trees.push_back(std::make_unique<Octree>(
            BoundingCube(glm::vec3(0.0f), 16.0f), 8.0f));
    }
    std::vector<Octree*> octrees;
    for (auto& tree : trees) octrees.push_back(tree.get());
    std::vector<size_t> updateCounts(layerNames.size(), 0);
    std::vector<Octree::OctreeNodeDataHandler> updateHandlers(layerNames.size());
    std::vector<Octree::OctreeNodeDataHandler> deleteHandlers(layerNames.size());
    for (size_t i = 0; i < layerNames.size(); ++i) {
        updateHandlers[i] = [&updateCounts, i](const OctreeNodeData&) {
            ++updateCounts[i];
        };
        deleteHandlers[i] = [](const OctreeNodeData&) {};
    }
    scene.loadScene(octrees, updateHandlers, deleteHandlers);
    result.success = scene.succeeded();
    result.error = scene.error();
    for (size_t i = 0; i < trees.size(); ++i) {
        Octree& tree = *trees[i];
        result.rootTypes.push_back(tree.root ? tree.root->getType()
                                             : SpaceType::Empty);
        result.nodeCounts.push_back(countNodes(tree.root, *tree.allocator));
        result.updateHandlerCounts.push_back(updateCounts[i]);
        std::set<int> brushes;
        collectBrushes(tree.root, *tree.allocator, brushes);
        result.brushes.push_back(std::move(brushes));
    }
    result.bindings = scene.layerImpostors();
    if (!result.bindings.empty() && result.bindings[0].impostor) {
        result.instances = result.bindings[0].impostor->instances;
        result.atlas = result.bindings[0].impostor->atlasData;
        result.impostorDistance = result.bindings[0].impostor->impostorDistance;
    }
    return result;
}

ProgramRunResult runProgram(const std::string& json,
                            const std::vector<std::string>& layerNames = {
                                "Opaque", "Transparent", "Water", "Seats"}) {
    SceneProgramScene scene;
    std::string parseError;
    if (!scene.setProgramJson(json, &parseError)) {
        ProgramRunResult result;
        result.error = parseError.empty() ? scene.error() : parseError;
        return result;
    }
    return runLoadedScene(scene, layerNames);
}

std::string makeMinimalProgram(const std::string& steps,
                               const std::string& limits = "{}",
                               const std::string& functions = "{}",
                               const std::string& impostors = "{}",
                               const std::string& brushes = "{}") {
    return std::string(R"JSON({
        "root": {"min": [-8, -8, -8], "length": 16},
        "defaults": {
            "layer": "Opaque",
            "detailBuckets": [{"minSize": 4.0}],
            "thicknessBuckets": [{"min": 0.0, "minSize": 4.0}]
        },
        "limits": )JSON") +
           limits + R"JSON(,
        "materials": {"wall": {"base": 12, "hsv": [0.0, 0.4, 0.5]}},
        "brushes": )JSON" + brushes + R"JSON(,
        "functions": )JSON" + functions + R"JSON(,
        "impostors": )JSON" + impostors + R"JSON(,
        "steps": )JSON" + steps + "}";
}

void expectParseFailure(const std::string& json, const std::string& needle,
                        const char* what) {
    std::string error;
    SceneProgram program = SceneProgram::parseJson(json, &error);
    check(!program.valid() && contains(error, needle),
          std::string(what) + " (error: " + error + ")");
}

void expectLoadFailure(const std::string& json, const std::string& needle,
                       const char* what,
                       const std::vector<std::string>& layers = {
                           "Opaque", "Transparent", "Water", "Seats"}) {
    ProgramRunResult result = runProgram(json, layers);
    check(!result.success && contains(result.error, needle) &&
              result.bindings.empty(),
          std::string(what) + " (error: " + result.error + ")");
}

const char* kMainProgram = R"JSON({
  "root": {"min": [-10, -10, -10], "length": 20},
  "defaults": {
    "layer": "Opaque",
    "simplifier": 0.05,
    "painterScale": 0.25,
    "sdfBias": 0.25,
    "detailBuckets": [{"max": 2.0, "minSize": 2.0}, {"minSize": 4.0}],
    "thicknessBuckets": [{"min": 0.0, "minSize": 2.0}]
  },
  "limits": {"maxLoopIterations": 100, "maxStamps": 50, "maxInstances": 100},
  "constants": {
    "seed": 0x51A1D10,
    "spacing": 1.25,
    "meta": {"rows": 2, "label": "seats"},
    "tintSample": [0.2, 0.4, 0.6]
  },
  "materials": {
    "wall": {"base": 12, "procedural": true, "hsv": [0.0, 0.4, 0.5]},
    "seatMat": {
      "base": 41, "procedural": true, "hsv": [0.0, 0.8, 0.5],
      "impostorTint": [0.74, 0.08, 0.09]
    }
  },
  "brushes": {
    "seat": {
      "useComposite": true,
      "composite": {
        "primitives": [
          {"sdfType": 1, "materialIndex": 0, "scale": [0.25, 0.2, 0.25],
           "translate": [0, 0.2, 0], "rot": [1, 0, 0, 0], "minSize": 0.02},
          {"sdfType": 1, "materialIndex": 0, "scale": [0.25, 0.3, 0.2],
           "translate": [0, 0.7, -0.2], "rot": [1, 0, 0, 0], "minSize": 0.02}
        ],
        "operations": [
          {"type": 0, "operands": [
            {"index": 0, "isOperation": false},
            {"index": 1, "isOperation": false}
          ]}
        ],
        "root": {"index": 0, "isOperation": true}
      }
    }
  },
  "functions": {
    "halfIt": {"params": ["x"], "expr": "x * 0.5"},
    "computeValue": {
      "params": ["n"],
      "steps": [
        {"op": "let", "name": "total", "value": 0},
        {"op": "let", "vars": {"seen": 0}},
        {"op": "for", "var": "i", "from": 0, "to": "n", "step": 1, "body": [
          {"op": "if", "cond": "i == 1", "then": [{"op": "continue"}]},
          {"op": "if", "cond": "i >= 4", "then": [{"op": "break"}]},
          {"op": "set", "name": "total", "expr": "total + i"},
          {"op": "set", "name": "seen", "expr": "seen + 1"}
        ]},
        {"op": "return", "expr": "total * 100 + seen"}
      ]
    },
    "emitPost": {
      "params": ["i", "x", "y"],
      "steps": [
        {"op": "stamp",
         "shape": {"type": "box",
                   "center": "vec3(x + i * 1.5, y, 2.5)",
                   "half": [0.6, 0.6, 0.6]},
         "material": "wall",
         "minSize": "resolvedDetail(0.5)",
         "label": "post"}
      ]
    }
  },
  "steps": [
    {"op": "let", "name": "computed", "expr": "computeValue(5)"},
    {"op": "let", "name": "base", "expr": "computed - 503"},
    {"op": "stamp",
     "shape": {"type": "sphere", "center": "vec3(base, 0, 0)", "radius": 2},
     "material": "wall", "tile": 1.0,
     "minSize": "resolvedDetail(0.5)", "label": "origin-sphere"},
    {"op": "stamp",
     "shape": {"type": "multiUnion", "shapes": [
       {"type": "box", "center": [4, 0, 0], "half": [1, 1, 1]},
       {"sphere": {"center": [4, 2, 0], "radius": 1}}
     ]},
     "material": "wall", "minSize": 2.0},
    {"op": "stamp",
     "shape": {"type": "composite", "brush": "seat",
               "position": [2, 0, -2], "rotation": [0, 90, 0], "scale": 1.5},
     "material": "wall", "tile": 0.5,
     "minSize": "min(resolvedDetail(0.5), thicknessDetail(0.5))",
     "label": "placed-seat"},
    {"op": "for", "var": "i", "from": 0, "to": 2, "step": 1, "body": [
      {"op": "call", "name": "emitPost", "args": ["i", 0, 3.5]}
    ]},
    {"op": "if", "cond": "base == 0 && halfIt(4) == 2", "then": [
      {"op": "stamp",
       "shape": {"capsule": {"a": [-4, -1, 0], "b": [-2, -1, 0],
                             "radius": 0.8}},
       "material": "wall", "minSize": 2.0, "label": "capsule"}
    ]},
    {"op": "repeat",
     "layer": "Seats",
     "shape": {"type": "composite", "brush": "seat"},
     "count": "meta.rows * 2",
     "spacing": ["spacing", 1.0, 1.0],
     "transform": {"translate": [0, 2, -5], "yawRad": 1.57079632679,
                   "scale": 1.0},
     "material": "seatMat",
     "tile": 1.0, "minSize": 2.0, "label": "seat-row",
     "impostor": {"definition": "seat", "normal": [0, 1, 0],
                  "scale": 1.0, "sway": 0.0}},
    {"op": "emitInstances",
     "count": [1, 1, 2],
     "spacing": [1, 1, 2],
     "origin": [0, 0, 0],
     "transform": {"translate": [-6, 0, 0], "yaw": 0},
     "material": "seatMat",
     "impostor": {"definition": "seat", "tint": [0.2, 0.3, 0.4],
                  "sway": 1.0}}
  ],
  "impostors": {
    "seat": {
      "layer": "Seats",
      "model": {"type": "composite", "brush": "seat"},
      "boundsMin": [-0.5, 0, -0.5],
      "boundsMax": [0.5, 1.2, 0.5],
      "linearAlbedo": [0.8, 0.8, 0.8],
      "seed": 123,
      "maxSteps": 16,
      "surfaceEpsilon": 0.01,
      "tileResolution": 16,
      "handoffDistance": 15.0
    }
  },
  "graphicsPolicy": {
    "toneMapping": "aces",
    "exposure": 1.1,
    "proceduralMaterialBases": [3, 41, 12]
  }
})JSON";

const char* kLogicProgram = R"JSON({
  "root": {"min": [-8, -8, -8], "length": 16},
  "defaults": {
    "layer": "Opaque",
    "detailBuckets": [{"minSize": 4.0}],
    "thicknessBuckets": [{"min": 0.0, "minSize": 4.0}]
  },
  "constants": {"meta": {"rows": 2, "label": "seats"}},
  "materials": {"wall": {"base": 12, "hsv": [0.0, 0.4, 0.5]}},
  "functions": {
    "doubleVal": {"params": ["x"], "expr": "x * 2"},
    "makeRecord": {"params": ["a"],
      "expr": "{sum: a + 1, items: [a, a * 2], v: vec3(a, 2, 3)}"},
    "computeValue": {
      "params": ["n"],
      "steps": [
        {"op": "let", "name": "total", "value": 0},
        {"op": "let", "vars": {"seen": 0}},
        {"op": "for", "var": "i", "from": 0, "to": "n", "step": 1, "body": [
          {"op": "if", "cond": "i == 1", "then": [{"op": "continue"}]},
          {"op": "if", "cond": "i >= 4", "then": [{"op": "break"}]},
          {"op": "set", "name": "total", "expr": "total + i"},
          {"op": "set", "name": "seen", "expr": "seen + 1"}
        ]},
        {"op": "return", "expr": "total * 100 + seen"}
      ]
    },
    "buildInfo": {
      "params": ["n"],
      "steps": [
        {"op": "let", "vars": {
          "v": {"expr": "n + 1"},
          "arr": {"value": [1, 2]}
        }},
        {"op": "return", "expr": "{ok: true, n: v, arr: arr}"}
      ]
    }
  },
  "steps": [
    {"op": "let", "name": "computed", "expr": "computeValue(5)"},
    {"op": "if",
     "cond": "computed == 503 && meta.rows + 1 == 3 && meta.label == \"seats\" && doubleVal(call(\"doubleVal\", 3)) == 12.0 && makeRecord(2).sum == 3 && makeRecord(2).items[1] == 4 && makeRecord(2).v.z == 3 && buildInfo(2).n == 3 && buildInfo(2).arr[1] == 2",
     "then": [
       {"op": "stamp",
        "shape": {"type": "sphere", "center": [0, 0, 0], "radius": 3},
        "material": "wall", "minSize": 4.0}
     ]}
  ]
})JSON";

const char* kAllShapesProgram = R"JSON({
  "root": {"min": [-8, -8, -8], "length": 16},
  "defaults": {
    "layer": "Opaque",
    "detailBuckets": [{"minSize": 4.0}],
    "thicknessBuckets": [{"min": 0.0, "minSize": 4.0}]
  },
  "materials": {"wall": {"base": 12, "hsv": [0.0, 0.4, 0.5]}},
  "steps": [
    {"op": "stamp", "shape": {"torus": {"center": [0, 0, 0], "radii": [1.5, 0.4]}},
     "material": "wall", "minSize": 4.0},
    {"op": "stamp", "shape": {"cylinder": {"center": [0, 0, 0], "radius": 1.0, "height": 2.0}},
     "material": "wall", "minSize": 4.0},
    {"op": "stamp", "shape": {"taperedCapsule": {"a": [-1, -1, 0], "b": [1, 1, 0], "r1": 0.5, "r2": 0.2}},
     "material": "wall", "minSize": 4.0},
    {"op": "stamp", "shape": {"roundedBox": {"center": [0, 0, 0], "half": [1, 1, 1], "radius": 0.2}},
     "material": "wall", "minSize": 4.0},
    {"op": "stamp", "shape": {"stadiumBowl": {"outerHalfExtents": [3, 2], "outerCornerRadius": 0.5, "innerHalfExtents": [2, 1], "innerCornerRadius": 0.3, "halfHeight": 0.5}},
     "material": "wall", "minSize": 4.0},
    {"op": "stamp", "shape": {"terracedStand": {"innerHalfExtents": [2, 1], "innerCornerRadius": 0.2, "rowCount": 3, "treadDepth": 0.5, "rowHeight": 0.4, "baseHeight": 0.1}},
     "material": "wall", "minSize": 4.0},
    {"op": "stamp", "shape": {"stadiumRoof": {"outerHalfExtents": [3, 2], "outerCornerRadius": 0.5, "innerHalfExtents": [1, 1], "innerCornerRadius": 0.2, "halfThickness": 0.3}},
     "material": "wall", "minSize": 4.0},
    {"op": "stamp", "shape": {"goalNet": {"halfExtents": [1.5, 0.8, 0.5], "cordRadius": 0.05, "cellSize": 0.3}},
     "material": "wall", "minSize": 4.0},
    {"op": "stamp", "shape": {"finiteRepeat": {
        "shape": {"box": {"center": [0, 0, 0], "half": [0.5, 0.5, 0.5]}},
        "counts": [2, 1, 1], "spacing": [2, 1, 1], "origin": [-1, 0, 0],
        "transform": {"translate": [0, 0, 0], "yaw": 0}}},
     "material": "wall", "minSize": 4.0},
    {"op": "stamp", "shape": {"type": "sphere",
      "center": "vec3(resolvedDetail(0.5), 0, 0)", "radius": 7},
     "material": "wall", "tile": 0.5, "minSize": "thicknessDetail(0.5)"},
    {"op": "stamp", "shape": {"text": {"text": "A",
        "fontPath": "assets/fonts/Rajdhani-SemiBold.ttf",
        "heightMeters": 2.0, "widthMeters": 1.5, "depthMeters": 0.2,
        "position": [0, 0, 3], "rotation": [0, 0, 0]}},
     "material": "wall", "minSize": 4.0}
  ]
})JSON";

void testProgramMain(const ProgramRunResult& first) {
    check(first.success, "main program loads: " + first.error);
    if (!first.success) return;
    check(first.rootTypes.size() == 4 &&
              first.rootTypes[0] == SpaceType::Surface &&
              first.nodeCounts[0] > 10,
          "main program stamps Opaque geometry");
    check(first.rootTypes[1] == SpaceType::Empty &&
              first.nodeCounts[1] <= 1,
          "unused Transparent layer cleared to empty root");
    check(first.rootTypes[2] == SpaceType::Empty &&
              first.nodeCounts[2] <= 1,
          "unused Water layer cleared to empty root");
    check(first.brushes[1].count(DISCARD_BRUSH_INDEX) == 1 &&
              first.brushes[2].count(DISCARD_BRUSH_INDEX) == 1,
          "unused layers carry DISCARD_BRUSH_INDEX");
    check(first.rootTypes[3] == SpaceType::Surface &&
              first.nodeCounts[3] > 1,
          "Seats layer receives finite-repetition SDF stamp");
    check(first.updateHandlerCounts[0] > 0,
          "per-layer update handler receives octree updates");
    check(first.bindings.size() == 1 &&
              first.bindings[0].layerIndex == 3 &&
              first.bindings[0].impostor != nullptr,
          "impostor binding attached to positional Seats layer index 3");
    check(first.instances.size() == 6,
          "repeat + emitInstances produce 6 impostor instances");
    check(first.impostorDistance == 15.0f,
          "impostor hand-off distance comes from definition");
    check(first.atlas != nullptr, "impostor atlas baked");
    if (first.atlas) {
        check(first.atlas->atlas.size() ==
                  static_cast<size_t>(LayerImpostor::kAtlasWidth) *
                      LayerImpostor::kAtlasHeight * 4u,
              "impostor atlas colour base level size");
        check(first.atlas->normalAtlas.size() ==
                  static_cast<size_t>(LayerImpostor::kNormalAtlasBytes),
              "impostor atlas normal/shading size");
        check(first.atlas->mips.size() == LayerImpostor::kMipLevels - 1u,
              "impostor atlas mip chain complete");
        checkNear(first.atlas->canonicalHeight, 1.2, 1e-4,
                  "impostor canonical height");
        checkNear(first.atlas->canonicalWidth, 1.0, 1e-4,
                  "impostor canonical width");
    }
    if (first.instances.size() == 6) {
        const float yaw = 1.57079632679f;
        const glm::quat rotation =
            glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
        const float spacing = 1.25f;
        const float firstX = -0.5f * 3.0f * spacing;
        bool positionsOk = true;
        bool fieldsOk = true;
        for (int i = 0; i < 4; ++i) {
            const glm::vec3 expected =
                glm::vec3(0, 2, -5) +
                rotation * glm::vec3(firstX + static_cast<float>(i) * spacing, 0, 0);
            const LayerImpostorInstance& inst = first.instances[static_cast<size_t>(i)];
            if (glm::length(inst.position - expected) > 1e-4f) positionsOk = false;
            if (glm::length(inst.tint - glm::vec3(0.74f, 0.08f, 0.09f)) > 1e-5f ||
                std::fabs(inst.yaw - yaw) > 1e-5f ||
                inst.scale != 1.0f || inst.sway != 0.0f ||
                inst.normal != glm::vec3(0, 1, 0)) {
                fieldsOk = false;
            }
        }
        check(positionsOk, "repeat instance positions match SeatEmitter frame math");
        check(fieldsOk,
              "repeat instances inherit yaw/normal/scale/sway and material tint");
        const LayerImpostorInstance& a = first.instances[4];
        const LayerImpostorInstance& b = first.instances[5];
        check(glm::length(a.position - glm::vec3(-6, 0, 0)) < 1e-5f &&
                  glm::length(b.position - glm::vec3(-6, 0, 2)) < 1e-5f &&
                  a.sway == 1.0f && b.sway == 1.0f &&
                  a.tint == glm::vec3(0.2f, 0.3f, 0.4f) &&
                  b.tint == glm::vec3(0.2f, 0.3f, 0.4f),
              "emitInstances emits explicit 3D lattice instances with tint/sway overrides");
    }

    // Callback/program accessors.
    SceneProgramScene scene;
    std::string parseError;
    check(scene.setProgramJson(kMainProgram, &parseError),
          "main program reparses for accessor checks");
    check(scene.graphicsPolicy() != nullptr &&
              scene.graphicsPolicyValue().isRecord(),
          "graphicsPolicy accessor returns record");
    const ExpressionValue policy = scene.graphicsPolicyValue();
    const ExpressionValue* exposure = policy.findField("exposure");
    check(exposure && exposure->isNumber() &&
              std::fabs(exposure->numberValue() - 1.1) < 1e-9,
          "graphicsPolicyValue exposes authored fields");
    const std::vector<int> bases = scene.proceduralMaterialBases();
    check(bases.size() == 3 && bases[0] == 3 && bases[1] == 41 && bases[2] == 12,
          "proceduralMaterialBases reads graphicsPolicy list");
    glm::vec3 hsv(0.0f);
    check(scene.materialBaseHsv(41, hsv) &&
              glm::length(hsv - glm::vec3(0.0f, 0.8f, 0.5f)) < 1e-6f,
          "materialBaseHsv resolves program material");
    check(!scene.materialBaseHsv(999, hsv),
          "materialBaseHsv rejects unknown base");

    // Deterministic regeneration.
    const ProgramRunResult second = runProgram(kMainProgram);
    check(second.success, "second main program load succeeds");
    if (second.success) {
        check(second.nodeCounts == first.nodeCounts,
              "second load has identical octree node counts");
        check(second.instances.size() == first.instances.size(),
              "second load has identical instance count");
        bool sameInstances = second.instances.size() == first.instances.size();
        if (sameInstances) {
            for (size_t i = 0; i < first.instances.size(); ++i) {
                const LayerImpostorInstance& a = first.instances[i];
                const LayerImpostorInstance& b = second.instances[i];
                if (std::memcmp(&a.position, &b.position, sizeof(a.position)) != 0 ||
                    std::memcmp(&a.tint, &b.tint, sizeof(a.tint)) != 0 ||
                    a.yaw != b.yaw || a.scale != b.scale || a.sway != b.sway ||
                    a.normal != b.normal) {
                    sameInstances = false;
                    break;
                }
            }
        }
        check(sameInstances, "second load reproduces deterministic impostor instances");
        check(second.atlas && first.atlas &&
                  second.atlas->normalAtlas == first.atlas->normalAtlas &&
                  second.atlas->atlas == first.atlas->atlas,
              "second load bakes an identical impostor atlas");
    }
}

void testLogicProgramAndDocument() {
    ProgramRunResult result = runProgram(kLogicProgram);
    check(result.success, "logic program loads: " + result.error);
    if (result.success) {
        check(result.rootTypes.size() >= 1 &&
                  result.rootTypes[0] == SpaceType::Surface &&
                  result.nodeCounts[0] > 1,
              "function loops/conditionals/records/vectors evaluate and drive stamping");
    }

    // .vkscene sceneConfiguration.program integration.
    geojson::Value config;
    std::string parseError;
    const std::string wrapped =
        std::string("{\"program\":") + kLogicProgram + "}";
    check(geojson::parse(wrapped, config, parseError),
          "sceneConfiguration wrapper parses: " + parseError);
    SceneDocument document;
    document.sceneConfiguration = config;
    auto docRef = std::make_shared<SceneDocument>(document);
    SceneProgramScene scene;
    scene.setSceneDocument(docRef);
    ProgramRunResult docResult =
        runLoadedScene(scene, {"Opaque", "Transparent", "Water", "Seats"});
    check(docResult.success &&
              docResult.rootTypes[0] == SpaceType::Surface,
          "SceneProgramScene reads sceneConfiguration.program from SceneDocument: " +
              docResult.error);

    SceneDocument emptyDoc;
    auto emptyRef = std::make_shared<SceneDocument>(emptyDoc);
    SceneProgramScene missing;
    missing.setSceneDocument(emptyRef);
    ProgramRunResult missingResult =
        runLoadedScene(missing, {"Opaque", "Transparent", "Water", "Seats"});
    check(!missingResult.success &&
              contains(missingResult.error, "sceneConfiguration.program"),
          "SceneDocument without program fails clearly");
}

void testAllShapes() {
    ProgramRunResult result = runProgram(kAllShapesProgram);
    check(result.success, "all shape paths load: " + result.error);
    if (result.success) {
        check(result.rootTypes.size() >= 1 &&
                  result.rootTypes[0] == SpaceType::Surface &&
                  result.nodeCounts[0] > 1,
              "all shape program stamps geometry");
    }
}

void testLoadedMaterialsEnvironment() {
    const std::string program = makeMinimalProgram(R"JSON([
      {"op": "stamp",
       "shape": {"type": "box", "center": [0, 0, 0], "half": [3, 2, 3]},
       "material": "wall", "minSize": 4.0}
    ])JSON");
    const ProgramRunResult procedural = runProgram(program);
    check(procedural.success, "single-box program loads (procedural): " +
                                  procedural.error);
    if (procedural.success) {
        const int expected = makeProceduralBrush(12);
        bool foundExpected = false;
        bool foundLoaded = false;
        for (int brush : procedural.brushes[0]) {
            if (brush == expected) foundExpected = true;
            if (brush == 12) foundLoaded = true;
        }
        check(foundExpected && !foundLoaded,
              "material uses procedural brush index by default");
    }

    setenv("VULKAN_SCENE_LOADED_MATERIALS", "1", 1);
    const ProgramRunResult loaded = runProgram(program);
    unsetenv("VULKAN_SCENE_LOADED_MATERIALS");
    check(loaded.success, "single-box program loads (loaded env): " + loaded.error);
    if (loaded.success) {
        bool foundLoaded = false;
        bool foundProcedural = false;
        for (int brush : loaded.brushes[0]) {
            if (brush == 12) foundLoaded = true;
            if (brush == makeProceduralBrush(12)) foundProcedural = true;
        }
        check(foundLoaded && !foundProcedural,
              "VULKAN_SCENE_LOADED_MATERIALS forces loaded brush indices");
    }
}

void testProgramErrors() {
    // Parse-time structural/static errors.
    expectParseFailure("{", "JSON parse error", "malformed program JSON");
    expectParseFailure("[]", "must be an object", "non-object program");
    expectParseFailure("{\"root\":{\"min\":[0,0,0],\"length\":0}}",
                       "root.length", "root length must be positive");
    expectParseFailure(
        "{\"root\":{\"min\":[0,0,0],\"length\":8},\"steps\":[{\"op\":\"stamp\","
        "\"shape\":{\"type\":\"unknownShape\"},\"material\":\"m\"}],"
        "\"materials\":{\"m\":{\"base\":1,\"hsv\":[0,0.5,0.5]}}}",
        "unknown shape type", "unknown shape type rejected at parse");
    expectParseFailure(
        "{\"root\":{\"min\":[0,0,0],\"length\":8},\"steps\":[{\"op\":\"stamp\","
        "\"shape\":{\"type\":\"composite\",\"brush\":\"missing\"},"
        "\"material\":\"m\"}],\"materials\":{\"m\":{\"base\":1,\"hsv\":[0,0.5,0.5]}}}",
        "unknown brush", "unknown composite brush rejected at parse");
    expectParseFailure(
        "{\"root\":{\"min\":[0,0,0],\"length\":8},\"steps\":[{\"op\":\"stamp\","
        "\"shape\":{\"type\":\"sphere\",\"radius\":1},"
        "\"material\":\"missing\"}],\"materials\":{\"m\":{\"base\":1,\"hsv\":[0,0.5,0.5]}}}",
        "unknown material", "unknown material rejected at parse");
    expectParseFailure(
        "{\"root\":{\"min\":[0,0,0],\"length\":8},\"steps\":[{\"op\":\"call\","
        "\"name\":\"missing\"}]}",
        "unknown function", "unknown statement call rejected at parse");
    expectParseFailure(
        "{\"root\":{\"min\":[0,0,0],\"length\":8},\"functions\":{"
        "\"bad\":{\"params\":[\"x\"],\"expr\":\"x + \"}},\"steps\":[]}",
        "expression parse error", "function expression syntax error at parse");
    expectParseFailure(
        "{\"root\":{\"min\":[0,0,0],\"length\":8},\"limits\":{\"maxStamps\":-1},\"steps\":[]}",
        "non-negative", "negative program limit rejected");
    expectParseFailure(
        "{\"root\":{\"min\":[0,0,0],\"length\":8},\"materials\":{"
        "\"m\":{\"base\":1,\"hsv\":[0,0.5,0.5]}},\"steps\":[{\"op\":\"stamp\","
        "\"shape\":{\"type\":\"box\",\"center\":[0,0,0],"
        "\"half\":[1,1,\"1 + \"]},\"material\":\"m\"}]}",
        "expression parse error", "shape field expression syntax error at parse");
    expectParseFailure(
        "{\"root\":{\"min\":[0,0,0],\"length\":8},\"materials\":{"
        "\"m\":{\"base\":1,\"hsv\":[0,0.5,0.5]},\"m\":{\"base\":2,\"hsv\":[0,0.5,0.5]}},\"steps\":[]}",
        "duplicate key", "duplicate material key rejected");
    expectParseFailure(
        "{\"root\":{\"min\":[0,0,0],\"length\":8},\"defaults\":{"
        "\"layer\":\"Opaque\"},\"steps\":[{\"op\":\"repeat\",\"layer\":\"Opaque\","
        "\"shape\":{\"type\":\"box\",\"half\":[1,1,1]},\"count\":1,"
        "\"spacing\":[1,1,1],\"material\":\"m\","
        "\"impostor\":{\"definition\":\"i\"}}],"
        "\"materials\":{\"m\":{\"base\":1,\"hsv\":[0,0.5,0.5]}},"
        "\"impostors\":{\"i\":{\"layer\":\"Seats\",\"model\":{\"type\":\"box\",\"half\":[1,1,1]},"
        "\"boundsMin\":[-1,-1,-1],\"boundsMax\":[1,1,1]}}}",
        "does not match impostor definition layer",
        "repeat/impostor layer mismatch rejected at parse");

    // Runtime expression errors and caps.
    expectLoadFailure(
        makeMinimalProgram(R"JSON([
          {"op": "stamp",
           "shape": {"type": "sphere", "center": "vec3(nope, 0, 0)", "radius": 1},
           "material": "wall", "minSize": 4.0}
        ])JSON"),
        "unknown variable 'nope'", "runtime unknown variable error");

    expectLoadFailure(
        makeMinimalProgram(R"JSON([
          {"op": "stamp",
           "shape": {"type": "sphere", "center": "vec3(missingFn(1), 0, 0)", "radius": 1},
           "material": "wall", "minSize": 4.0}
        ])JSON"),
        "unknown function 'missingFn'", "runtime unknown function error");

    expectLoadFailure(
        makeMinimalProgram(R"JSON([
          {"op": "stamp",
           "shape": {"type": "sphere", "center": [0, 0, 0], "radius": "1 / 0"},
           "material": "wall", "minSize": 4.0}
        ])JSON"),
        "division by zero", "runtime division by zero error");

    expectLoadFailure(
        makeMinimalProgram(R"JSON([
          {"op": "stamp",
           "shape": {"type": "sphere", "center": [0, 0, 0], "radius": "sqrt(-1)"},
           "material": "wall", "minSize": 4.0}
        ])JSON"),
        "non-finite", "runtime non-finite expression result error");

    expectLoadFailure(
        makeMinimalProgram(R"JSON([
          {"op": "stamp",
           "shape": {"type": "sphere", "center": [0, 0, 0], "radius": 1},
           "material": "wall", "minSize": 4.0, "layer": "Missing"}
        ])JSON"),
        "unknown layer 'Missing'", "missing layer error");

    expectLoadFailure(
        makeMinimalProgram(R"JSON([
          {"op": "for", "var": "i", "from": 0, "to": 10, "body": []}
        ])JSON",
                           R"JSON({"maxLoopIterations": 5})JSON"),
        "loop iteration limit exceeded", "loop iteration cap error");

    expectLoadFailure(
        makeMinimalProgram(R"JSON([
          {"op": "stamp",
           "shape": {"type": "sphere", "center": [-2, 0, 0], "radius": 1},
           "material": "wall", "minSize": 4.0},
          {"op": "stamp",
           "shape": {"type": "sphere", "center": [2, 0, 0], "radius": 1},
           "material": "wall", "minSize": 4.0}
        ])JSON",
                           R"JSON({"maxStamps": 1})JSON"),
        "stamp limit exceeded", "stamp cap error");

    expectLoadFailure(
        makeMinimalProgram(R"JSON([
          {"op": "stamp",
           "shape": {"type": "finiteRepeat",
                     "shape": {"type": "box", "half": [1, 1, 1]},
                     "counts": [3, 1, 1], "spacing": [2, 1, 1]},
           "material": "wall", "minSize": 4.0}
        ])JSON",
                           R"JSON({"maxInstances": 2})JSON"),
        "exceeds limit", "finiteRepeat instance cap error");

    // Emit-instances cap with a minimal impostor definition.
    const std::string tinyBrushes = R"JSON({
      "b": {"useComposite": true, "composite": {
        "primitives": [{"sdfType": 0, "scale": [0.5, 0.5, 0.5],
                        "translate": [0, 0, 0], "rot": [1, 0, 0, 0]}],
        "operations": [], "root": {"index": 0, "isOperation": false}}}
    })JSON";
    const std::string tinyImpostors = R"JSON({
      "i": {"layer": "Seats", "model": {"type": "composite", "brush": "b"},
            "boundsMin": [-0.5, -0.5, -0.5], "boundsMax": [0.5, 0.5, 0.5],
            "linearAlbedo": [0.8, 0.8, 0.8], "seed": 1, "maxSteps": 4,
            "surfaceEpsilon": 0.01, "tileResolution": 16,
            "handoffDistance": 5.0}
    })JSON";
    expectLoadFailure(
        makeMinimalProgram(R"JSON([
          {"op": "emitInstances", "count": 3, "spacing": [2, 1, 1],
           "impostor": {"definition": "i"}}
        ])JSON",
                           R"JSON({"maxInstances": 2})JSON", "{}",
                           tinyImpostors, tinyBrushes),
        "exceeds instance limit", "emitInstances cap error");

    // Recursion is bounded via call depth.
    expectLoadFailure(
        makeMinimalProgram(
            R"JSON([
              {"op": "stamp",
               "shape": {"type": "sphere", "center": "vec3(rec(1), 0, 0)", "radius": 1},
               "material": "wall", "minSize": 4.0}
            ])JSON",
            R"JSON({"maxCallDepth": 6})JSON",
            R"JSON({"rec": {"params": ["n"], "expr": "rec(n - 1)"}})JSON"),
        "call depth limit exceeded", "recursive function call depth cap error");

    // Parse-time error also surfaces through SceneProgramScene::setProgramJson.
    SceneProgramScene scene;
    std::string parseError;
    check(!scene.setProgramJson("{}", &parseError) &&
              contains(parseError, "root"),
          "SceneProgramScene::setProgramJson surfaces parse error");
    check(!scene.succeeded() && !scene.error().empty(),
          "failed parse stores error");

    // Minimal valid program parse check for helper baseline.
    const std::string baseline = makeMinimalProgram(R"JSON([])JSON");
    ProgramRunResult empty = runProgram(baseline);
    check(empty.success, "minimal empty-step program loads: " + empty.error);
    if (empty.success) {
        check(empty.rootTypes[0] == SpaceType::Empty &&
                  empty.nodeCounts[0] == 1,
              "empty program resets Opaque to empty root");
    }
}

} // namespace

int main() {
    testExpressionValuesAndBuiltins();
    testExpressionErrorsAndLimits();

    std::string error;
    SceneProgram parsed = SceneProgram::parseJson(kMainProgram, &error);
    check(parsed.valid(), "main program parses directly: " + error);

    ProgramRunResult mainResult = runProgram(kMainProgram);
    testProgramMain(mainResult);
    testLogicProgramAndDocument();
    testAllShapes();
    testLoadedMaterialsEnvironment();
    testProgramErrors();

    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
