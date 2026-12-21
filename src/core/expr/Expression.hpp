#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

#include "src/core/expr/ExpressionLimits.hpp"

struct ExpressionAst;

// Immutable compiled expression. Compilation parses the source once into an
// AST (shared through a const pointer); evaluation never re-parses source
// text. ExpressionEvaluator performs evaluation and owns an optional compile
// cache keyed by source string for JSON-driven programs.
class Expression {
public:
    Expression() = default;

    static Expression compile(std::string_view source,
                              const ExpressionLimits& limits = ExpressionLimits(),
                              std::string* error = nullptr);

    bool valid() const { return ast_ != nullptr; }
    const std::string& error() const { return error_; }
    const std::string& source() const { return source_; }
    std::size_t nodeCount() const;

private:
    std::shared_ptr<const ExpressionAst> ast_;
    std::string source_;
    std::string error_;

    friend class ExpressionEvaluator;
};
