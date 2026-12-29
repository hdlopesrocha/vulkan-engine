#include "src/world/scenes/program/SceneProgram.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/core/expr/Expression.hpp"
#include "src/core/expr/ExpressionEvaluator.hpp"
#include "src/core/expr/ExpressionLimits.hpp"
#include "src/geometry/sdf/composition/BrushEntryJson.hpp"
#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"
#include "src/world/scenes/program/detail/SceneProgramData.hpp"

namespace {

geojson::Value numberNode(double value) {
    geojson::Value out;
    out.type = geojson::Value::Type::Number;
    out.number = value;
    return out;
}

geojson::Value arrayNode(std::initializer_list<double> values) {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    for (double value : values) out.array.push_back(numberNode(value));
    return out;
}

geojson::Value arrayNode() {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    return out;
}

const geojson::Value* member(const geojson::Value& object, const char* key) {
    if (!object.isObject() || !key) return nullptr;
    for (const auto& [name, value] : object.object) {
        if (name == key) return &value;
    }
    return nullptr;
}

bool finiteNumber(const geojson::Value& node, double& out) {
    if (node.type != geojson::Value::Type::Number) return false;
    if (!std::isfinite(node.number)) return false;
    out = node.number;
    return true;
}

bool exactIntegerValue(double value, long long& out) {
    if (!std::isfinite(value)) return false;
    if (std::floor(value) != value) return false;
    if (value < static_cast<double>(std::numeric_limits<int>::min()) ||
        value > static_cast<double>(std::numeric_limits<int>::max())) {
        return false;
    }
    out = static_cast<long long>(value);
    return true;
}

bool checkObjectKeysUnique(const geojson::Value& object,
                           const std::string& context, std::string& error) {
    if (!object.isObject()) {
        error = context + " must be an object";
        return false;
    }
    for (std::size_t i = 0; i < object.object.size(); ++i) {
        for (std::size_t j = i + 1; j < object.object.size(); ++j) {
            if (object.object[i].first == object.object[j].first) {
                error = context + " has duplicate key '" +
                        object.object[i].first + "'";
                return false;
            }
        }
    }
    return true;
}

bool jsonToExpressionValue(const geojson::Value& node,
                           const ExpressionLimits& limits, std::size_t depth,
                           ExpressionValue& out, std::string& error) {
    if (depth > limits.maxParseDepth) {
        error = "JSON value nesting exceeds limit";
        return false;
    }
    switch (node.type) {
        case geojson::Value::Type::Null:
            out = ExpressionValue::null();
            return true;
        case geojson::Value::Type::Bool:
            out = ExpressionValue::boolean(node.boolean);
            return true;
        case geojson::Value::Type::Number:
            if (!std::isfinite(node.number)) {
                error = "non-finite number in JSON value";
                return false;
            }
            out = ExpressionValue::number(node.number);
            return true;
        case geojson::Value::Type::String:
            out = ExpressionValue::string(node.string);
            return true;
        case geojson::Value::Type::Array: {
            if (node.array.size() > limits.maxArrayLength) {
                error = "JSON array exceeds limit (" +
                        std::to_string(limits.maxArrayLength) + ")";
                return false;
            }
            ExpressionValue::Array values;
            values.reserve(node.array.size());
            for (const geojson::Value& item : node.array) {
                ExpressionValue converted;
                if (!jsonToExpressionValue(item, limits, depth + 1, converted,
                                           error)) {
                    return false;
                }
                values.push_back(std::move(converted));
            }
            out = ExpressionValue::array(std::move(values));
            return true;
        }
        case geojson::Value::Type::Object: {
            if (node.object.size() > limits.maxArrayLength) {
                error = "JSON object exceeds field limit (" +
                        std::to_string(limits.maxArrayLength) + ")";
                return false;
            }
            ExpressionValue::Record fields;
            fields.reserve(node.object.size());
            for (const auto& [key, value] : node.object) {
                for (const auto& [existing, existingValue] : fields) {
                    (void)existingValue;
                    if (existing == key) {
                        error = "duplicate object key '" + key + "'";
                        return false;
                    }
                }
                ExpressionValue converted;
                if (!jsonToExpressionValue(value, limits, depth + 1, converted,
                                           error)) {
                    return false;
                }
                fields.emplace_back(key, std::move(converted));
            }
            out = ExpressionValue::record(std::move(fields));
            return true;
        }
    }
    error = "unknown JSON value type";
    return false;
}

bool isExprObject(const geojson::Value& node) {
    return node.isObject() && member(node, "expr") != nullptr;
}

bool compileSyntaxCheck(const std::string& source, const ExpressionLimits& limits,
                        const std::string& context, std::string& error) {
    if (source.empty()) {
        error = context + ": empty expression";
        return false;
    }
    std::string parseError;
    Expression compiled = Expression::compile(source, limits, &parseError);
    if (!compiled.valid()) {
        error = context + ": " + parseError;
        return false;
    }
    return true;
}

bool validateNumericNode(const geojson::Value& node, const std::string& context,
                         const ExpressionLimits& limits, std::string& error) {
    if (node.type == geojson::Value::Type::Number) {
        if (!std::isfinite(node.number)) {
            error = context + ": non-finite number";
            return false;
        }
        return true;
    }
    if (node.type == geojson::Value::Type::String) {
        return compileSyntaxCheck(node.string, limits, context, error);
    }
    if (isExprObject(node)) {
        const geojson::Value* expr = member(node, "expr");
        if (!expr || expr->type != geojson::Value::Type::String) {
            error = context + ".expr must be a string";
            return false;
        }
        return compileSyntaxCheck(expr->string, limits, context, error);
    }
    if (node.isObject() && member(node, "value") != nullptr) {
        return validateNumericNode(*member(node, "value"), context, limits, error);
    }
    error = context + " must be a number, expression string or {expr: ...}";
    return false;
}

bool validateValueNode(const geojson::Value& node, const std::string& context,
                       const ExpressionLimits& limits, std::string& error,
                       std::size_t depth = 0) {
    if (depth > limits.maxParseDepth) {
        error = context + ": value nesting too deep";
        return false;
    }
    if (node.isObject()) {
        if (const geojson::Value* expr = member(node, "expr")) {
            if (expr->type != geojson::Value::Type::String) {
                error = context + ".expr must be a string";
                return false;
            }
            return compileSyntaxCheck(expr->string, limits, context, error);
        }
        if (const geojson::Value* value = member(node, "value")) {
            return validateValueNode(*value, context, limits, error, depth + 1);
        }
    }
    ExpressionValue converted;
    if (!jsonToExpressionValue(node, limits, depth, converted, error)) {
        error = context + ": " + error;
        return false;
    }
    return true;
}

bool validateOperandNode(const geojson::Value& node, const std::string& context,
                         const ExpressionLimits& limits, std::string& error,
                         std::size_t depth = 0) {
    if (depth > limits.maxParseDepth) {
        error = context + ": value nesting too deep";
        return false;
    }
    if (node.type == geojson::Value::Type::String) {
        return compileSyntaxCheck(node.string, limits, context, error);
    }
    if (isExprObject(node)) {
        const geojson::Value* expr = member(node, "expr");
        if (!expr || expr->type != geojson::Value::Type::String) {
            error = context + ".expr must be a string";
            return false;
        }
        return compileSyntaxCheck(expr->string, limits, context, error);
    }
    if (node.isObject() && member(node, "value") != nullptr) {
        return validateOperandNode(*member(node, "value"), context, limits, error,
                                   depth + 1);
    }
    if (node.type == geojson::Value::Type::Array) {
        if (node.array.size() > limits.maxArrayLength) {
            error = context + ": array exceeds limit";
            return false;
        }
        for (const geojson::Value& item : node.array) {
            if (!validateOperandNode(item, context, limits, error, depth + 1))
                return false;
        }
        return true;
    }
    if (node.isObject()) {
        for (const auto& [key, value] : node.object) {
            if (!validateOperandNode(value, context + "." + key, limits, error,
                                     depth + 1))
                return false;
        }
        return true;
    }
    if (node.type == geojson::Value::Type::Number &&
        !std::isfinite(node.number)) {
        error = context + ": non-finite number";
        return false;
    }
    return true;
}

bool validateStringOrExprNode(const geojson::Value& node,
                              const std::string& context,
                              const ExpressionLimits& limits, std::string& error) {
    if (node.type == geojson::Value::Type::String) return true;
    if (isExprObject(node)) {
        const geojson::Value* expr = member(node, "expr");
        if (!expr || expr->type != geojson::Value::Type::String) {
            error = context + ".expr must be a string";
            return false;
        }
        return compileSyntaxCheck(expr->string, limits, context, error);
    }
    error = context + " must be a string or {expr: ...}";
    return false;
}

bool validateVecNode(const geojson::Value& node, std::size_t expected,
                     const std::string& context, const ExpressionLimits& limits,
                     std::string& error) {
    if (node.type == geojson::Value::Type::Array) {
        if (node.array.size() != expected) {
            error = context + " must have " + std::to_string(expected) +
                    " components";
            return false;
        }
        for (const geojson::Value& item : node.array) {
            if (!validateNumericNode(item, context, limits, error)) return false;
        }
        return true;
    }
    if (node.type == geojson::Value::Type::String || isExprObject(node) ||
        (node.isObject() && member(node, "value") != nullptr)) {
        return validateOperandNode(node, context, limits, error);
    }
    error = context + " must be an array of " + std::to_string(expected) +
            " numbers or an expression";
    return false;
}

bool validateVariableName(const std::string& name, const std::string& context,
                          std::string& error) {
    if (!ExpressionEvaluator::isValidIdentifier(name)) {
        error = context + ": invalid identifier '" + name + "'";
        return false;
    }
    if (ExpressionEvaluator::isReservedWord(name)) {
        error = context + ": '" + name + "' is a reserved/built-in constant name";
        return false;
    }
    if (ExpressionEvaluator::isBuiltinFunction(name)) {
        error = context + ": '" + name + "' is a built-in function name";
        return false;
    }
    return true;
}

bool validateShapeNode(const geojson::Value& shape, const SceneProgramData& data,
                       const std::string& context, std::string& error,
                       std::size_t depth = 0);

bool validateShapeFieldExpressions(const geojson::Value& node,
                                   const std::string& context,
                                   const ExpressionLimits& limits,
                                   std::string& error, std::size_t depth = 0) {
    if (depth > limits.maxParseDepth) {
        error = context + ": shape field nesting too deep";
        return false;
    }
    if (node.type == geojson::Value::Type::String) {
        return compileSyntaxCheck(node.string, limits, context, error);
    }
    if (node.type == geojson::Value::Type::Number) {
        if (!std::isfinite(node.number)) {
            error = context + ": non-finite number";
            return false;
        }
        return true;
    }
    if (node.type == geojson::Value::Type::Array) {
        for (std::size_t i = 0; i < node.array.size(); ++i) {
            if (!validateShapeFieldExpressions(
                    node.array[i], context + "[" + std::to_string(i) + "]", limits,
                    error, depth + 1)) {
                return false;
            }
        }
        return true;
    }
    if (node.isObject()) {
        if (const geojson::Value* expr = member(node, "expr")) {
            if (expr->type != geojson::Value::Type::String) {
                error = context + ".expr must be a string";
                return false;
            }
            return compileSyntaxCheck(expr->string, limits, context, error);
        }
        if (const geojson::Value* value = member(node, "value")) {
            return validateShapeFieldExpressions(*value, context, limits, error,
                                                depth + 1);
        }
        for (const auto& [key, value] : node.object) {
            if (key == "type" || key == "kind" || key == "brush" ||
                key == "text" || key == "fontPath" || key == "shape" ||
                key == "child" || key == "shapes") {
                continue;
            }
            if (!validateShapeFieldExpressions(value, context + "." + key, limits,
                                               error, depth + 1)) {
                return false;
            }
        }
        return true;
    }
    return true;
}

bool resolveShapeKind(const geojson::Value& shape, std::string& kind,
                      const geojson::Value*& payload, const std::string& context,
                      std::string& error) {
    if (!shape.isObject()) {
        error = context + ": shape must be an object";
        return false;
    }
    if (const geojson::Value* type = member(shape, "type")) {
        if (type->type != geojson::Value::Type::String) {
            error = context + ".type must be a string";
            return false;
        }
        kind = type->string;
        payload = &shape;
        return true;
    }
    if (const geojson::Value* kindNode = member(shape, "kind")) {
        if (kindNode->type != geojson::Value::Type::String) {
            error = context + ".kind must be a string";
            return false;
        }
        kind = kindNode->string;
        payload = &shape;
        return true;
    }
    if (shape.object.size() == 1 && shape.object[0].second.isObject()) {
        kind = shape.object[0].first;
        payload = &shape.object[0].second;
        return true;
    }
    error = context + ": shape must have a 'type' field or a single shape key";
    return false;
}

bool isKnownShapeKind(const std::string& kind) {
    static const char* const kKinds[] = {
        "box", "sphere", "capsule", "torus", "cylinder", "taperedCapsule",
        "roundedBox", "stadiumBowl", "terracedStand", "stadiumRoof",
        "goalNet", "composite", "finiteRepeat", "multiUnion", "text"
    };
    for (const char* candidate : kKinds) {
        if (kind == candidate) return true;
    }
    return false;
}

bool validateShapeNode(const geojson::Value& shape, const SceneProgramData& data,
                       const std::string& context, std::string& error,
                       std::size_t depth) {
    if (depth > data.expressionLimits.maxParseDepth) {
        error = context + ": shape nesting too deep";
        return false;
    }
    std::string kind;
    const geojson::Value* payload = nullptr;
    if (!resolveShapeKind(shape, kind, payload, context, error)) return false;
    if (!isKnownShapeKind(kind)) {
        error = context + ": unknown shape type '" + kind + "'";
        return false;
    }
    if (kind == "finiteRepeat") {
        const geojson::Value* child = member(*payload, "shape");
        if (!child) child = member(*payload, "child");
        if (!child) {
            error = context + ": finiteRepeat requires a 'shape'";
            return false;
        }
        if (!validateShapeNode(*child, data, context + ".finiteRepeat", error,
                               depth + 1)) {
            return false;
        }
        return validateShapeFieldExpressions(*payload, context,
                                             data.expressionLimits, error, depth);
    }
    if (kind == "multiUnion") {
        const geojson::Value* shapes = member(*payload, "shapes");
        if (!shapes || !shapes->isArray() || shapes->array.empty()) {
            error = context + ": multiUnion requires a non-empty 'shapes' array";
            return false;
        }
        if (shapes->array.size() > 4096) {
            error = context + ": multiUnion has too many shapes";
            return false;
        }
        for (std::size_t i = 0; i < shapes->array.size(); ++i) {
            if (!validateShapeNode(shapes->array[i], data,
                                   context + ".multiUnion[" + std::to_string(i) +
                                       "]",
                                   error, depth + 1)) {
                return false;
            }
        }
        return validateShapeFieldExpressions(*payload, context,
                                             data.expressionLimits, error, depth);
    }
    if (kind == "composite") {
        const geojson::Value* brush = member(*payload, "brush");
        if (!brush) {
            error = context + ": composite requires a 'brush' name";
            return false;
        }
        if (brush->type == geojson::Value::Type::String) {
            bool found = false;
            for (const SceneProgramBrushData& entry : data.brushes) {
                if (entry.name == brush->string) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                error = context + ": unknown brush '" + brush->string + "'";
                return false;
            }
        } else if (isExprObject(*brush)) {
            if (!validateStringOrExprNode(*brush, context + ".brush",
                                          data.expressionLimits, error)) {
                return false;
            }
        } else {
            error = context + ": composite.brush must be a string";
            return false;
        }
        return validateShapeFieldExpressions(*payload, context,
                                             data.expressionLimits, error, depth);
    }
    if (kind == "text") {
        const geojson::Value* text = member(*payload, "text");
        if (!text) {
            error = context + ": text shape requires 'text'";
            return false;
        }
        if (text->type != geojson::Value::Type::String &&
            !validateStringOrExprNode(*text, context + ".text",
                                      data.expressionLimits, error)) {
            return false;
        }
        if (const geojson::Value* font = member(*payload, "fontPath")) {
            if (font->type != geojson::Value::Type::String &&
                !validateStringOrExprNode(*font, context + ".fontPath",
                                          data.expressionLimits, error)) {
                return false;
            }
        }
        return validateShapeFieldExpressions(*payload, context,
                                             data.expressionLimits, error, depth);
    }
    return validateShapeFieldExpressions(*payload, context,
                                         data.expressionLimits, error, depth);
}

struct FunctionNameSet {
    std::vector<std::string> names;
    bool contains(std::string_view name) const {
        return std::find(names.begin(), names.end(), name) != names.end();
    }
};

bool validateStepsBlock(const geojson::Value& node, const std::string& context,
                        const SceneProgramData& data, const FunctionNameSet& funcs,
                        bool inFunction, int loopDepth, std::string& error,
                        std::size_t depth);

bool validateStep(const geojson::Value& stepNode, const std::string& context,
                  const SceneProgramData& data, const FunctionNameSet& funcs,
                  bool inFunction, int loopDepth, std::string& error,
                  std::size_t depth) {
    if (!stepNode.isObject()) {
        error = context + ": step must be an object";
        return false;
    }
    std::string op;
    const geojson::Value* payload = nullptr;
    if (const geojson::Value* opNode = member(stepNode, "op")) {
        if (opNode->type != geojson::Value::Type::String) {
            error = context + ".op must be a string";
            return false;
        }
        op = opNode->string;
        payload = &stepNode;
    } else if (stepNode.object.size() == 1 && stepNode.object[0].second.isObject()) {
        op = stepNode.object[0].first;
        payload = &stepNode.object[0].second;
    } else {
        error = context + ": step is missing 'op'";
        return false;
    }
    static const char* const kOps[] = {
        "let", "set", "if", "for", "call", "return", "break", "continue",
        "stamp", "repeat", "emitInstances"
    };
    bool known = false;
    for (const char* candidate : kOps) {
        if (op == candidate) {
            known = true;
            break;
        }
    }
    if (!known) {
        error = context + ": unknown step op '" + op + "'";
        return false;
    }
    const geojson::Value& step = *payload;
    const std::string ctx = context + "(" + op + ")";

    auto validateLetLike = [&](bool requireName) {
        const geojson::Value* nameNode = member(step, "name");
        const geojson::Value* varsNode = member(step, "vars");
        const geojson::Value* exprNode = member(step, "expr");
        const geojson::Value* valueNode = member(step, "value");
        if (requireName && nameNode) {
            if (nameNode->type != geojson::Value::Type::String) {
                error = ctx + ".name must be a string";
                return false;
            }
            if (!validateVariableName(nameNode->string, ctx, error)) return false;
        }
        if (requireName && !nameNode && !varsNode) {
            error = ctx + " requires 'name' or 'vars'";
            return false;
        }
        if (exprNode && valueNode) {
            error = ctx + " cannot define both 'expr' and 'value'";
            return false;
        }
        if (exprNode) {
            if (exprNode->type != geojson::Value::Type::String) {
                error = ctx + ".expr must be a string";
                return false;
            }
            if (!compileSyntaxCheck(exprNode->string, data.expressionLimits,
                                    ctx + ".expr", error))
                return false;
        } else if (valueNode) {
            if (!validateValueNode(*valueNode, ctx + ".value",
                                   data.expressionLimits, error))
                return false;
        } else if (nameNode) {
            error = ctx + " requires 'expr' or 'value'";
            return false;
        }
        if (varsNode) {
            if (!checkObjectKeysUnique(*varsNode, ctx + ".vars", error))
                return false;
            for (const auto& [key, value] : varsNode->object) {
                if (!validateVariableName(key, ctx + ".vars", error)) return false;
                if (value.isObject() && member(value, "expr")) {
                    const geojson::Value* expr = member(value, "expr");
                    if (expr->type != geojson::Value::Type::String) {
                        error = ctx + ".vars." + key + ".expr must be a string";
                        return false;
                    }
                    if (!compileSyntaxCheck(expr->string, data.expressionLimits,
                                            ctx + ".vars." + key, error))
                        return false;
                } else if (isExprObject(value)) {
                    const geojson::Value* expr = member(value, "expr");
                    if (expr->type != geojson::Value::Type::String) {
                        error = ctx + ".vars." + key + ".expr must be a string";
                        return false;
                    }
                    if (!compileSyntaxCheck(expr->string, data.expressionLimits,
                                            ctx + ".vars." + key, error))
                        return false;
                } else {
                    ExpressionValue converted;
                    if (!jsonToExpressionValue(value, data.expressionLimits, 0,
                                               converted, error)) {
                        error = ctx + ".vars." + key + ": " + error;
                        return false;
                    }
                }
            }
        }
        return true;
    };

    if (op == "let") {
        if (!validateLetLike(true)) return false;
    } else if (op == "set") {
        const geojson::Value* nameNode = member(step, "name");
        if (!nameNode || nameNode->type != geojson::Value::Type::String) {
            error = ctx + " requires a string 'name'";
            return false;
        }
        if (!validateVariableName(nameNode->string, ctx, error)) return false;
        const geojson::Value* exprNode = member(step, "expr");
        const geojson::Value* valueNode = member(step, "value");
        if (exprNode && valueNode) {
            error = ctx + " cannot define both 'expr' and 'value'";
            return false;
        }
        if (exprNode) {
            if (exprNode->type != geojson::Value::Type::String) {
                error = ctx + ".expr must be a string";
                return false;
            }
            if (!compileSyntaxCheck(exprNode->string, data.expressionLimits,
                                    ctx + ".expr", error))
                return false;
        } else if (valueNode) {
            if (!validateValueNode(*valueNode, ctx + ".value",
                                   data.expressionLimits, error))
                return false;
        } else {
            error = ctx + " requires 'expr' or 'value'";
            return false;
        }
    } else if (op == "if") {
        const geojson::Value* cond = member(step, "cond");
        if (!cond) cond = member(step, "condition");
        if (!cond) {
            error = ctx + " requires 'cond'";
            return false;
        }
        if (cond->type == geojson::Value::Type::Bool) {
            // literal condition is valid
        } else if (cond->type == geojson::Value::Type::String) {
            if (!compileSyntaxCheck(cond->string, data.expressionLimits,
                                    ctx + ".cond", error))
                return false;
        } else if (isExprObject(*cond)) {
            const geojson::Value* expr = member(*cond, "expr");
            if (!expr || expr->type != geojson::Value::Type::String) {
                error = ctx + ".cond.expr must be a string";
                return false;
            }
            if (!compileSyntaxCheck(expr->string, data.expressionLimits,
                                    ctx + ".cond", error))
                return false;
        } else {
            error = ctx + ".cond must be a bool, expression string or {expr: ...}";
            return false;
        }
        const geojson::Value* thenNode = member(step, "then");
        if (!thenNode) thenNode = member(step, "body");
        if (!thenNode) {
            error = ctx + " requires a 'then' step array";
            return false;
        }
        if (!validateStepsBlock(*thenNode, ctx + ".then", data, funcs, inFunction,
                                loopDepth, error, depth + 1)) {
            return false;
        }
        if (const geojson::Value* elseNode = member(step, "else")) {
            if (!validateStepsBlock(*elseNode, ctx + ".else", data, funcs,
                                    inFunction, loopDepth, error, depth + 1)) {
                return false;
            }
        }
    } else if (op == "for") {
        const geojson::Value* varNode = member(step, "var");
        if (!varNode) varNode = member(step, "index");
        if (!varNode || varNode->type != geojson::Value::Type::String) {
            error = ctx + " requires a string 'var'";
            return false;
        }
        if (!validateVariableName(varNode->string, ctx, error)) return false;
        for (const char* key : {"from", "to"}) {
            const geojson::Value* node = member(step, key);
            if (!node) {
                error = ctx + " requires '" + std::string(key) + "'";
                return false;
            }
            if (!validateNumericNode(*node, ctx + "." + key, data.expressionLimits,
                                     error)) {
                return false;
            }
        }
        if (const geojson::Value* stepSizeNode = member(step, "step")) {
            if (!validateNumericNode(*stepSizeNode, ctx + ".step",
                                     data.expressionLimits, error)) {
                return false;
            }
        }
        const geojson::Value* body = member(step, "body");
        if (!body) {
            error = ctx + " requires a 'body'";
            return false;
        }
        if (!validateStepsBlock(*body, ctx + ".body", data, funcs, inFunction,
                                loopDepth + 1, error, depth + 1)) {
            return false;
        }
    } else if (op == "call") {
        const geojson::Value* nameNode = member(step, "name");
        if (!nameNode || nameNode->type != geojson::Value::Type::String) {
            error = ctx + " requires a string 'name'";
            return false;
        }
        if (!funcs.contains(nameNode->string)) {
            error = ctx + ": unknown function '" + nameNode->string + "'";
            return false;
        }
        if (const geojson::Value* args = member(step, "args")) {
            if (!args->isArray()) {
                error = ctx + ".args must be an array";
                return false;
            }
            for (std::size_t i = 0; i < args->array.size(); ++i) {
                if (!validateOperandNode(args->array[i],
                                         ctx + ".args[" + std::to_string(i) + "]",
                                         data.expressionLimits, error)) {
                    return false;
                }
            }
        }
    } else if (op == "return") {
        const geojson::Value* exprNode = member(step, "expr");
        const geojson::Value* valueNode = member(step, "value");
        if (exprNode && valueNode) {
            error = ctx + " cannot define both 'expr' and 'value'";
            return false;
        }
        if (exprNode) {
            if (exprNode->type != geojson::Value::Type::String) {
                error = ctx + ".expr must be a string";
                return false;
            }
            if (!compileSyntaxCheck(exprNode->string, data.expressionLimits,
                                    ctx + ".expr", error))
                return false;
        } else if (valueNode) {
            if (!validateValueNode(*valueNode, ctx + ".value",
                                   data.expressionLimits, error))
                return false;
        }
        (void)inFunction;
    } else if (op == "break" || op == "continue") {
        if (loopDepth <= 0) {
            error = ctx + " is only valid inside a for loop";
            return false;
        }
    } else if (op == "stamp") {
        const geojson::Value* shape = member(step, "shape");
        if (!shape) {
            error = ctx + " requires 'shape'";
            return false;
        }
        if (!validateShapeNode(*shape, data, ctx + ".shape", error)) return false;
        if (const geojson::Value* layer = member(step, "layer")) {
            if (!validateStringOrExprNode(*layer, ctx + ".layer",
                                          data.expressionLimits, error))
                return false;
        }
        if (const geojson::Value* material = member(step, "material")) {
            if (material->type == geojson::Value::Type::String) {
                const bool exists =
                    std::any_of(data.materials.begin(), data.materials.end(),
                                [&](const SceneProgramMaterialData& m) {
                                    return m.name == material->string;
                                });
                if (!exists) {
                    error = ctx + ": unknown material '" + material->string + "'";
                    return false;
                }
            } else if (material->type == geojson::Value::Type::Number) {
                double number = 0.0;
                if (!finiteNumber(*material, number)) {
                    error = ctx + ": non-finite material index";
                    return false;
                }
            } else if (isExprObject(*material)) {
                if (!validateStringOrExprNode(*material, ctx + ".material",
                                              data.expressionLimits, error))
                    return false;
            } else if (material->isObject()) {
                for (const char* key : {"base", "index", "procedural", "hsv",
                                        "impostorTint"}) {
                    if (const geojson::Value* node = member(*material, key)) {
                        if (key == std::string("procedural")) {
                            if (node->type != geojson::Value::Type::Bool &&
                                !validateOperandNode(*node, ctx + ".material." + key,
                                                     data.expressionLimits, error)) {
                                return false;
                            }
                        } else if (!validateOperandNode(*node,
                                                        ctx + ".material." + key,
                                                        data.expressionLimits,
                                                        error)) {
                            return false;
                        }
                    }
                }
            } else {
                error = ctx + ".material must be a name, object or expression";
                return false;
            }
        }
        for (const char* key : {"tile", "minSize", "simplifier", "sdfBias"}) {
            if (const geojson::Value* node = member(step, key)) {
                if (!validateNumericNode(*node, ctx + "." + key,
                                         data.expressionLimits, error)) {
                    return false;
                }
            }
        }
        if (const geojson::Value* label = member(step, "label")) {
            if (!validateStringOrExprNode(*label, ctx + ".label",
                                          data.expressionLimits, error))
                return false;
        }
        if (const geojson::Value* operation = member(step, "operation")) {
            if (!validateStringOrExprNode(*operation, ctx + ".operation",
                                          data.expressionLimits, error))
                return false;
            if (operation->type == geojson::Value::Type::String &&
                operation->string != "add" && operation->string != "delete" &&
                operation->string != "subtract" && operation->string != "remove") {
                error = ctx + ".operation must be 'add' or 'delete'";
                return false;
            }
        }
    } else if (op == "repeat" || op == "emitInstances") {
        if (op == "repeat") {
            const geojson::Value* shape = member(step, "shape");
            if (!shape) shape = member(step, "model");
            if (!shape) {
                error = ctx + " requires 'shape' or 'model'";
                return false;
            }
            if (!validateShapeNode(*shape, data, ctx + ".shape", error))
                return false;
            if (const geojson::Value* operation = member(step, "operation")) {
                if (!validateStringOrExprNode(*operation, ctx + ".operation",
                                              data.expressionLimits, error))
                    return false;
                if (operation->type == geojson::Value::Type::String &&
                    operation->string != "add" && operation->string != "delete" &&
                    operation->string != "subtract" && operation->string != "remove") {
                    error = ctx + ".operation must be 'add' or 'delete'";
                    return false;
                }
            }
        }
        if (const geojson::Value* layer = member(step, "layer")) {
            if (!validateStringOrExprNode(*layer, ctx + ".layer",
                                          data.expressionLimits, error))
                return false;
        }
        const geojson::Value* count = member(step, "count");
        if (!count) count = member(step, "counts");
        if (!count) {
            error = ctx + " requires 'count'";
            return false;
        }
        if (!validateOperandNode(*count, ctx + ".count", data.expressionLimits,
                                 error))
            return false;
        for (const char* key : {"spacing", "origin"}) {
            if (const geojson::Value* node = member(step, key)) {
                if (!validateOperandNode(*node, ctx + "." + key,
                                         data.expressionLimits, error)) {
                    return false;
                }
            }
        }
        if (!member(step, "spacing")) {
            error = ctx + " requires 'spacing'";
            return false;
        }
        if (const geojson::Value* transform = member(step, "transform")) {
            if (!transform->isObject()) {
                error = ctx + ".transform must be an object";
                return false;
            }
            for (const auto& [key, value] : transform->object) {
                if (!validateOperandNode(value, ctx + ".transform." + key,
                                         data.expressionLimits, error)) {
                    return false;
                }
            }
        }
        if (const geojson::Value* material = member(step, "material")) {
            if (material->type == geojson::Value::Type::String) {
                const bool exists =
                    std::any_of(data.materials.begin(), data.materials.end(),
                                [&](const SceneProgramMaterialData& m) {
                                    return m.name == material->string;
                                });
                if (!exists) {
                    error = ctx + ": unknown material '" + material->string + "'";
                    return false;
                }
            } else if (!validateOperandNode(*material, ctx + ".material",
                                            data.expressionLimits, error)) {
                return false;
            }
        }
        for (const char* key : {"tile", "minSize", "simplifier", "sdfBias"}) {
            if (const geojson::Value* node = member(step, key)) {
                if (!validateNumericNode(*node, ctx + "." + key,
                                         data.expressionLimits, error)) {
                    return false;
                }
            }
        }
        if (const geojson::Value* label = member(step, "label")) {
            if (!validateStringOrExprNode(*label, ctx + ".label",
                                          data.expressionLimits, error))
                return false;
        }
        const geojson::Value* impostor = member(step, "impostor");
        if (op == "emitInstances" && !impostor) {
            error = ctx + " requires 'impostor'";
            return false;
        }
        if (impostor) {
            if (!impostor->isObject()) {
                error = ctx + ".impostor must be an object";
                return false;
            }
            const geojson::Value* definition = member(*impostor, "definition");
            if (!definition) definition = member(*impostor, "name");
            if (!definition || definition->type != geojson::Value::Type::String) {
                error = ctx + ".impostor requires 'definition' or 'name'";
                return false;
            }
            const SceneProgramImpostorData* found = nullptr;
            for (const SceneProgramImpostorData& def : data.impostors) {
                if (def.name == definition->string) {
                    found = &def;
                    break;
                }
            }
            if (!found) {
                error = ctx + ": unknown impostor definition '" +
                        definition->string + "'";
                return false;
            }
            if (const geojson::Value* layerNode = member(step, "layer")) {
                if (layerNode->type == geojson::Value::Type::String &&
                    layerNode->string != found->layer) {
                    error = ctx + ": repeat layer '" + layerNode->string +
                            "' does not match impostor definition layer '" +
                            found->layer + "'";
                    return false;
                }
            }
            for (const auto& [key, value] : impostor->object) {
                if (key == "definition" || key == "name") continue;
                if (!validateOperandNode(value, ctx + ".impostor." + key,
                                         data.expressionLimits, error)) {
                    return false;
                }
            }
        }
    }
    return true;
}

bool validateStepsBlock(const geojson::Value& node, const std::string& context,
                        const SceneProgramData& data, const FunctionNameSet& funcs,
                        bool inFunction, int loopDepth, std::string& error,
                        std::size_t depth) {
    if (depth > data.expressionLimits.maxParseDepth) {
        error = context + ": step nesting too deep";
        return false;
    }
    if (node.isObject()) {
        return validateStep(node, context, data, funcs, inFunction, loopDepth,
                            error, depth + 1);
    }
    if (!node.isArray()) {
        error = context + " must be an array of steps";
        return false;
    }
    for (std::size_t i = 0; i < node.array.size(); ++i) {
        if (!validateStep(node.array[i],
                          context + "[" + std::to_string(i) + "]", data, funcs,
                          inFunction, loopDepth, error, depth + 1)) {
            return false;
        }
    }
    return true;
}

} // namespace

SceneProgram::SceneProgram() : error_("no scene program loaded") {}

SceneProgram SceneProgram::parse(const geojson::Value& programNode,
                                 std::string* error) {
    auto data = std::make_shared<SceneProgramData>();
    auto fail = [&](const std::string& message) -> SceneProgram {
        data->valid = false;
        data->error = message;
        SceneProgram result;
        result.data_ = data;
        result.error_ = message;
        if (error) *error = message;
        return result;
    };

    if (!programNode.isObject()) {
        return fail("sceneConfiguration.program must be an object");
    }
    std::string localError;
    if (!checkObjectKeysUnique(programNode, "program", localError)) {
        return fail(localError);
    }
    data->raw = programNode;

    // Limits first, so expression syntax validation uses the authored bounds.
    if (const geojson::Value* limitsNode = member(programNode, "limits")) {
        if (!limitsNode->isObject()) return fail("program.limits must be an object");
        if (!checkObjectKeysUnique(*limitsNode, "program.limits", localError))
            return fail(localError);
        auto readLimit = [&](const char* key, std::size_t& out,
                             bool positive) -> bool {
            const geojson::Value* node = member(*limitsNode, key);
            if (!node) return true;
            double value = 0.0;
            long long integer = 0;
            if (!finiteNumber(*node, value) || !exactIntegerValue(value, integer) ||
                integer < 0 || (positive && integer <= 0)) {
                localError = std::string("program.limits.") + key +
                             " must be a " + (positive ? "positive" : "non-negative") +
                             " integer";
                return false;
            }
            out = static_cast<std::size_t>(integer);
            return true;
        };
        if (!readLimit("maxParseDepth", data->expressionLimits.maxParseDepth, true) ||
            !readLimit("maxParseNodes", data->expressionLimits.maxParseNodes, true) ||
            !readLimit("maxEvalDepth", data->expressionLimits.maxEvalDepth, true) ||
            !readLimit("maxEvalSteps", data->expressionLimits.maxEvalSteps, true) ||
            !readLimit("maxCallDepth", data->expressionLimits.maxCallDepth, true) ||
            !readLimit("maxArrayLength", data->expressionLimits.maxArrayLength, true) ||
            !readLimit("maxLoopIterations", data->maxLoopIterations, false) ||
            !readLimit("maxStamps", data->maxStamps, false) ||
            !readLimit("maxInstances", data->maxInstances, false)) {
            return fail(localError);
        }
    }

    // Root octree cube.
    const geojson::Value* root = member(programNode, "root");
    if (!root || !root->isObject()) {
        return fail("program.root is required and must be an object");
    }
    if (!checkObjectKeysUnique(*root, "program.root", localError))
        return fail(localError);
    const geojson::Value* rootMin = member(*root, "min");
    const geojson::Value* rootLength = member(*root, "length");
    if (!rootMin || !rootMin->isArray() || rootMin->array.size() != 3) {
        return fail("program.root.min must be an array of 3 numbers");
    }
    for (int i = 0; i < 3; ++i) {
        double value = 0.0;
        if (!finiteNumber(rootMin->array[static_cast<std::size_t>(i)], value)) {
            return fail("program.root.min must contain finite numbers");
        }
        data->rootMin[i] = static_cast<float>(value);
    }
    double rootLengthValue = 0.0;
    if (!rootLength || !finiteNumber(*rootLength, rootLengthValue) ||
        rootLengthValue <= 0.0) {
        return fail("program.root.length must be a positive finite number");
    }
    if (rootLengthValue > 1.0e7) {
        return fail("program.root.length exceeds supported range");
    }
    data->rootLength = static_cast<float>(rootLengthValue);

    // Default detail policy matches the Football Stadium detail-bucket table.
    data->detailBuckets = {
        {0.12, true, 0.12}, {0.36, true, 0.05}, {0.62, true, 0.12},
        {0.95, true, 0.22}, {1.70, true, 0.40}, {2.20, true, 0.80},
        {3.50, true, 1.50}, {6.50, true, 3.00}, {0.0, false, 8.0}};
    data->thicknessBuckets = {
        {7.0, 8.0}, {3.4, 3.0}, {1.7, 1.5}, {0.42, 0.40},
        {0.20, 0.22}, {0.10, 0.12}, {0.0, 0.05}};

    // Defaults.
    if (const geojson::Value* defaults = member(programNode, "defaults")) {
        if (!defaults->isObject()) return fail("program.defaults must be an object");
        if (!checkObjectKeysUnique(*defaults, "program.defaults", localError))
            return fail(localError);
        auto readFinite = [&](const char* key, double& out, double minValue,
                              const char* rangeText) -> bool {
            const geojson::Value* node = member(*defaults, key);
            if (!node) return true;
            double value = 0.0;
            if (!finiteNumber(*node, value) || value < minValue) {
                localError = std::string("program.defaults.") + key + " must be " +
                             rangeText;
                return false;
            }
            out = value;
            return true;
        };
        if (const geojson::Value* layer = member(*defaults, "layer")) {
            if (layer->type != geojson::Value::Type::String ||
                layer->string.empty()) {
                return fail("program.defaults.layer must be a non-empty string");
            }
            data->defaultLayer = layer->string;
        }
        if (!readFinite("simplifier", data->simplifier, 0.0,
                        "a non-negative finite number") ||
            !readFinite("painterScale", data->painterScale, 0.0,
                        "a non-negative finite number") ||
            !readFinite("sdfBias", data->sdfBias, 0.0,
                        "a non-negative finite number") ||
            !readFinite("tile", data->defaultTile, 0.0,
                        "a non-negative finite number")) {
            return fail(localError);
        }
        if (data->painterScale <= 0.0 || data->defaultTile <= 0.0) {
            return fail("program.defaults.painterScale and defaults.tile must be positive");
        }
        if (const geojson::Value* material = member(*defaults, "material")) {
            if (material->type != geojson::Value::Type::String ||
                material->string.empty()) {
                return fail("program.defaults.material must be a non-empty string");
            }
            data->hasDefaultMaterial = true;
            data->defaultMaterial = material->string;
        }
        if (const geojson::Value* buckets = member(*defaults, "detailBuckets")) {
            if (!buckets->isArray() || buckets->array.empty()) {
                return fail("program.defaults.detailBuckets must be a non-empty array");
            }
            std::vector<SceneProgramDetailBucket> parsed;
            for (std::size_t i = 0; i < buckets->array.size(); ++i) {
                const geojson::Value& item = buckets->array[i];
                SceneProgramDetailBucket bucket;
                const std::string ctx = "program.defaults.detailBuckets[" +
                                        std::to_string(i) + "]";
                if (item.isObject()) {
                    if (!checkObjectKeysUnique(item, ctx, localError))
                        return fail(localError);
                    if (const geojson::Value* maxNode = member(item, "max")) {
                        if (!finiteNumber(*maxNode, bucket.maxRequested)) {
                            return fail(ctx + ".max must be a finite number");
                        }
                        bucket.hasMax = true;
                    }
                    const geojson::Value* minNode = member(item, "minSize");
                    if (!minNode || !finiteNumber(*minNode, bucket.minSize) ||
                        bucket.minSize <= 0.0) {
                        return fail(ctx + ".minSize must be a positive finite number");
                    }
                } else if (item.isArray() && item.array.size() == 2) {
                    if (!finiteNumber(item.array[0], bucket.maxRequested) ||
                        !finiteNumber(item.array[1], bucket.minSize) ||
                        bucket.minSize <= 0.0) {
                        return fail(ctx + " must contain finite max/minSize numbers");
                    }
                    bucket.hasMax = true;
                } else {
                    return fail(ctx + " must be an object or [max, minSize]");
                }
                if (!bucket.hasMax && i + 1 != buckets->array.size()) {
                    return fail(ctx + ": only the last detail bucket may omit 'max'");
                }
                parsed.push_back(bucket);
            }
            data->detailBuckets = std::move(parsed);
        }
        if (const geojson::Value* buckets = member(*defaults, "thicknessBuckets")) {
            if (!buckets->isArray() || buckets->array.empty()) {
                return fail("program.defaults.thicknessBuckets must be a non-empty array");
            }
            std::vector<SceneProgramThicknessBucket> parsed;
            for (std::size_t i = 0; i < buckets->array.size(); ++i) {
                const geojson::Value& item = buckets->array[i];
                SceneProgramThicknessBucket bucket;
                const std::string ctx = "program.defaults.thicknessBuckets[" +
                                        std::to_string(i) + "]";
                if (item.isObject()) {
                    if (!checkObjectKeysUnique(item, ctx, localError))
                        return fail(localError);
                    const geojson::Value* minNode = member(item, "min");
                    if (!minNode) minNode = member(item, "minThickness");
                    const geojson::Value* sizeNode = member(item, "minSize");
                    if (!minNode || !finiteNumber(*minNode, bucket.minThickness) ||
                        !sizeNode || !finiteNumber(*sizeNode, bucket.minSize) ||
                        bucket.minSize <= 0.0) {
                        return fail(ctx +
                                    " requires finite 'min' and positive 'minSize'");
                    }
                } else if (item.isArray() && item.array.size() == 2) {
                    if (!finiteNumber(item.array[0], bucket.minThickness) ||
                        !finiteNumber(item.array[1], bucket.minSize) ||
                        bucket.minSize <= 0.0) {
                        return fail(ctx +
                                    " must contain finite min/minSize numbers");
                    }
                } else {
                    return fail(ctx + " must be an object or [min, minSize]");
                }
                parsed.push_back(bucket);
            }
            data->thicknessBuckets = std::move(parsed);
        }
    }

    // Constants.
    data->constants = ExpressionValue::record({});
    if (const geojson::Value* constants = member(programNode, "constants")) {
        if (!constants->isObject()) return fail("program.constants must be an object");
        if (!checkObjectKeysUnique(*constants, "program.constants", localError))
            return fail(localError);
        ExpressionValue::Record fields;
        for (const auto& [name, value] : constants->object) {
            if (!validateVariableName(name, "program.constants", localError)) {
                return fail(localError);
            }
            ExpressionValue converted;
            if (!jsonToExpressionValue(value, data->expressionLimits, 0, converted,
                                       localError)) {
                return fail("program.constants." + name + ": " + localError);
            }
            fields.emplace_back(name, std::move(converted));
        }
        data->constants = ExpressionValue::record(std::move(fields));
    }

    // Materials.
    if (const geojson::Value* materials = member(programNode, "materials")) {
        if (!materials->isObject()) return fail("program.materials must be an object");
        if (!checkObjectKeysUnique(*materials, "program.materials", localError))
            return fail(localError);
        for (const auto& [name, node] : materials->object) {
            if (name.empty()) return fail("program.materials has an empty name");
            if (!node.isObject()) {
                return fail("program.materials." + name + " must be an object");
            }
            if (!checkObjectKeysUnique(node, "program.materials." + name,
                                       localError)) {
                return fail(localError);
            }
            SceneProgramMaterialData material;
            material.name = name;
            const geojson::Value* baseNode = member(node, "base");
            if (!baseNode) baseNode = member(node, "index");
            if (!baseNode) {
                return fail("program.materials." + name + " requires 'base'");
            }
            double baseValue = 0.0;
            long long baseInteger = 0;
            if (!finiteNumber(*baseNode, baseValue) ||
                !exactIntegerValue(baseValue, baseInteger) || baseInteger < 0 ||
                baseInteger > 0x7fffffffLL) {
                return fail("program.materials." + name +
                            ".base must be a non-negative integer");
            }
            material.base = static_cast<int>(baseInteger);
            if (const geojson::Value* procedural = member(node, "procedural")) {
                if (procedural->type != geojson::Value::Type::Bool) {
                    return fail("program.materials." + name +
                                ".procedural must be a bool");
                }
                material.procedural = procedural->boolean;
            }
            if (const geojson::Value* hsv = member(node, "hsv")) {
                if (!hsv->isArray() || hsv->array.size() != 3) {
                    return fail("program.materials." + name +
                                ".hsv must be an array of 3 numbers");
                }
                for (int i = 0; i < 3; ++i) {
                    double component = 0.0;
                    if (!finiteNumber(hsv->array[static_cast<std::size_t>(i)],
                                      component)) {
                        return fail("program.materials." + name +
                                    ".hsv must contain finite numbers");
                    }
                    material.hsv[i] = static_cast<float>(component);
                }
            }
            if (const geojson::Value* tint = member(node, "impostorTint")) {
                if (!tint->isArray() || tint->array.size() != 3) {
                    return fail("program.materials." + name +
                                ".impostorTint must be an array of 3 numbers");
                }
                for (int i = 0; i < 3; ++i) {
                    double component = 0.0;
                    if (!finiteNumber(tint->array[static_cast<std::size_t>(i)],
                                      component)) {
                        return fail("program.materials." + name +
                                    ".impostorTint must contain finite numbers");
                    }
                    material.impostorTint[i] = static_cast<float>(component);
                }
                material.hasImpostorTint = true;
            }
            if (const geojson::Value* rainbow = member(node, "contourRainbow")) {
                if (!rainbow->isObject()) {
                    return fail("program.materials." + name +
                                ".contourRainbow must be an object");
                }
                if (!checkObjectKeysUnique(*rainbow,
                                           "program.materials." + name +
                                               ".contourRainbow",
                                           localError)) {
                    return fail(localError);
                }
                ContourRainbowConfig config;
                auto readNumberField = [&](const char* key, float& target,
                                           bool required) -> bool {
                    const geojson::Value* field = member(*rainbow, key);
                    if (!field) {
                        if (required) {
                            localError = "program.materials." + name +
                                         ".contourRainbow." + key +
                                         " is required";
                            return false;
                        }
                        return true;
                    }
                    double value = 0.0;
                    if (!finiteNumber(*field, value)) {
                        localError = "program.materials." + name +
                                     ".contourRainbow." + key +
                                     " must be a finite number";
                        return false;
                    }
                    target = static_cast<float>(value);
                    return true;
                };
                auto readVec2Field = [&](const char* key, glm::vec2& target,
                                         bool required) -> bool {
                    const geojson::Value* field = member(*rainbow, key);
                    if (!field) {
                        if (required) {
                            localError = "program.materials." + name +
                                         ".contourRainbow." + key +
                                         " is required";
                            return false;
                        }
                        return true;
                    }
                    if (!field->isArray() || field->array.size() != 2) {
                        localError = "program.materials." + name +
                                     ".contourRainbow." + key +
                                     " must be an array of 2 numbers";
                        return false;
                    }
                    for (int i = 0; i < 2; ++i) {
                        double component = 0.0;
                        if (!finiteNumber(field->array[static_cast<std::size_t>(i)],
                                          component)) {
                            localError = "program.materials." + name +
                                         ".contourRainbow." + key +
                                         " must contain finite numbers";
                            return false;
                        }
                        target[i] = static_cast<float>(component);
                    }
                    return true;
                };
                if (!readVec2Field("center", config.center, false) ||
                    !readVec2Field("halfExtents", config.halfExtents, true) ||
                    !readNumberField("cornerRadius", config.cornerRadius,
                                     true) ||
                    !readNumberField("hueOffsetDegrees",
                                     config.hueOffsetDegrees, false) ||
                    !readNumberField("sourceBaseHueDegrees",
                                     config.sourceBaseHueDegrees, false) ||
                    !readNumberField("brushSaturation",
                                     config.brushSaturation, false) ||
                    !readNumberField("brushValue", config.brushValue, false) ||
                    !readNumberField("impostorSaturation",
                                     config.impostorSaturation, false) ||
                    !readNumberField("impostorValue", config.impostorValue,
                                     false)) {
                    return fail(localError);
                }
                if (!(config.halfExtents.x > 0.0f) ||
                    !(config.halfExtents.y > 0.0f)) {
                    return fail("program.materials." + name +
                                ".contourRainbow.halfExtents must be positive");
                }
                if (config.cornerRadius < 0.0f ||
                    config.cornerRadius >
                        std::min(config.halfExtents.x, config.halfExtents.y)) {
                    return fail("program.materials." + name +
                                ".contourRainbow.cornerRadius is out of range");
                }
                if (config.brushSaturation < 0.0f ||
                    config.brushValue < 0.0f ||
                    config.impostorSaturation < 0.0f ||
                    config.impostorValue < 0.0f) {
                    return fail("program.materials." + name +
                                ".contourRainbow tint parameters must be "
                                "non-negative");
                }
                material.hasContourRainbow = true;
                material.contourRainbow = config;
            }
            data->materials.push_back(std::move(material));
        }
    }

    // Brushes.
    if (const geojson::Value* brushes = member(programNode, "brushes")) {
        if (!brushes->isObject()) return fail("program.brushes must be an object");
        if (!checkObjectKeysUnique(*brushes, "program.brushes", localError))
            return fail(localError);
        for (const auto& [name, node] : brushes->object) {
            if (name.empty()) return fail("program.brushes has an empty name");
            BrushEntry entry;
            std::string brushError;
            if (!brushEntryFromJson(node, entry, &brushError)) {
                return fail("program.brushes." + name + ": " + brushError);
            }
            if (entry.useComposite) {
                const CompositeBrushValidation validation =
                    validateCompositeBrush(entry.composite);
                if (!validation.valid) {
                    return fail("program.brushes." + name +
                                ": invalid composite: " + validation.message);
                }
                const CompiledCompositeBrush compiled =
                    compileCompositeBrush(entry.composite);
                if (!compiled.valid) {
                    return fail("program.brushes." + name +
                                ": composite failed to compile");
                }
            }
            data->brushes.push_back({name, std::move(entry)});
        }
    }

    // Functions (collect names first, then validate bodies so calls can refer
    // to any function declared in the map).
    if (const geojson::Value* functions = member(programNode, "functions")) {
        if (!functions->isObject()) {
            return fail("program.functions must be an object");
        }
        if (!checkObjectKeysUnique(*functions, "program.functions", localError))
            return fail(localError);
        FunctionNameSet tempNames;
        for (const auto& [name, node] : functions->object) {
            if (!ExpressionEvaluator::isValidIdentifier(name)) {
                return fail("program.functions: invalid function name '" + name + "'");
            }
            if (ExpressionEvaluator::isReservedWord(name) ||
                ExpressionEvaluator::isBuiltinFunction(name) ||
                name == "resolvedDetail" || name == "thicknessDetail") {
                return fail("program.functions: '" + name +
                            "' conflicts with a built-in/reserved function name");
            }
            if (!node.isObject()) {
                return fail("program.functions." + name + " must be an object");
            }
            if (!checkObjectKeysUnique(node, "program.functions." + name,
                                       localError)) {
                return fail(localError);
            }
            SceneProgramFunctionData fn;
            fn.name = name;
            if (const geojson::Value* params = member(node, "params")) {
                if (!params->isArray()) {
                    return fail("program.functions." + name +
                                ".params must be an array");
                }
                for (const geojson::Value& param : params->array) {
                    if (param.type != geojson::Value::Type::String) {
                        return fail("program.functions." + name +
                                    ".params must contain strings");
                    }
                    if (!ExpressionEvaluator::isValidIdentifier(param.string) ||
                        ExpressionEvaluator::isReservedWord(param.string)) {
                        return fail("program.functions." + name +
                                    ": invalid parameter name '" + param.string +
                                    "'");
                    }
                    for (const std::string& existing : fn.params) {
                        if (existing == param.string) {
                            return fail("program.functions." + name +
                                        ": duplicate parameter '" + param.string +
                                        "'");
                        }
                    }
                    fn.params.push_back(param.string);
                }
            }
            const geojson::Value* expr = member(node, "expr");
            const geojson::Value* steps = member(node, "steps");
            if (expr && steps) {
                return fail("program.functions." + name +
                            " cannot define both 'expr' and 'steps'");
            }
            if (!expr && !steps) {
                return fail("program.functions." + name +
                            " must define 'expr' or 'steps'");
            }
            if (expr) {
                if (expr->type != geojson::Value::Type::String) {
                    return fail("program.functions." + name +
                                ".expr must be a string");
                }
                if (!compileSyntaxCheck(expr->string, data->expressionLimits,
                                        "program.functions." + name + ".expr",
                                        localError)) {
                    return fail(localError);
                }
                fn.expressionBody = true;
                fn.expression = expr->string;
                fn.steps = arrayNode();
            } else {
                if (!steps->isArray()) {
                    return fail("program.functions." + name +
                                ".steps must be an array");
                }
                fn.expressionBody = false;
                fn.steps = *steps;
            }
            data->functions.push_back(std::move(fn));
            tempNames.names.push_back(name);
        }
    }
    FunctionNameSet functionNames;
    for (const SceneProgramFunctionData& fn : data->functions) {
        functionNames.names.push_back(fn.name);
    }

    // Steps.
    data->steps = arrayNode();
    if (const geojson::Value* steps = member(programNode, "steps")) {
        if (!steps->isArray()) return fail("program.steps must be an array");
        data->steps = *steps;
        data->stepsPresent = true;
    }

    // Impostor definitions.
    if (const geojson::Value* impostors = member(programNode, "impostors")) {
        std::vector<std::pair<std::string, geojson::Value>> entries;
        if (impostors->isObject()) {
            if (!checkObjectKeysUnique(*impostors, "program.impostors",
                                       localError)) {
                return fail(localError);
            }
            for (const auto& [name, node] : impostors->object) {
                entries.emplace_back(name, node);
            }
        } else if (impostors->isArray()) {
            for (std::size_t i = 0; i < impostors->array.size(); ++i) {
                const geojson::Value& node = impostors->array[i];
                if (!node.isObject()) {
                    return fail("program.impostors[" + std::to_string(i) +
                                "] must be an object");
                }
                const geojson::Value* name = member(node, "name");
                if (!name || name->type != geojson::Value::Type::String ||
                    name->string.empty()) {
                    return fail("program.impostors[" + std::to_string(i) +
                                "] requires a string 'name'");
                }
                entries.emplace_back(name->string, node);
            }
        } else {
            return fail("program.impostors must be an object or array");
        }
        for (const auto& [name, node] : entries) {
            if (name.empty()) return fail("program.impostors has an empty name");
            for (const SceneProgramImpostorData& existing : data->impostors) {
                if (existing.name == name) {
                    return fail("program.impostors: duplicate definition '" +
                                name + "'");
                }
            }
            if (!node.isObject()) {
                return fail("program.impostors." + name + " must be an object");
            }
            if (!checkObjectKeysUnique(node, "program.impostors." + name,
                                       localError)) {
                return fail(localError);
            }
            SceneProgramImpostorData def;
            def.name = name;
            const geojson::Value* layer = member(node, "layer");
            if (!layer || layer->type != geojson::Value::Type::String ||
                layer->string.empty()) {
                return fail("program.impostors." + name +
                            " requires a non-empty string 'layer'");
            }
            def.layer = layer->string;
            for (const SceneProgramImpostorData& existing : data->impostors) {
                if (existing.layer == def.layer) {
                    return fail("program.impostors: definitions '" + existing.name +
                                "' and '" + name + "' both target layer '" +
                                def.layer + "' (one impostor asset per layer)");
                }
            }
            const geojson::Value* model = member(node, "model");
            if (!model) {
                return fail("program.impostors." + name + " requires 'model'");
            }
            if (!validateShapeNode(*model, *data,
                                   "program.impostors." + name + ".model",
                                   localError)) {
                return fail(localError);
            }
            def.model = *model;
            const geojson::Value* boundsMin = member(node, "boundsMin");
            const geojson::Value* boundsMax = member(node, "boundsMax");
            if (!boundsMin || !boundsMax) {
                return fail("program.impostors." + name +
                            " requires 'boundsMin' and 'boundsMax'");
            }
            if (!validateVecNode(*boundsMin, 3,
                                 "program.impostors." + name + ".boundsMin",
                                 data->expressionLimits, localError) ||
                !validateVecNode(*boundsMax, 3,
                                 "program.impostors." + name + ".boundsMax",
                                 data->expressionLimits, localError)) {
                return fail(localError);
            }
            def.boundsMin = *boundsMin;
            def.boundsMax = *boundsMax;
            if (const geojson::Value* albedo = member(node, "linearAlbedo")) {
                if (!validateVecNode(*albedo, 3,
                                     "program.impostors." + name + ".linearAlbedo",
                                     data->expressionLimits, localError)) {
                    return fail(localError);
                }
                def.linearAlbedo = *albedo;
            } else {
                def.linearAlbedo = arrayNode({0.8, 0.8, 0.8});
            }
            auto optionalField = [&](const char* key, geojson::Value fallback,
                                     geojson::Value& out) -> bool {
                const geojson::Value* value = member(node, key);
                if (!value) {
                    out = std::move(fallback);
                    return true;
                }
                if (!validateOperandNode(*value,
                                         "program.impostors." + name + "." + key,
                                         data->expressionLimits, localError)) {
                    return false;
                }
                out = *value;
                return true;
            };
            if (!optionalField("seed", numberNode(0.0), def.seed) ||
                !optionalField("maxSteps", numberNode(56.0), def.maxSteps) ||
                !optionalField("surfaceEpsilon", numberNode(0.004),
                               def.surfaceEpsilon) ||
                !optionalField("tileResolution", numberNode(128.0),
                               def.tileResolution) ||
                !optionalField("handoffDistance", numberNode(0.0),
                               def.handoffDistance)) {
                return fail(localError);
            }
            data->impostors.push_back(std::move(def));
        }
    }

    // Validate function bodies and top-level steps after functions/impostors/
    // brushes/materials are all known.
    for (const SceneProgramFunctionData& fn : data->functions) {
        if (fn.expressionBody) continue;
        if (!validateStepsBlock(fn.steps, "program.functions." + fn.name, *data,
                                functionNames, true, 0, localError, 0)) {
            return fail(localError);
        }
    }
    if (!validateStepsBlock(data->steps, "program.steps", *data, functionNames,
                            false, 0, localError, 0)) {
        return fail(localError);
    }

    // graphicsPolicy.
    if (const geojson::Value* policy = member(programNode, "graphicsPolicy")) {
        if (!policy->isObject()) {
            return fail("program.graphicsPolicy must be an object");
        }
        if (!checkObjectKeysUnique(*policy, "program.graphicsPolicy", localError))
            return fail(localError);
        ExpressionValue converted;
        if (!jsonToExpressionValue(*policy, data->expressionLimits, 0, converted,
                                   localError)) {
            return fail("program.graphicsPolicy: " + localError);
        }
        data->hasGraphicsPolicy = true;
        data->graphicsPolicy = *policy;
    }

    // proceduralMaterialBases (top-level or inside graphicsPolicy).
    const geojson::Value* basesNode = member(programNode, "proceduralMaterialBases");
    if (!basesNode && data->hasGraphicsPolicy) {
        basesNode = member(data->graphicsPolicy, "proceduralMaterialBases");
    }
    if (basesNode) {
        if (!basesNode->isArray()) {
            return fail("program.proceduralMaterialBases must be an array");
        }
        for (const geojson::Value& item : basesNode->array) {
            double value = 0.0;
            long long integer = 0;
            if (!finiteNumber(item, value) ||
                !exactIntegerValue(value, integer) || integer < 0 ||
                integer > 0x7fffffffLL) {
                return fail("program.proceduralMaterialBases must contain "
                            "non-negative integers");
            }
            data->proceduralMaterialBases.push_back(static_cast<int>(integer));
        }
    }

    data->valid = true;
    data->error.clear();
    SceneProgram result;
    result.data_ = data;
    result.error_.clear();
    if (error) error->clear();
    return result;
}

SceneProgram SceneProgram::parseJson(const std::string& json,
                                     std::string* error) {
    geojson::Value value;
    std::string parseError;
    if (!geojson::parse(json, value, parseError)) {
        const std::string message = "program JSON parse error: " + parseError;
        if (error) *error = message;
        SceneProgram result;
        result.error_ = message;
        return result;
    }
    return parse(value, error);
}

bool SceneProgram::valid() const {
    return data_ && data_->valid;
}

const std::string& SceneProgram::error() const {
    return error_;
}

const geojson::Value* SceneProgram::raw() const {
    return data_ ? &data_->raw : nullptr;
}

const geojson::Value* SceneProgram::graphicsPolicy() const {
    return data_ && data_->hasGraphicsPolicy ? &data_->graphicsPolicy : nullptr;
}

ExpressionValue SceneProgram::graphicsPolicyValue() const {
    if (!data_ || !data_->hasGraphicsPolicy) return ExpressionValue::null();
    ExpressionValue converted;
    std::string error;
    if (!jsonToExpressionValue(data_->graphicsPolicy, data_->expressionLimits, 0,
                               converted, error)) {
        return ExpressionValue::null();
    }
    return converted;
}

std::vector<int> SceneProgram::proceduralMaterialBases() const {
    if (!data_) return {};
    return data_->proceduralMaterialBases;
}

bool SceneProgram::materialBaseHsv(int base, glm::vec3& hsv) const {
    if (!data_) return false;
    for (const SceneProgramMaterialData& material : data_->materials) {
        if (material.base == base) {
            hsv = material.hsv;
            return true;
        }
    }
    return false;
}
