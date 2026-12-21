#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/core/expr/Expression.hpp"
#include "src/core/expr/ExpressionLimits.hpp"
#include "src/core/expr/ExpressionValue.hpp"

struct ExpressionAst;

// Runtime evaluator for the scene-program expression language.
//
// Owns:
//   - a lexical scope stack (built-in constants in the bottom scope; callers
//     push/pop scopes for constants, function calls and blocks),
//   - a compile cache keyed by source text, so each distinct expression string
//     is parsed at most once and the AST is owned for the evaluator lifetime,
//   - bounded parse/eval/call budgets,
//   - built-in constructors/math/hash/noise/quaternion helpers,
//   - an optional host callback used for user-defined program functions and
//     program-specific helpers (detail buckets, actions).
//
// Evaluation is deterministic and has no mutable global state.
class ExpressionEvaluator {
public:
    using HostCall = std::function<bool(
        std::string_view name, std::span<const ExpressionValue> args,
        ExpressionValue& result, std::string& error)>;

    explicit ExpressionEvaluator(const ExpressionLimits& limits = ExpressionLimits());

    const ExpressionLimits& limits() const { return limits_; }
    void setHostCall(HostCall host);

    // Recycle the step budget. The step counter is shared across all evaluate()
    // calls until resetBudget() is called.
    void resetBudget();
    std::size_t stepsUsed() const { return stepsUsed_; }

    // Compiles and caches one source string. Existing cache entries are reused.
    Expression compileCached(std::string_view source, std::string& error);

    // Evaluates a compiled expression (or source text through the cache).
    bool evaluate(const Expression& expression, ExpressionValue& result,
                  std::string& error);
    bool evaluateSource(std::string_view source, ExpressionValue& result,
                        std::string& error);

    // Lexical scopes. The constructor starts with one scope holding pi, halfPi
    // and tau. pushScope/popScope are balanced by the caller; popScope never
    // removes the bottom scope.
    void pushScope();
    void popScope();
    std::size_t scopeDepth() const { return scopes_.size(); }

    bool declare(std::string_view name, ExpressionValue value,
                 std::string& error);
    bool assign(std::string_view name, const ExpressionValue& value,
                std::string& error);
    bool lookup(std::string_view name, ExpressionValue& result) const;
    bool hasVariable(std::string_view name) const;

    // Name classification used by program validation.
    static bool isValidIdentifier(std::string_view name);
    static bool isBuiltinFunction(std::string_view name);
    static bool isBuiltinConstant(std::string_view name);
    static bool isReservedWord(std::string_view name);

private:
    bool evaluateNode(const ExpressionAst& ast, std::size_t index,
                      ExpressionValue& result, std::string& error,
                      std::size_t depth);
    bool callNamed(std::string_view name,
                   const std::vector<ExpressionValue>& args,
                   ExpressionValue& result, std::string& error);
    bool dispatchBuiltin(std::string_view name,
                         const std::vector<ExpressionValue>& args,
                         ExpressionValue& result, std::string& error);
    bool invokeHost(std::string_view name,
                    const std::vector<ExpressionValue>& args,
                    ExpressionValue& result, std::string& error);

    ExpressionLimits limits_;
    HostCall hostCall_;
    std::vector<std::vector<std::pair<std::string, ExpressionValue>>> scopes_;
    std::map<std::string, Expression> compiledCache_;
    std::size_t stepsUsed_ = 0;
    std::size_t callDepth_ = 0;
};
