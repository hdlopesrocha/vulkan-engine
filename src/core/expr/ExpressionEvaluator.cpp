#include "src/core/expr/ExpressionEvaluator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/expr/detail/ExpressionAst.hpp"
#include "src/core/math/WindFieldCpu.hpp"

namespace {

constexpr std::string_view kBuiltinFunctionNames[] = {
    "vec2", "vec3", "vec4", "record", "array", "len", "keys", "values",
    "has", "get", "call", "dot", "cross", "length", "normalize", "min",
    "max", "abs", "sign", "floor", "ceil", "round", "fract", "sqrt",
    "pow", "exp", "log", "sin", "cos", "tan", "asin", "acos", "atan",
    "atan2", "hypot", "clamp", "mix", "lerp", "smoothstep", "step", "mod",
    "radians", "degrees", "hash32", "hash01", "hash", "noise3", "yawQuat",
    "eulerQuat", "quatMul", "quatRotate", "quatNormalize", "rotateYaw"
};

constexpr std::array<std::string_view, 3> kBuiltinConstantNames = {
    "pi", "halfPi", "tau"
};

constexpr std::array<std::string_view, 3> kReservedWords = {"true", "false",
                                                            "null"};

bool isBuiltinFunctionImpl(std::string_view name) {
    for (std::string_view entry : kBuiltinFunctionNames) {
        if (entry == name) return true;
    }
    return false;
}

bool isBuiltinConstantImpl(std::string_view name) {
    for (std::string_view entry : kBuiltinConstantNames) {
        if (entry == name) return true;
    }
    return false;
}

bool isReservedWordImpl(std::string_view name) {
    for (std::string_view entry : kReservedWords) {
        if (entry == name) return true;
    }
    return false;
}

int vectorDimension(const ExpressionValue& value) {
    switch (value.type()) {
        case ExpressionValue::Type::Vec2: return 2;
        case ExpressionValue::Type::Vec3: return 3;
        case ExpressionValue::Type::Vec4: return 4;
        default: return 0;
    }
}

double vectorComponent(const ExpressionValue& value, int index) {
    switch (value.type()) {
        case ExpressionValue::Type::Vec2:
            return static_cast<double>(value.vec2Value()[index]);
        case ExpressionValue::Type::Vec3:
            return static_cast<double>(value.vec3Value()[index]);
        case ExpressionValue::Type::Vec4:
            return static_cast<double>(value.vec4Value()[index]);
        default:
            return 0.0;
    }
}

ExpressionValue makeVectorValue(int dimension, const std::array<double, 4>& c) {
    switch (dimension) {
        case 2:
            return ExpressionValue::vec2(static_cast<float>(c[0]),
                                         static_cast<float>(c[1]));
        case 3:
            return ExpressionValue::vec3(glm::vec3(static_cast<float>(c[0]),
                                                   static_cast<float>(c[1]),
                                                   static_cast<float>(c[2])));
        case 4:
            return ExpressionValue::vec4(glm::vec4(
                static_cast<float>(c[0]), static_cast<float>(c[1]),
                static_cast<float>(c[2]), static_cast<float>(c[3])));
        default:
            return ExpressionValue::null();
    }
}

bool requireNumber(const ExpressionValue& value, const char* context,
                   double& out, std::string& error) {
    if (!value.isNumber()) {
        error = std::string(context) + " expects a number, got " +
                ExpressionValue::typeName(value.type());
        return false;
    }
    if (!std::isfinite(value.numberValue())) {
        error = std::string(context) + ": non-finite number";
        return false;
    }
    out = value.numberValue();
    return true;
}

bool requireBool(const ExpressionValue& value, const char* context, bool& out,
                 std::string& error) {
    if (!value.isBool()) {
        error = std::string(context) + " expects a bool, got " +
                ExpressionValue::typeName(value.type());
        return false;
    }
    out = value.boolValue();
    return true;
}

bool requireString(const ExpressionValue& value, const char* context,
                   std::string& out, std::string& error) {
    if (!value.isString()) {
        error = std::string(context) + " expects a string, got " +
                ExpressionValue::typeName(value.type());
        return false;
    }
    out = value.stringValue();
    return true;
}

bool checkFiniteNumber(double value, const char* context, double& out,
                       std::string& error) {
    if (!std::isfinite(value)) {
        error = std::string(context) + ": non-finite result";
        return false;
    }
    out = value;
    return true;
}

bool checkFiniteComponents(const std::array<double, 4>& components, int dim,
                           const char* context, std::string& error) {
    for (int i = 0; i < dim; ++i) {
        if (!std::isfinite(components[static_cast<std::size_t>(i)])) {
            error = std::string(context) + ": non-finite result";
            return false;
        }
    }
    return true;
}

uint32_t numberToU32(double value) {
    if (!std::isfinite(value)) return 0u;
    const double truncated = std::trunc(value);
    double modulo = std::fmod(truncated, 4294967296.0);
    if (modulo < 0.0) modulo += 4294967296.0;
    if (modulo >= 4294967296.0) modulo = 0.0;
    return static_cast<uint32_t>(modulo);
}

uint32_t hashU32(uint32_t x) {
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

float hash01FromU32(uint32_t x) {
    return static_cast<float>(hashU32(x) & 0x00ffffffu) / 16777216.0f;
}

template <typename Fn>
bool mapUnaryNumeric(const ExpressionValue& a, const char* name, Fn fn,
                     ExpressionValue& result, std::string& error) {
    if (a.isNumber()) {
        double out = fn(a.numberValue());
        if (!checkFiniteNumber(out, name, out, error)) return false;
        result = ExpressionValue::number(out);
        return true;
    }
    const int dim = vectorDimension(a);
    if (dim == 0) {
        error = std::string("function '") + name +
                "' expects a number or vector, got " +
                ExpressionValue::typeName(a.type());
        return false;
    }
    std::array<double, 4> components{0.0, 0.0, 0.0, 0.0};
    for (int i = 0; i < dim; ++i) {
        components[static_cast<std::size_t>(i)] =
            fn(vectorComponent(a, i));
    }
    if (!checkFiniteComponents(components, dim, name, error)) return false;
    result = makeVectorValue(dim, components);
    return true;
}

template <typename Fn>
bool mapBinaryNumeric(const ExpressionValue& a, const ExpressionValue& b,
                      const char* name, Fn fn, ExpressionValue& result,
                      std::string& error) {
    const int da = a.isNumber() ? 0 : vectorDimension(a);
    const int db = b.isNumber() ? 0 : vectorDimension(b);
    if (!a.isNumeric() || !b.isNumeric()) {
        error = std::string("function '") + name +
                "' expects numeric operands, got " +
                ExpressionValue::typeName(a.type()) + " and " +
                ExpressionValue::typeName(b.type());
        return false;
    }
    if (da != 0 && db != 0 && da != db) {
        error = std::string("function '") + name +
                "' expects vectors of the same dimension, got vec" +
                std::to_string(da) + " and vec" + std::to_string(db);
        return false;
    }
    if (da == 0 && db == 0) {
        double out = fn(a.numberValue(), b.numberValue());
        if (!checkFiniteNumber(out, name, out, error)) return false;
        result = ExpressionValue::number(out);
        return true;
    }
    const int dim = da != 0 ? da : db;
    std::array<double, 4> components{0.0, 0.0, 0.0, 0.0};
    for (int i = 0; i < dim; ++i) {
        const double av = da == 0 ? a.numberValue() : vectorComponent(a, i);
        const double bv = db == 0 ? b.numberValue() : vectorComponent(b, i);
        components[static_cast<std::size_t>(i)] = fn(av, bv);
    }
    if (!checkFiniteComponents(components, dim, name, error)) return false;
    result = makeVectorValue(dim, components);
    return true;
}

template <typename Fn>
bool mapBinaryCheckedNumeric(const ExpressionValue& a,
                             const ExpressionValue& b, const char* name,
                             Fn fn, const char* domainMessage,
                             ExpressionValue& result, std::string& error) {
    const int da = a.isNumber() ? 0 : vectorDimension(a);
    const int db = b.isNumber() ? 0 : vectorDimension(b);
    if (!a.isNumeric() || !b.isNumeric()) {
        error = std::string("function '") + name +
                "' expects numeric operands, got " +
                ExpressionValue::typeName(a.type()) + " and " +
                ExpressionValue::typeName(b.type());
        return false;
    }
    if (da != 0 && db != 0 && da != db) {
        error = std::string("function '") + name +
                "' expects vectors of the same dimension, got vec" +
                std::to_string(da) + " and vec" + std::to_string(db);
        return false;
    }
    if (da == 0 && db == 0) {
        double out = 0.0;
        if (!fn(a.numberValue(), b.numberValue(), out)) {
            error = std::string(name) + ": " + domainMessage;
            return false;
        }
        if (!checkFiniteNumber(out, name, out, error)) return false;
        result = ExpressionValue::number(out);
        return true;
    }
    const int dim = da != 0 ? da : db;
    std::array<double, 4> components{0.0, 0.0, 0.0, 0.0};
    for (int i = 0; i < dim; ++i) {
        const double av = da == 0 ? a.numberValue() : vectorComponent(a, i);
        const double bv = db == 0 ? b.numberValue() : vectorComponent(b, i);
        double out = 0.0;
        if (!fn(av, bv, out)) {
            error = std::string(name) + ": " + domainMessage;
            return false;
        }
        components[static_cast<std::size_t>(i)] = out;
    }
    if (!checkFiniteComponents(components, dim, name, error)) return false;
    result = makeVectorValue(dim, components);
    return true;
}

template <typename Fn>
bool mapTernaryNumeric(const ExpressionValue& a, const ExpressionValue& b,
                       const ExpressionValue& c, const char* name, Fn fn,
                       ExpressionValue& result, std::string& error) {
    if (!a.isNumeric() || !b.isNumeric() || !c.isNumeric()) {
        error = std::string("function '") + name +
                "' expects numeric operands, got " +
                ExpressionValue::typeName(a.type()) + ", " +
                ExpressionValue::typeName(b.type()) + " and " +
                ExpressionValue::typeName(c.type());
        return false;
    }
    const int da = a.isNumber() ? 0 : vectorDimension(a);
    const int db = b.isNumber() ? 0 : vectorDimension(b);
    const int dc = c.isNumber() ? 0 : vectorDimension(c);
    int dim = 0;
    for (int candidate : {da, db, dc}) {
        if (candidate == 0) continue;
        if (dim != 0 && candidate != dim) {
            error = std::string("function '") + name +
                    "' expects vectors of the same dimension, got vec" +
                    std::to_string(dim) + " and vec" +
                    std::to_string(candidate);
            return false;
        }
        dim = candidate;
    }
    if (dim == 0) {
        double out = fn(a.numberValue(), b.numberValue(), c.numberValue());
        if (!checkFiniteNumber(out, name, out, error)) return false;
        result = ExpressionValue::number(out);
        return true;
    }
    std::array<double, 4> components{0.0, 0.0, 0.0, 0.0};
    for (int i = 0; i < dim; ++i) {
        const double av = da == 0 ? a.numberValue() : vectorComponent(a, i);
        const double bv = db == 0 ? b.numberValue() : vectorComponent(b, i);
        const double cv = dc == 0 ? c.numberValue() : vectorComponent(c, i);
        components[static_cast<std::size_t>(i)] = fn(av, bv, cv);
    }
    if (!checkFiniteComponents(components, dim, name, error)) return false;
    result = makeVectorValue(dim, components);
    return true;
}

bool appendVectorArgs(const char* name, const std::vector<ExpressionValue>& args,
                      int targetDim, ExpressionValue& result,
                      std::string& error) {
    if (args.empty()) {
        error = std::string(name) + " expects at least one argument";
        return false;
    }
    std::array<double, 4> components{0.0, 0.0, 0.0, 0.0};
    if (args.size() == 1 && args[0].isNumber()) {
        for (int i = 0; i < targetDim; ++i) {
            components[static_cast<std::size_t>(i)] = args[0].numberValue();
        }
        result = makeVectorValue(targetDim, components);
        return true;
    }
    std::size_t count = 0;
    for (const ExpressionValue& arg : args) {
        if (arg.isNumber()) {
            if (count >= static_cast<std::size_t>(targetDim)) {
                error = std::string(name) + ": too many vector components";
                return false;
            }
            components[count++] = arg.numberValue();
        } else {
            const int dim = vectorDimension(arg);
            if (dim == 0) {
                error = std::string(name) +
                        ": arguments must be numbers or vectors, got " +
                        ExpressionValue::typeName(arg.type());
                return false;
            }
            for (int i = 0; i < dim; ++i) {
                if (count >= static_cast<std::size_t>(targetDim)) {
                    // A single oversized vector argument truncates (GLSL-style
                    // vec2(vec3)). Multiple arguments must fit exactly.
                    if (args.size() == 1) break;
                    error = std::string(name) + ": too many vector components";
                    return false;
                }
                components[count++] = vectorComponent(arg, i);
            }
        }
    }
    if (count != static_cast<std::size_t>(targetDim)) {
        if (args.size() == 1 && count < static_cast<std::size_t>(targetDim)) {
            // Single smaller vector argument pads with zero.
        } else {
            error = std::string(name) + " expects " + std::to_string(targetDim) +
                    " components, got " + std::to_string(count);
            return false;
        }
    }
    result = makeVectorValue(targetDim, components);
    return true;
}

bool exactInteger(double value, long long& out) {
    if (!std::isfinite(value)) return false;
    if (std::floor(value) != value) return false;
    if (value < -9007199254740992.0 || value > 9007199254740992.0) return false;
    out = static_cast<long long>(value);
    return true;
}

glm::quat quatFromVec4(const ExpressionValue& value, const char* context,
                       std::string& error) {
    if (!value.isVec4()) {
        error = std::string(context) + " expects a vec4 quaternion (x,y,z,w), got " +
                ExpressionValue::typeName(value.type());
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    }
    const glm::vec4 v = value.vec4Value();
    return glm::quat(v.w, v.x, v.y, v.z);
}

ExpressionValue quatToVec4(const glm::quat& q) {
    return ExpressionValue::vec4(glm::vec4(q.x, q.y, q.z, q.w));
}

} // namespace

ExpressionEvaluator::ExpressionEvaluator(const ExpressionLimits& limits)
    : limits_(limits) {
    scopes_.emplace_back();
    scopes_[0].push_back({"pi", ExpressionValue::number(glm::pi<double>())});
    scopes_[0].push_back({"halfPi", ExpressionValue::number(glm::half_pi<double>())});
    scopes_[0].push_back({"tau", ExpressionValue::number(glm::two_pi<double>())});
}

void ExpressionEvaluator::setHostCall(HostCall host) {
    hostCall_ = std::move(host);
}

void ExpressionEvaluator::resetBudget() {
    stepsUsed_ = 0;
}

Expression ExpressionEvaluator::compileCached(std::string_view source,
                                              std::string& error) {
    const std::string key(source);
    auto it = compiledCache_.find(key);
    if (it != compiledCache_.end()) {
        error = it->second.error();
        return it->second;
    }
    Expression compiled = Expression::compile(source, limits_, &error);
    compiledCache_.emplace(key, compiled);
    return compiled;
}

bool ExpressionEvaluator::evaluate(const Expression& expression,
                                   ExpressionValue& result, std::string& error) {
    if (!expression.valid() || !expression.ast_) {
        error = expression.error().empty() ? "invalid expression" : expression.error();
        return false;
    }
    return evaluateNode(*expression.ast_, expression.ast_->root, result, error, 0);
}

bool ExpressionEvaluator::evaluateSource(std::string_view source,
                                         ExpressionValue& result,
                                         std::string& error) {
    Expression compiled = compileCached(source, error);
    if (!compiled.valid()) {
        if (error.empty()) error = compiled.error();
        return false;
    }
    return evaluate(compiled, result, error);
}

void ExpressionEvaluator::pushScope() {
    scopes_.emplace_back();
}

void ExpressionEvaluator::popScope() {
    if (scopes_.size() > 1) scopes_.pop_back();
}

bool ExpressionEvaluator::declare(std::string_view name, ExpressionValue value,
                                  std::string& error) {
    if (!isValidIdentifier(name)) {
        error = "invalid variable name '" + std::string(name) + "'";
        return false;
    }
    if (isReservedWordImpl(name)) {
        error = "reserved word '" + std::string(name) +
                "' cannot be used as a variable name";
        return false;
    }
    if (scopes_.empty()) scopes_.emplace_back();
    for (const auto& [existing, existingValue] : scopes_.back()) {
        (void)existingValue;
        if (existing == name) {
            error = "variable '" + std::string(name) +
                    "' is already declared in this scope";
            return false;
        }
    }
    scopes_.back().emplace_back(std::string(name), std::move(value));
    return true;
}

bool ExpressionEvaluator::assign(std::string_view name,
                                 const ExpressionValue& value,
                                 std::string& error) {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        for (auto& [existing, existingValue] : *it) {
            if (existing == name) {
                existingValue = value;
                return true;
            }
        }
    }
    error = "cannot assign to unknown variable '" + std::string(name) + "'";
    return false;
}

bool ExpressionEvaluator::lookup(std::string_view name,
                                 ExpressionValue& result) const {
    for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
        for (const auto& [existing, value] : *it) {
            if (existing == name) {
                result = value;
                return true;
            }
        }
    }
    return false;
}

bool ExpressionEvaluator::hasVariable(std::string_view name) const {
    ExpressionValue ignored;
    return lookup(name, ignored);
}

bool ExpressionEvaluator::isValidIdentifier(std::string_view name) {
    if (name.empty()) return false;
    const auto isStart = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
    };
    const auto isContinue = [&](char c) {
        return isStart(c) || (c >= '0' && c <= '9');
    };
    if (!isStart(name[0])) return false;
    for (std::size_t i = 1; i < name.size(); ++i) {
        if (!isContinue(name[i])) return false;
    }
    return true;
}

bool ExpressionEvaluator::isBuiltinFunction(std::string_view name) {
    return isBuiltinFunctionImpl(name);
}

bool ExpressionEvaluator::isBuiltinConstant(std::string_view name) {
    return isBuiltinConstantImpl(name);
}

bool ExpressionEvaluator::isReservedWord(std::string_view name) {
    return isReservedWordImpl(name) || isBuiltinConstantImpl(name);
}

bool ExpressionEvaluator::evaluateNode(const ExpressionAst& ast,
                                       std::size_t index,
                                       ExpressionValue& result,
                                       std::string& error, std::size_t depth) {
    if (depth > limits_.maxEvalDepth) {
        error = "expression evaluation depth limit exceeded (" +
                std::to_string(limits_.maxEvalDepth) + ")";
        return false;
    }
    ++stepsUsed_;
    if (stepsUsed_ > limits_.maxEvalSteps) {
        error = "expression evaluation step limit exceeded (" +
                std::to_string(limits_.maxEvalSteps) + ")";
        return false;
    }
    if (index >= ast.nodes.size()) {
        error = "internal expression AST index out of range";
        return false;
    }
    const ExpressionAstNode& node = ast.nodes[index];
    switch (node.kind) {
        case ExpressionNodeKind::NumberLiteral:
            result = ExpressionValue::number(node.number);
            return true;
        case ExpressionNodeKind::BoolLiteral:
            result = ExpressionValue::boolean(node.boolean);
            return true;
        case ExpressionNodeKind::StringLiteral:
            result = ExpressionValue::string(node.text);
            return true;
        case ExpressionNodeKind::NullLiteral:
            result = ExpressionValue::null();
            return true;
        case ExpressionNodeKind::Identifier: {
            if (!lookup(node.text, result)) {
                error = "unknown variable '" + node.text + "'";
                return false;
            }
            return true;
        }
        case ExpressionNodeKind::Unary: {
            ExpressionValue child;
            if (!evaluateNode(ast, node.children[0], child, error, depth + 1))
                return false;
            switch (node.unaryOp) {
                case ExpressionUnaryOp::Plus:
                    if (child.isNumber() || child.isVector()) {
                        result = child;
                        return true;
                    }
                    error = "unary '+' expects a number or vector, got " +
                            std::string(ExpressionValue::typeName(child.type()));
                    return false;
                case ExpressionUnaryOp::Negate:
                    if (child.isNumber()) {
                        result = ExpressionValue::number(-child.numberValue());
                        return true;
                    }
                    if (child.isVector()) {
                        const int dim = vectorDimension(child);
                        std::array<double, 4> c{0.0, 0.0, 0.0, 0.0};
                        for (int i = 0; i < dim; ++i) {
                            c[static_cast<std::size_t>(i)] =
                                -vectorComponent(child, i);
                        }
                        result = makeVectorValue(dim, c);
                        return true;
                    }
                    error = "unary '-' expects a number or vector, got " +
                            std::string(ExpressionValue::typeName(child.type()));
                    return false;
                case ExpressionUnaryOp::Not: {
                    bool value = false;
                    if (!requireBool(child, "unary '!'", value, error)) return false;
                    result = ExpressionValue::boolean(!value);
                    return true;
                }
            }
            error = "unknown unary operator";
            return false;
        }
        case ExpressionNodeKind::Binary: {
            const ExpressionBinaryOp op = node.binaryOp;
            if (op == ExpressionBinaryOp::And || op == ExpressionBinaryOp::Or) {
                ExpressionValue left;
                if (!evaluateNode(ast, node.children[0], left, error, depth + 1))
                    return false;
                bool leftBool = false;
                if (!requireBool(left, op == ExpressionBinaryOp::And ? "'&&'" : "'||'",
                                 leftBool, error))
                    return false;
                if (op == ExpressionBinaryOp::And && !leftBool) {
                    result = ExpressionValue::boolean(false);
                    return true;
                }
                if (op == ExpressionBinaryOp::Or && leftBool) {
                    result = ExpressionValue::boolean(true);
                    return true;
                }
                ExpressionValue right;
                if (!evaluateNode(ast, node.children[1], right, error, depth + 1))
                    return false;
                bool rightBool = false;
                if (!requireBool(right,
                                 op == ExpressionBinaryOp::And ? "'&&'" : "'||'",
                                 rightBool, error))
                    return false;
                result = ExpressionValue::boolean(rightBool);
                return true;
            }
            ExpressionValue left;
            ExpressionValue right;
            if (!evaluateNode(ast, node.children[0], left, error, depth + 1))
                return false;
            if (!evaluateNode(ast, node.children[1], right, error, depth + 1))
                return false;
            switch (op) {
                case ExpressionBinaryOp::Add:
                    if (left.isNumber() && right.isNumber()) {
                        double out = 0.0;
                        if (!checkFiniteNumber(left.numberValue() + right.numberValue(),
                                               "'+'", out, error))
                            return false;
                        result = ExpressionValue::number(out);
                        return true;
                    }
                    if (left.isString() && right.isString()) {
                        if (left.stringValue().size() + right.stringValue().size() >
                            limits_.maxArrayLength) {
                            error = "string concatenation exceeds limit (" +
                                    std::to_string(limits_.maxArrayLength) + ")";
                            return false;
                        }
                        result = ExpressionValue::string(left.stringValue() +
                                                         right.stringValue());
                        return true;
                    }
                    if (left.isArray() && right.isArray()) {
                        if (left.arrayItems().size() + right.arrayItems().size() >
                            limits_.maxArrayLength) {
                            error = "array concatenation exceeds limit (" +
                                    std::to_string(limits_.maxArrayLength) + ")";
                            return false;
                        }
                        ExpressionValue::Array combined = left.arrayItems();
                        combined.insert(combined.end(), right.arrayItems().begin(),
                                        right.arrayItems().end());
                        result = ExpressionValue::array(std::move(combined));
                        return true;
                    }
                    if (left.isNumeric() && right.isNumeric()) {
                        return mapBinaryNumeric(
                            left, right, "+",
                            [](double a, double b) { return a + b; }, result,
                            error);
                    }
                    error = "operator '+' cannot combine " +
                            std::string(ExpressionValue::typeName(left.type())) +
                            " and " +
                            std::string(ExpressionValue::typeName(right.type()));
                    return false;
                case ExpressionBinaryOp::Subtract:
                    return mapBinaryNumeric(
                        left, right, "-",
                        [](double a, double b) { return a - b; }, result, error);
                case ExpressionBinaryOp::Multiply:
                    return mapBinaryNumeric(
                        left, right, "*",
                        [](double a, double b) { return a * b; }, result, error);
                case ExpressionBinaryOp::Divide:
                    return mapBinaryCheckedNumeric(
                        left, right, "/",
                        [](double a, double b, double& out) {
                            if (b == 0.0) return false;
                            out = a / b;
                            return true;
                        },
                        "division by zero", result, error);
                case ExpressionBinaryOp::Modulo:
                    return mapBinaryCheckedNumeric(
                        left, right, "%",
                        [](double a, double b, double& out) {
                            if (b == 0.0) return false;
                            out = std::fmod(a, b);
                            return true;
                        },
                        "modulo by zero", result, error);
                case ExpressionBinaryOp::Equal:
                    result = ExpressionValue::boolean(left.equals(right));
                    return true;
                case ExpressionBinaryOp::NotEqual:
                    result = ExpressionValue::boolean(!left.equals(right));
                    return true;
                case ExpressionBinaryOp::Less:
                case ExpressionBinaryOp::LessEqual:
                case ExpressionBinaryOp::Greater:
                case ExpressionBinaryOp::GreaterEqual: {
                    int comparison = 0;
                    if (left.isNumber() && right.isNumber()) {
                        comparison = left.numberValue() < right.numberValue()
                                         ? -1
                                         : (left.numberValue() > right.numberValue()
                                                ? 1
                                                : 0);
                    } else if (left.isString() && right.isString()) {
                        comparison = left.stringValue() < right.stringValue()
                                         ? -1
                                         : (left.stringValue() > right.stringValue()
                                                ? 1
                                                : 0);
                    } else {
                        error = "comparison expects two numbers or two strings, got " +
                                std::string(ExpressionValue::typeName(left.type())) +
                                " and " +
                                std::string(ExpressionValue::typeName(right.type()));
                        return false;
                    }
                    bool out = false;
                    if (op == ExpressionBinaryOp::Less) out = comparison < 0;
                    else if (op == ExpressionBinaryOp::LessEqual) out = comparison <= 0;
                    else if (op == ExpressionBinaryOp::Greater) out = comparison > 0;
                    else out = comparison >= 0;
                    result = ExpressionValue::boolean(out);
                    return true;
                }
                case ExpressionBinaryOp::And:
                case ExpressionBinaryOp::Or:
                    break;
            }
            error = "unknown binary operator";
            return false;
        }
        case ExpressionNodeKind::Ternary: {
            ExpressionValue condition;
            if (!evaluateNode(ast, node.children[0], condition, error, depth + 1))
                return false;
            bool conditionBool = false;
            if (!requireBool(condition, "ternary condition", conditionBool, error))
                return false;
            return evaluateNode(ast, node.children[conditionBool ? 1 : 2], result,
                                error, depth + 1);
        }
        case ExpressionNodeKind::Call: {
            std::vector<ExpressionValue> args;
            args.reserve(node.children.size());
            for (std::size_t child : node.children) {
                ExpressionValue value;
                if (!evaluateNode(ast, child, value, error, depth + 1))
                    return false;
                args.push_back(std::move(value));
            }
            return callNamed(node.text, args, result, error);
        }
        case ExpressionNodeKind::Index: {
            ExpressionValue base;
            ExpressionValue indexValue;
            if (!evaluateNode(ast, node.children[0], base, error, depth + 1))
                return false;
            if (!evaluateNode(ast, node.children[1], indexValue, error, depth + 1))
                return false;
            if (base.isArray()) {
                double number = 0.0;
                if (!requireNumber(indexValue, "array index", number, error))
                    return false;
                long long idx = 0;
                if (!exactInteger(number, idx)) {
                    error = "array index must be an integer, got " +
                            indexValue.describe();
                    return false;
                }
                if (idx < 0 ||
                    static_cast<std::size_t>(idx) >= base.arrayItems().size()) {
                    error = "array index " + std::to_string(idx) +
                            " out of range (size " +
                            std::to_string(base.arrayItems().size()) + ")";
                    return false;
                }
                result = base.arrayItems()[static_cast<std::size_t>(idx)];
                return true;
            }
            if (base.isRecord()) {
                std::string key;
                if (!requireString(indexValue, "record index", key, error))
                    return false;
                const ExpressionValue* found = base.findField(key);
                if (!found) {
                    error = "record has no field '" + key + "'";
                    return false;
                }
                result = *found;
                return true;
            }
            if (base.isString()) {
                double number = 0.0;
                if (!requireNumber(indexValue, "string index", number, error))
                    return false;
                long long idx = 0;
                if (!exactInteger(number, idx) || idx < 0 ||
                    static_cast<std::size_t>(idx) >= base.stringValue().size()) {
                    error = "string index out of range";
                    return false;
                }
                result = ExpressionValue::string(
                    base.stringValue().substr(static_cast<std::size_t>(idx), 1));
                return true;
            }
            if (base.isVector()) {
                double number = 0.0;
                if (!requireNumber(indexValue, "vector index", number, error))
                    return false;
                long long idx = 0;
                const int dim = vectorDimension(base);
                if (!exactInteger(number, idx) || idx < 0 || idx >= dim) {
                    error = "vector index out of range";
                    return false;
                }
                result = ExpressionValue::number(
                    vectorComponent(base, static_cast<int>(idx)));
                return true;
            }
            error = "cannot index value of type " +
                    std::string(ExpressionValue::typeName(base.type()));
            return false;
        }
        case ExpressionNodeKind::Field: {
            ExpressionValue base;
            if (!evaluateNode(ast, node.children[0], base, error, depth + 1))
                return false;
            if (base.isRecord()) {
                const ExpressionValue* found = base.findField(node.text);
                if (!found) {
                    error = "record has no field '" + node.text + "'";
                    return false;
                }
                result = *found;
                return true;
            }
            if (base.isVector()) {
                const int dim = vectorDimension(base);
                if (node.text.empty() || node.text.size() > 4) {
                    error = "invalid swizzle '." + node.text + "'";
                    return false;
                }
                std::array<int, 4> indices{0, 0, 0, 0};
                for (std::size_t i = 0; i < node.text.size(); ++i) {
                    int component = -1;
                    switch (node.text[i]) {
                        case 'x': component = 0; break;
                        case 'y': component = 1; break;
                        case 'z': component = 2; break;
                        case 'w': component = 3; break;
                        default:
                            error = "invalid swizzle component '" +
                                    std::string(1, node.text[i]) + "' in '." +
                                    node.text + "'";
                            return false;
                    }
                    if (component >= dim) {
                        error = "swizzle '." + node.text +
                                "' uses a component outside vec" +
                                std::to_string(dim);
                        return false;
                    }
                    indices[i] = component;
                }
                if (node.text.size() == 1) {
                    result = ExpressionValue::number(
                        vectorComponent(base, indices[0]));
                    return true;
                }
                std::array<double, 4> c{0.0, 0.0, 0.0, 0.0};
                for (std::size_t i = 0; i < node.text.size(); ++i) {
                    c[i] = vectorComponent(base, indices[i]);
                }
                result = makeVectorValue(static_cast<int>(node.text.size()), c);
                return true;
            }
            error = "field access '." + node.text + "' requires a record or vector, got " +
                    std::string(ExpressionValue::typeName(base.type()));
            return false;
        }
        case ExpressionNodeKind::ArrayLiteral: {
            if (node.children.size() > limits_.maxArrayLength) {
                error = "array literal exceeds limit (" +
                        std::to_string(limits_.maxArrayLength) + ")";
                return false;
            }
            ExpressionValue::Array values;
            values.reserve(node.children.size());
            for (std::size_t child : node.children) {
                ExpressionValue value;
                if (!evaluateNode(ast, child, value, error, depth + 1))
                    return false;
                values.push_back(std::move(value));
            }
            result = ExpressionValue::array(std::move(values));
            return true;
        }
        case ExpressionNodeKind::ObjectLiteral: {
            ExpressionValue::Record fields;
            fields.reserve(node.keys.size());
            for (std::size_t i = 0; i < node.keys.size(); ++i) {
                ExpressionValue value;
                if (!evaluateNode(ast, node.children[i], value, error, depth + 1))
                    return false;
                fields.emplace_back(node.keys[i], std::move(value));
            }
            result = ExpressionValue::record(std::move(fields));
            return true;
        }
    }
    error = "unknown expression node kind";
    return false;
}

bool ExpressionEvaluator::callNamed(std::string_view name,
                                    const std::vector<ExpressionValue>& args,
                                    ExpressionValue& result, std::string& error) {
    if (isBuiltinFunctionImpl(name)) {
        return dispatchBuiltin(name, args, result, error);
    }
    return invokeHost(name, args, result, error);
}

bool ExpressionEvaluator::invokeHost(std::string_view name,
                                     const std::vector<ExpressionValue>& args,
                                     ExpressionValue& result, std::string& error) {
    if (!hostCall_) {
        error = "unknown function '" + std::string(name) + "'";
        return false;
    }
    if (callDepth_ >= limits_.maxCallDepth) {
        error = "function call depth limit exceeded (" +
                std::to_string(limits_.maxCallDepth) + ")";
        return false;
    }
    ++callDepth_;
    const bool ok = hostCall_(name, std::span<const ExpressionValue>(args),
                              result, error);
    --callDepth_;
    if (!ok && error.empty()) {
        error = "function '" + std::string(name) + "' failed";
    }
    return ok;
}

bool ExpressionEvaluator::dispatchBuiltin(
    std::string_view name, const std::vector<ExpressionValue>& args,
    ExpressionValue& result, std::string& error) {
    auto expectArgs = [&](std::size_t count) {
        if (args.size() != count) {
            error = "function '" + std::string(name) + "' expects " +
                    std::to_string(count) + " argument" +
                    (count == 1 ? "" : "s") + ", got " +
                    std::to_string(args.size());
            return false;
        }
        return true;
    };

    if (name == "call") {
        if (args.empty()) {
            error = "function 'call' expects a function name string";
            return false;
        }
        std::string target;
        if (!requireString(args[0], "call", target, error)) return false;
        if (target == "call") {
            error = "function 'call' cannot invoke itself";
            return false;
        }
        std::vector<ExpressionValue> rest(args.begin() + 1, args.end());
        if (isBuiltinFunctionImpl(target)) {
            return dispatchBuiltin(target, rest, result, error);
        }
        return invokeHost(target, rest, result, error);
    }
    if (name == "vec2") return appendVectorArgs("vec2", args, 2, result, error);
    if (name == "vec3") return appendVectorArgs("vec3", args, 3, result, error);
    if (name == "vec4") return appendVectorArgs("vec4", args, 4, result, error);
    if (name == "array") {
        if (args.size() > limits_.maxArrayLength) {
            error = "array() exceeds limit (" +
                    std::to_string(limits_.maxArrayLength) + ")";
            return false;
        }
        result = ExpressionValue::array(args);
        return true;
    }
    if (name == "record") {
        if (args.size() % 2 != 0) {
            error = "function 'record' expects key/value argument pairs";
            return false;
        }
        ExpressionValue::Record fields;
        fields.reserve(args.size() / 2);
        for (std::size_t i = 0; i < args.size(); i += 2) {
            std::string key;
            if (!requireString(args[i], "record key", key, error)) return false;
            if (fields.size() > 0) {
                for (const auto& [existing, value] : fields) {
                    (void)value;
                    if (existing == key) {
                        error = "record() duplicate key '" + key + "'";
                        return false;
                    }
                }
            }
            fields.emplace_back(std::move(key), args[i + 1]);
        }
        result = ExpressionValue::record(std::move(fields));
        return true;
    }
    if (name == "len") {
        if (!expectArgs(1)) return false;
        if (args[0].isArray()) {
            result = ExpressionValue::number(
                static_cast<double>(args[0].arrayItems().size()));
            return true;
        }
        if (args[0].isString()) {
            result = ExpressionValue::number(
                static_cast<double>(args[0].stringValue().size()));
            return true;
        }
        if (args[0].isRecord()) {
            result = ExpressionValue::number(
                static_cast<double>(args[0].recordFields().size()));
            return true;
        }
        if (args[0].isVector()) {
            result = ExpressionValue::number(
                static_cast<double>(vectorDimension(args[0])));
            return true;
        }
        error = "function 'len' expects an array, string, record or vector";
        return false;
    }
    if (name == "keys" || name == "values") {
        if (!expectArgs(1)) return false;
        if (!args[0].isRecord()) {
            error = "function '" + std::string(name) + "' expects a record";
            return false;
        }
        ExpressionValue::Array out;
        out.reserve(args[0].recordFields().size());
        for (const auto& [key, value] : args[0].recordFields()) {
            if (name == "keys") out.push_back(ExpressionValue::string(key));
            else out.push_back(value);
        }
        result = ExpressionValue::array(std::move(out));
        return true;
    }
    if (name == "has") {
        if (!expectArgs(2)) return false;
        if (!args[0].isRecord()) {
            error = "function 'has' expects a record as first argument";
            return false;
        }
        std::string key;
        if (!requireString(args[1], "has", key, error)) return false;
        result = ExpressionValue::boolean(args[0].findField(key) != nullptr);
        return true;
    }
    if (name == "get") {
        if (args.size() != 2 && args.size() != 3) {
            error = "function 'get' expects 2 or 3 arguments, got " +
                    std::to_string(args.size());
            return false;
        }
        if (args[0].isRecord()) {
            std::string key;
            if (!requireString(args[1], "get", key, error)) return false;
            const ExpressionValue* found = args[0].findField(key);
            if (found) {
                result = *found;
                return true;
            }
            result = args.size() == 3 ? args[2] : ExpressionValue::null();
            return true;
        }
        if (args[0].isArray()) {
            double number = 0.0;
            if (!requireNumber(args[1], "get index", number, error)) return false;
            long long idx = 0;
            if (!exactInteger(number, idx) || idx < 0 ||
                static_cast<std::size_t>(idx) >= args[0].arrayItems().size()) {
                result = args.size() == 3 ? args[2] : ExpressionValue::null();
                return true;
            }
            result = args[0].arrayItems()[static_cast<std::size_t>(idx)];
            return true;
        }
        error = "function 'get' expects a record or array as first argument";
        return false;
    }
    if (name == "dot" || name == "cross") {
        if (!expectArgs(2)) return false;
        const int da = vectorDimension(args[0]);
        const int db = vectorDimension(args[1]);
        if (name == "cross") {
            if (da != 3 || db != 3) {
                error = "function 'cross' expects two vec3 arguments";
                return false;
            }
            const double ax = vectorComponent(args[0], 0);
            const double ay = vectorComponent(args[0], 1);
            const double az = vectorComponent(args[0], 2);
            const double bx = vectorComponent(args[1], 0);
            const double by = vectorComponent(args[1], 1);
            const double bz = vectorComponent(args[1], 2);
            std::array<double, 4> c{ay * bz - az * by, az * bx - ax * bz,
                                    ax * by - ay * bx, 0.0};
            if (!checkFiniteComponents(c, 3, "cross", error)) return false;
            result = makeVectorValue(3, c);
            return true;
        }
        if (da == 0 || da != db) {
            error = "function 'dot' expects two vectors of the same dimension";
            return false;
        }
        double sum = 0.0;
        for (int i = 0; i < da; ++i) {
            sum += vectorComponent(args[0], i) * vectorComponent(args[1], i);
        }
        if (!checkFiniteNumber(sum, "dot", sum, error)) return false;
        result = ExpressionValue::number(sum);
        return true;
    }
    if (name == "length") {
        if (!expectArgs(1)) return false;
        if (args[0].isNumber()) {
            const double out = std::fabs(args[0].numberValue());
            result = ExpressionValue::number(out);
            return true;
        }
        const int dim = vectorDimension(args[0]);
        if (dim == 0) {
            error = "function 'length' expects a number or vector";
            return false;
        }
        double sum = 0.0;
        for (int i = 0; i < dim; ++i) {
            const double component = vectorComponent(args[0], i);
            sum += component * component;
        }
        double out = std::sqrt(sum);
        if (!checkFiniteNumber(out, "length", out, error)) return false;
        result = ExpressionValue::number(out);
        return true;
    }
    if (name == "normalize") {
        if (!expectArgs(1)) return false;
        const int dim = vectorDimension(args[0]);
        if (dim == 0) {
            error = "function 'normalize' expects a vector";
            return false;
        }
        double sum = 0.0;
        for (int i = 0; i < dim; ++i) {
            const double component = vectorComponent(args[0], i);
            sum += component * component;
        }
        const double len = std::sqrt(sum);
        if (!std::isfinite(len) || len <= 1.0e-12) {
            error = "function 'normalize': zero-length vector";
            return false;
        }
        std::array<double, 4> c{0.0, 0.0, 0.0, 0.0};
        for (int i = 0; i < dim; ++i) {
            c[static_cast<std::size_t>(i)] = vectorComponent(args[0], i) / len;
        }
        if (!checkFiniteComponents(c, dim, "normalize", error)) return false;
        result = makeVectorValue(dim, c);
        return true;
    }
    if (name == "min" || name == "max") {
        if (!expectArgs(2)) return false;
        if (name == "min") {
            return mapBinaryNumeric(
                args[0], args[1], "min",
                [](double a, double b) { return std::min(a, b); }, result, error);
        }
        return mapBinaryNumeric(
            args[0], args[1], "max",
            [](double a, double b) { return std::max(a, b); }, result, error);
    }
    if (name == "abs") {
        if (!expectArgs(1)) return false;
        return mapUnaryNumeric(args[0], "abs",
                               [](double a) { return std::fabs(a); }, result,
                               error);
    }
    if (name == "sign") {
        if (!expectArgs(1)) return false;
        return mapUnaryNumeric(
            args[0], "sign",
            [](double a) { return a > 0.0 ? 1.0 : (a < 0.0 ? -1.0 : 0.0); },
            result, error);
    }
    if (name == "floor") {
        if (!expectArgs(1)) return false;
        return mapUnaryNumeric(args[0], "floor",
                               [](double a) { return std::floor(a); }, result,
                               error);
    }
    if (name == "ceil") {
        if (!expectArgs(1)) return false;
        return mapUnaryNumeric(args[0], "ceil",
                               [](double a) { return std::ceil(a); }, result,
                               error);
    }
    if (name == "round") {
        if (!expectArgs(1)) return false;
        return mapUnaryNumeric(args[0], "round",
                               [](double a) { return std::round(a); }, result,
                               error);
    }
    if (name == "fract") {
        if (!expectArgs(1)) return false;
        return mapUnaryNumeric(
            args[0], "fract",
            [](double a) { return a - std::floor(a); }, result, error);
    }
    if (name == "sqrt") {
        if (!expectArgs(1)) return false;
        return mapUnaryNumeric(args[0], "sqrt",
                               [](double a) { return std::sqrt(a); }, result,
                               error);
    }
    if (name == "exp") {
        if (!expectArgs(1)) return false;
        return mapUnaryNumeric(args[0], "exp",
                               [](double a) { return std::exp(a); }, result,
                               error);
    }
    if (name == "log") {
        if (!expectArgs(1)) return false;
        return mapUnaryNumeric(args[0], "log",
                               [](double a) { return std::log(a); }, result,
                               error);
    }
    if (name == "sin" || name == "cos" || name == "tan" || name == "asin" ||
        name == "acos") {
        if (!expectArgs(1)) return false;
        if (name == "sin")
            return mapUnaryNumeric(args[0], "sin",
                                   [](double a) { return std::sin(a); }, result,
                                   error);
        if (name == "cos")
            return mapUnaryNumeric(args[0], "cos",
                                   [](double a) { return std::cos(a); }, result,
                                   error);
        if (name == "tan")
            return mapUnaryNumeric(args[0], "tan",
                                   [](double a) { return std::tan(a); }, result,
                                   error);
        if (name == "asin")
            return mapUnaryNumeric(args[0], "asin",
                                   [](double a) { return std::asin(a); }, result,
                                   error);
        return mapUnaryNumeric(args[0], "acos",
                               [](double a) { return std::acos(a); }, result,
                               error);
    }
    if (name == "atan") {
        if (args.size() == 2) {
            return mapBinaryNumeric(
                args[0], args[1], "atan2",
                [](double y, double x) { return std::atan2(y, x); }, result,
                error);
        }
        if (!expectArgs(1)) return false;
        return mapUnaryNumeric(args[0], "atan",
                               [](double a) { return std::atan(a); }, result,
                               error);
    }
    if (name == "atan2") {
        if (!expectArgs(2)) return false;
        return mapBinaryNumeric(
            args[0], args[1], "atan2",
            [](double y, double x) { return std::atan2(y, x); }, result, error);
    }
    if (name == "hypot") {
        if (!expectArgs(2)) return false;
        return mapBinaryNumeric(
            args[0], args[1], "hypot",
            [](double a, double b) { return std::hypot(a, b); }, result, error);
    }
    if (name == "pow") {
        if (!expectArgs(2)) return false;
        return mapBinaryNumeric(
            args[0], args[1], "pow",
            [](double a, double b) { return std::pow(a, b); }, result, error);
    }
    if (name == "clamp") {
        if (!expectArgs(3)) return false;
        return mapTernaryNumeric(
            args[0], args[1], args[2], "clamp",
            [](double x, double lo, double hi) {
                return std::max(lo, std::min(x, hi));
            },
            result, error);
    }
    if (name == "mix" || name == "lerp") {
        if (!expectArgs(3)) return false;
        const char* label = name == "mix" ? "mix" : "lerp";
        return mapTernaryNumeric(
            args[0], args[1], args[2], label,
            [](double a, double b, double t) { return a + (b - a) * t; },
            result, error);
    }
    if (name == "smoothstep") {
        if (!expectArgs(3)) return false;
        return mapTernaryNumeric(
            args[0], args[1], args[2], "smoothstep",
            [](double edge0, double edge1, double x) {
                if (edge0 == edge1) return std::numeric_limits<double>::quiet_NaN();
                const double t =
                    std::max(0.0, std::min(1.0, (x - edge0) / (edge1 - edge0)));
                return t * t * (3.0 - 2.0 * t);
            },
            result, error);
    }
    if (name == "step") {
        if (!expectArgs(2)) return false;
        return mapBinaryNumeric(
            args[0], args[1], "step",
            [](double edge, double x) { return x < edge ? 0.0 : 1.0; }, result,
            error);
    }
    if (name == "mod") {
        if (!expectArgs(2)) return false;
        return mapBinaryCheckedNumeric(
            args[0], args[1], "mod",
            [](double x, double y, double& out) {
                if (y == 0.0) return false;
                out = x - y * std::floor(x / y);
                return true;
            },
            "modulo by zero", result, error);
    }
    if (name == "radians" || name == "degrees") {
        if (!expectArgs(1)) return false;
        const double factor =
            name == "radians" ? glm::pi<double>() / 180.0 : 180.0 / glm::pi<double>();
        return mapUnaryNumeric(
            args[0], name == "radians" ? "radians" : "degrees",
            [factor](double a) { return a * factor; }, result, error);
    }
    if (name == "hash32") {
        if (!expectArgs(1)) return false;
        double value = 0.0;
        if (!requireNumber(args[0], "hash32", value, error)) return false;
        result = ExpressionValue::number(
            static_cast<double>(hashU32(numberToU32(value))));
        return true;
    }
    if (name == "hash01") {
        if (!expectArgs(1)) return false;
        double value = 0.0;
        if (!requireNumber(args[0], "hash01", value, error)) return false;
        const float h = hash01FromU32(numberToU32(value));
        result = ExpressionValue::number(static_cast<double>(h));
        return true;
    }
    if (name == "hash") {
        if (!expectArgs(2)) return false;
        double seed = 0.0;
        double index = 0.0;
        if (!requireNumber(args[0], "hash", seed, error)) return false;
        if (!requireNumber(args[1], "hash", index, error)) return false;
        const uint32_t a = hashU32(numberToU32(seed));
        const uint32_t b = hashU32(numberToU32(index) * 0x9E3779B1u);
        result = ExpressionValue::number(static_cast<double>(hashU32(a ^ b)));
        return true;
    }
    if (name == "noise3") {
        glm::vec3 p(0.0f);
        if (args.size() == 1 && args[0].isVec3()) {
            p = args[0].vec3Value();
        } else if (args.size() == 3) {
            double x = 0.0;
            double y = 0.0;
            double z = 0.0;
            if (!requireNumber(args[0], "noise3", x, error) ||
                !requireNumber(args[1], "noise3", y, error) ||
                !requireNumber(args[2], "noise3", z, error)) {
                return false;
            }
            p = glm::vec3(static_cast<float>(x), static_cast<float>(y),
                          static_cast<float>(z));
        } else {
            error = "function 'noise3' expects a vec3 or three numbers";
            return false;
        }
        const float noise = WindFieldCpu::perlinNoise3D(p);
        result = ExpressionValue::number(static_cast<double>(noise));
        return true;
    }
    if (name == "yawQuat") {
        if (!expectArgs(1)) return false;
        double degreesValue = 0.0;
        if (!requireNumber(args[0], "yawQuat", degreesValue, error)) return false;
        const float radians = glm::radians(static_cast<float>(degreesValue));
        const glm::quat q =
            glm::angleAxis(radians, glm::vec3(0.0f, 1.0f, 0.0f));
        result = quatToVec4(q);
        return true;
    }
    if (name == "eulerQuat") {
        if (!expectArgs(3)) return false;
        double yaw = 0.0;
        double pitch = 0.0;
        double roll = 0.0;
        if (!requireNumber(args[0], "eulerQuat", yaw, error) ||
            !requireNumber(args[1], "eulerQuat", pitch, error) ||
            !requireNumber(args[2], "eulerQuat", roll, error)) {
            return false;
        }
        const glm::quat qx = glm::angleAxis(glm::radians(static_cast<float>(pitch)),
                                            glm::vec3(1.0f, 0.0f, 0.0f));
        const glm::quat qy = glm::angleAxis(glm::radians(static_cast<float>(yaw)),
                                            glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::quat qz = glm::angleAxis(glm::radians(static_cast<float>(roll)),
                                            glm::vec3(0.0f, 0.0f, 1.0f));
        result = quatToVec4(qy * qx * qz);
        return true;
    }
    if (name == "quatMul") {
        if (!expectArgs(2)) return false;
        const glm::quat a = quatFromVec4(args[0], "quatMul", error);
        if (!error.empty()) return false;
        const glm::quat b = quatFromVec4(args[1], "quatMul", error);
        if (!error.empty()) return false;
        result = quatToVec4(a * b);
        return true;
    }
    if (name == "quatNormalize") {
        if (!expectArgs(1)) return false;
        const glm::quat q = quatFromVec4(args[0], "quatNormalize", error);
        if (!error.empty()) return false;
        const float len2 = glm::dot(q, q);
        if (!(len2 > 1.0e-12f)) {
            error = "function 'quatNormalize': zero-length quaternion";
            return false;
        }
        result = quatToVec4(glm::normalize(q));
        return true;
    }
    if (name == "quatRotate") {
        if (!expectArgs(2)) return false;
        const glm::quat q = quatFromVec4(args[0], "quatRotate", error);
        if (!error.empty()) return false;
        if (!args[1].isVec3()) {
            error = "function 'quatRotate' expects a vec3 as second argument";
            return false;
        }
        const float len2 = glm::dot(q, q);
        const glm::quat nq =
            len2 > 1.0e-12f ? glm::normalize(q) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        const glm::vec3 rotated = nq * args[1].vec3Value();
        result = ExpressionValue::vec3(rotated);
        return true;
    }
    if (name == "rotateYaw") {
        if (!expectArgs(2)) return false;
        if (!args[0].isVec3()) {
            error = "function 'rotateYaw' expects a vec3 as first argument";
            return false;
        }
        double degreesValue = 0.0;
        if (!requireNumber(args[1], "rotateYaw", degreesValue, error)) return false;
        const glm::quat q = glm::angleAxis(
            glm::radians(static_cast<float>(degreesValue)),
            glm::vec3(0.0f, 1.0f, 0.0f));
        result = ExpressionValue::vec3(q * args[0].vec3Value());
        return true;
    }
    error = "unknown function '" + std::string(name) + "'";
    return false;
}
