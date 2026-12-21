#pragma once

#include <cstddef>
#include <string>
#include <vector>

// Internal compiled-expression AST. Shared by the compiler (Expression.cpp)
// and the evaluator (ExpressionEvaluator.cpp); not part of the public API.
enum class ExpressionNodeKind {
    NumberLiteral,
    BoolLiteral,
    StringLiteral,
    NullLiteral,
    Identifier,
    Unary,
    Binary,
    Ternary,
    Call,
    Index,
    Field,
    ArrayLiteral,
    ObjectLiteral
};

enum class ExpressionUnaryOp { Plus, Negate, Not };

enum class ExpressionBinaryOp {
    Add,
    Subtract,
    Multiply,
    Divide,
    Modulo,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
    Equal,
    NotEqual,
    And,
    Or
};

struct ExpressionAstNode {
    ExpressionNodeKind kind = ExpressionNodeKind::NullLiteral;
    double number = 0.0;
    bool boolean = false;
    std::string text; // identifier, string literal, field name or call name
    ExpressionUnaryOp unaryOp = ExpressionUnaryOp::Plus;
    ExpressionBinaryOp binaryOp = ExpressionBinaryOp::Add;
    std::vector<std::size_t> children;
    std::vector<std::string> keys; // object literal keys, parallel to children
    std::size_t position = 0;      // source byte offset, for diagnostics
};

struct ExpressionAst {
    std::vector<ExpressionAstNode> nodes;
    std::size_t root = 0;
};
