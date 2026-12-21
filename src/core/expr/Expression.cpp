#include "src/core/expr/Expression.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "src/core/expr/detail/ExpressionAst.hpp"

namespace {

enum class TokenKind {
    End,
    Number,
    String,
    Identifier,
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    LParen,
    RParen,
    LBracket,
    RBracket,
    LBrace,
    RBrace,
    Comma,
    Colon,
    Question,
    Dot,
    Bang,
    EqualEqual,
    NotEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
    AndAnd,
    OrOr
};

struct Token {
    TokenKind kind = TokenKind::End;
    std::string text;
    double number = 0.0;
    std::size_t position = 0;
};

class Lexer {
public:
    explicit Lexer(std::string_view source) : source_(source) {}

    bool tokenize(std::vector<Token>& out, std::string& error) {
        while (position_ < source_.size()) {
            const char c = source_[position_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++position_;
                continue;
            }
            const std::size_t start = position_;
            if (c == '"' || c == '\'') {
                if (!readString(out, error)) return false;
                continue;
            }
            if ((c >= '0' && c <= '9') ||
                (c == '.' && position_ + 1 < source_.size() &&
                 source_[position_ + 1] >= '0' &&
                 source_[position_ + 1] <= '9')) {
                if (!readNumber(out, error)) return false;
                continue;
            }
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_') {
                std::size_t end = position_ + 1;
                while (end < source_.size()) {
                    const char d = source_[end];
                    if ((d >= 'a' && d <= 'z') || (d >= 'A' && d <= 'Z') ||
                        (d >= '0' && d <= '9') || d == '_') {
                        ++end;
                    } else {
                        break;
                    }
                }
                out.push_back({TokenKind::Identifier,
                               std::string(source_.substr(position_, end - position_)),
                               0.0, start});
                position_ = end;
                continue;
            }
            auto push = [&](TokenKind kind, std::size_t length) {
                out.push_back({kind, std::string(source_.substr(start, length)),
                               0.0, start});
                position_ += length;
            };
            switch (c) {
                case '+': push(TokenKind::Plus, 1); continue;
                case '-': push(TokenKind::Minus, 1); continue;
                case '*': push(TokenKind::Star, 1); continue;
                case '/': push(TokenKind::Slash, 1); continue;
                case '%': push(TokenKind::Percent, 1); continue;
                case '(': push(TokenKind::LParen, 1); continue;
                case ')': push(TokenKind::RParen, 1); continue;
                case '[': push(TokenKind::LBracket, 1); continue;
                case ']': push(TokenKind::RBracket, 1); continue;
                case '{': push(TokenKind::LBrace, 1); continue;
                case '}': push(TokenKind::RBrace, 1); continue;
                case ',': push(TokenKind::Comma, 1); continue;
                case ':': push(TokenKind::Colon, 1); continue;
                case '?': push(TokenKind::Question, 1); continue;
                case '.': push(TokenKind::Dot, 1); continue;
                case '!':
                    if (position_ + 1 < source_.size() && source_[position_ + 1] == '=') {
                        push(TokenKind::NotEqual, 2);
                    } else {
                        push(TokenKind::Bang, 1);
                    }
                    continue;
                case '=':
                    if (position_ + 1 < source_.size() && source_[position_ + 1] == '=') {
                        push(TokenKind::EqualEqual, 2);
                    } else {
                        error = "expression parse error at byte " +
                                std::to_string(start) +
                                ": assignment '=' is not supported in expressions "
                                "(use a let statement)";
                        return false;
                    }
                    continue;
                case '<':
                    if (position_ + 1 < source_.size() && source_[position_ + 1] == '=') {
                        push(TokenKind::LessEqual, 2);
                    } else {
                        push(TokenKind::Less, 1);
                    }
                    continue;
                case '>':
                    if (position_ + 1 < source_.size() && source_[position_ + 1] == '=') {
                        push(TokenKind::GreaterEqual, 2);
                    } else {
                        push(TokenKind::Greater, 1);
                    }
                    continue;
                case '&':
                    if (position_ + 1 < source_.size() && source_[position_ + 1] == '&') {
                        push(TokenKind::AndAnd, 2);
                        continue;
                    }
                    error = "expression parse error at byte " +
                            std::to_string(start) + ": unexpected '&'";
                    return false;
                case '|':
                    if (position_ + 1 < source_.size() && source_[position_ + 1] == '|') {
                        push(TokenKind::OrOr, 2);
                        continue;
                    }
                    error = "expression parse error at byte " +
                            std::to_string(start) + ": unexpected '|'";
                    return false;
                default:
                    error = "expression parse error at byte " +
                            std::to_string(start) + ": unexpected character '" +
                            std::string(1, c) + "'";
                    return false;
            }
        }
        out.push_back({TokenKind::End, "", 0.0, source_.size()});
        return true;
    }

private:
    static bool isHex(char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
               (c >= 'A' && c <= 'F');
    }

    static int hexValue(char c) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + c - 'a';
        return 10 + c - 'A';
    }

    bool appendUtf8(std::uint32_t code, std::string& out) {
        if (code <= 0x7Fu) {
            out.push_back(static_cast<char>(code));
        } else if (code <= 0x7FFu) {
            out.push_back(static_cast<char>(0xC0u | (code >> 6)));
            out.push_back(static_cast<char>(0x80u | (code & 0x3Fu)));
        } else if (code <= 0xFFFFu) {
            out.push_back(static_cast<char>(0xE0u | (code >> 12)));
            out.push_back(static_cast<char>(0x80u | ((code >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (code & 0x3Fu)));
        } else if (code <= 0x10FFFFu) {
            out.push_back(static_cast<char>(0xF0u | (code >> 18)));
            out.push_back(static_cast<char>(0x80u | ((code >> 12) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | ((code >> 6) & 0x3Fu)));
            out.push_back(static_cast<char>(0x80u | (code & 0x3Fu)));
        } else {
            return false;
        }
        return true;
    }

    bool readString(std::vector<Token>& out, std::string& error) {
        const std::size_t start = position_;
        const char quote = source_[position_++];
        std::string value;
        while (position_ < source_.size()) {
            const char c = source_[position_++];
            if (c == quote) {
                out.push_back({TokenKind::String, std::move(value), 0.0, start});
                return true;
            }
            if (c == '\n' || c == '\r') {
                error = "expression parse error at byte " +
                        std::to_string(position_ - 1) +
                        ": unterminated string literal";
                return false;
            }
            if (c != '\\') {
                value.push_back(c);
                continue;
            }
            if (position_ >= source_.size()) {
                error = "expression parse error at byte " +
                        std::to_string(position_) +
                        ": unterminated escape sequence";
                return false;
            }
            const char e = source_[position_++];
            switch (e) {
                case 'n': value.push_back('\n'); break;
                case 'r': value.push_back('\r'); break;
                case 't': value.push_back('\t'); break;
                case 'b': value.push_back('\b'); break;
                case 'f': value.push_back('\f'); break;
                case '\\': value.push_back('\\'); break;
                case '/': value.push_back('/'); break;
                case '"': value.push_back('"'); break;
                case '\'': value.push_back('\''); break;
                case 'u': {
                    if (position_ + 4 > source_.size()) {
                        error = "expression parse error at byte " +
                                std::to_string(position_) +
                                ": incomplete \\u escape";
                        return false;
                    }
                    std::uint32_t code = 0;
                    for (int i = 0; i < 4; ++i) {
                        const char h = source_[position_ + static_cast<std::size_t>(i)];
                        if (!isHex(h)) {
                            error = "expression parse error at byte " +
                                    std::to_string(position_) +
                                    ": invalid \\u escape";
                            return false;
                        }
                        code = (code << 4u) | static_cast<std::uint32_t>(hexValue(h));
                    }
                    position_ += 4;
                    if (!appendUtf8(code, value)) {
                        error = "expression parse error at byte " +
                                std::to_string(position_) +
                                ": invalid unicode code point";
                        return false;
                    }
                    break;
                }
                default:
                    error = "expression parse error at byte " +
                            std::to_string(position_ - 1) +
                            ": unsupported escape sequence '\\" +
                            std::string(1, e) + "'";
                    return false;
            }
        }
        error = "expression parse error at byte " + std::to_string(start) +
                ": unterminated string literal";
        return false;
    }

    bool readNumber(std::vector<Token>& out, std::string& error) {
        const std::size_t start = position_;
        if (source_[position_] == '0' && position_ + 1 < source_.size() &&
            (source_[position_ + 1] == 'x' || source_[position_ + 1] == 'X')) {
            position_ += 2;
            const std::size_t digitsStart = position_;
            std::uint64_t value = 0;
            bool overflow = false;
            while (position_ < source_.size() && isHex(source_[position_])) {
                const std::uint32_t digit =
                    static_cast<std::uint32_t>(hexValue(source_[position_]));
                if (value > (UINT64_MAX - digit) / 16u) {
                    overflow = true;
                } else {
                    value = value * 16u + digit;
                }
                ++position_;
            }
            if (position_ == digitsStart) {
                error = "expression parse error at byte " +
                        std::to_string(start) + ": malformed hexadecimal literal";
                return false;
            }
            if (overflow || static_cast<double>(value) > 1.7976931348623157e308) {
                error = "expression parse error at byte " +
                        std::to_string(start) + ": hexadecimal literal out of range";
                return false;
            }
            out.push_back({TokenKind::Number, "", static_cast<double>(value), start});
            return true;
        }
        bool hasDigits = false;
        while (position_ < source_.size() && source_[position_] >= '0' &&
               source_[position_] <= '9') {
            ++position_;
            hasDigits = true;
        }
        if (position_ < source_.size() && source_[position_] == '.') {
            ++position_;
            while (position_ < source_.size() && source_[position_] >= '0' &&
                   source_[position_] <= '9') {
                ++position_;
                hasDigits = true;
            }
        }
        if (!hasDigits) {
            error = "expression parse error at byte " + std::to_string(start) +
                    ": malformed number literal";
            return false;
        }
        if (position_ < source_.size() &&
            (source_[position_] == 'e' || source_[position_] == 'E')) {
            const std::size_t exponentStart = position_;
            ++position_;
            if (position_ < source_.size() &&
                (source_[position_] == '+' || source_[position_] == '-')) {
                ++position_;
            }
            const std::size_t exponentDigits = position_;
            while (position_ < source_.size() && source_[position_] >= '0' &&
                   source_[position_] <= '9') {
                ++position_;
            }
            if (position_ == exponentDigits) {
                error = "expression parse error at byte " +
                        std::to_string(exponentStart) +
                        ": malformed exponent";
                return false;
            }
        }
        double value = 0.0;
        const char* begin = source_.data() + start;
        const char* end = source_.data() + position_;
        const auto result = std::from_chars(begin, end, value);
        if (result.ec != std::errc() || result.ptr != end || !std::isfinite(value)) {
            error = "expression parse error at byte " + std::to_string(start) +
                    ": number literal out of finite range";
            return false;
        }
        out.push_back({TokenKind::Number, "", value, start});
        return true;
    }

    std::string_view source_;
    std::size_t position_ = 0;
};

class Parser {
public:
    Parser(std::string_view source, std::vector<Token> tokens,
           const ExpressionLimits& limits)
        : source_(source), tokens_(std::move(tokens)), limits_(limits) {}

    bool parse(ExpressionAst& ast, std::string& error) {
        ast_.nodes.clear();
        std::size_t root = 0;
        if (!parseTernary(0, root)) {
            error = error_;
            return false;
        }
        if (peek().kind != TokenKind::End) {
            fail("unexpected token '" + peek().text + "'", peek().position);
            error = error_;
            return false;
        }
        ast.root = root;
        ast.nodes = std::move(ast_.nodes);
        return true;
    }

private:
    const Token& peek() const { return tokens_[index_]; }
    const Token& previous() const { return tokens_[index_ - 1]; }
    bool check(TokenKind kind) const { return peek().kind == kind; }
    bool match(TokenKind kind) {
        if (check(kind)) {
            ++index_;
            return true;
        }
        return false;
    }
    bool expect(TokenKind kind, const char* what) {
        if (match(kind)) return true;
        fail(std::string("expected ") + what + ", found '" +
                 (peek().kind == TokenKind::End ? "end of input" : peek().text) +
                 "'",
             peek().position);
        return false;
    }

    bool fail(const std::string& message, std::size_t position) {
        if (error_.empty()) {
            error_ = "expression parse error at byte " +
                     std::to_string(position) + ": " + message;
        }
        return false;
    }

    bool checkDepth(std::size_t depth, std::size_t position) {
        if (depth > limits_.maxParseDepth) {
            return fail("expression nesting exceeds limit (" +
                            std::to_string(limits_.maxParseDepth) + ")",
                        position);
        }
        return true;
    }

    bool addNode(ExpressionAstNode node, std::size_t& out, std::size_t position) {
        if (ast_.nodes.size() >= limits_.maxParseNodes) {
            return fail("expression node count exceeds limit (" +
                            std::to_string(limits_.maxParseNodes) + ")",
                        position);
        }
        ast_.nodes.push_back(std::move(node));
        out = ast_.nodes.size() - 1;
        return true;
    }

    bool parseTernary(std::size_t depth, std::size_t& out) {
        if (!checkDepth(depth, peek().position)) return false;
        std::size_t condition = 0;
        if (!parseLogicalOr(depth, condition)) return false;
        if (!match(TokenKind::Question)) {
            out = condition;
            return true;
        }
        std::size_t trueBranch = 0;
        if (!parseTernary(depth + 1, trueBranch)) return false;
        if (!expect(TokenKind::Colon, "':'")) return false;
        std::size_t falseBranch = 0;
        if (!parseTernary(depth + 1, falseBranch)) return false;
        ExpressionAstNode node;
        node.kind = ExpressionNodeKind::Ternary;
        node.position = ast_.nodes[condition].position;
        node.children = {condition, trueBranch, falseBranch};
        return addNode(std::move(node), out, ast_.nodes[condition].position);
    }

    bool parseLogicalOr(std::size_t depth, std::size_t& out) {
        if (!parseLogicalAnd(depth, out)) return false;
        while (match(TokenKind::OrOr)) {
            const std::size_t opPos = previous().position;
            std::size_t right = 0;
            if (!parseLogicalAnd(depth + 1, right)) return false;
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::Binary;
            node.binaryOp = ExpressionBinaryOp::Or;
            node.position = opPos;
            node.children = {out, right};
            if (!addNode(std::move(node), out, opPos)) return false;
        }
        return true;
    }

    bool parseLogicalAnd(std::size_t depth, std::size_t& out) {
        if (!parseEquality(depth, out)) return false;
        while (match(TokenKind::AndAnd)) {
            const std::size_t opPos = previous().position;
            std::size_t right = 0;
            if (!parseEquality(depth + 1, right)) return false;
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::Binary;
            node.binaryOp = ExpressionBinaryOp::And;
            node.position = opPos;
            node.children = {out, right};
            if (!addNode(std::move(node), out, opPos)) return false;
        }
        return true;
    }

    bool parseEquality(std::size_t depth, std::size_t& out) {
        if (!parseComparison(depth, out)) return false;
        for (;;) {
            ExpressionBinaryOp op;
            if (match(TokenKind::EqualEqual)) {
                op = ExpressionBinaryOp::Equal;
            } else if (match(TokenKind::NotEqual)) {
                op = ExpressionBinaryOp::NotEqual;
            } else {
                break;
            }
            const std::size_t opPos = previous().position;
            std::size_t right = 0;
            if (!parseComparison(depth + 1, right)) return false;
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::Binary;
            node.binaryOp = op;
            node.position = opPos;
            node.children = {out, right};
            if (!addNode(std::move(node), out, opPos)) return false;
        }
        return true;
    }

    bool parseComparison(std::size_t depth, std::size_t& out) {
        if (!parseAdditive(depth, out)) return false;
        for (;;) {
            ExpressionBinaryOp op;
            if (match(TokenKind::Less)) {
                op = ExpressionBinaryOp::Less;
            } else if (match(TokenKind::LessEqual)) {
                op = ExpressionBinaryOp::LessEqual;
            } else if (match(TokenKind::Greater)) {
                op = ExpressionBinaryOp::Greater;
            } else if (match(TokenKind::GreaterEqual)) {
                op = ExpressionBinaryOp::GreaterEqual;
            } else {
                break;
            }
            const std::size_t opPos = previous().position;
            std::size_t right = 0;
            if (!parseAdditive(depth + 1, right)) return false;
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::Binary;
            node.binaryOp = op;
            node.position = opPos;
            node.children = {out, right};
            if (!addNode(std::move(node), out, opPos)) return false;
        }
        return true;
    }

    bool parseAdditive(std::size_t depth, std::size_t& out) {
        if (!parseMultiplicative(depth, out)) return false;
        for (;;) {
            ExpressionBinaryOp op;
            if (match(TokenKind::Plus)) {
                op = ExpressionBinaryOp::Add;
            } else if (match(TokenKind::Minus)) {
                op = ExpressionBinaryOp::Subtract;
            } else {
                break;
            }
            const std::size_t opPos = previous().position;
            std::size_t right = 0;
            if (!parseMultiplicative(depth + 1, right)) return false;
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::Binary;
            node.binaryOp = op;
            node.position = opPos;
            node.children = {out, right};
            if (!addNode(std::move(node), out, opPos)) return false;
        }
        return true;
    }

    bool parseMultiplicative(std::size_t depth, std::size_t& out) {
        if (!parseUnary(depth, out)) return false;
        for (;;) {
            ExpressionBinaryOp op;
            if (match(TokenKind::Star)) {
                op = ExpressionBinaryOp::Multiply;
            } else if (match(TokenKind::Slash)) {
                op = ExpressionBinaryOp::Divide;
            } else if (match(TokenKind::Percent)) {
                op = ExpressionBinaryOp::Modulo;
            } else {
                break;
            }
            const std::size_t opPos = previous().position;
            std::size_t right = 0;
            if (!parseUnary(depth + 1, right)) return false;
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::Binary;
            node.binaryOp = op;
            node.position = opPos;
            node.children = {out, right};
            if (!addNode(std::move(node), out, opPos)) return false;
        }
        return true;
    }

    bool parseUnary(std::size_t depth, std::size_t& out) {
        if (!checkDepth(depth, peek().position)) return false;
        if (match(TokenKind::Minus) || match(TokenKind::Plus) ||
            match(TokenKind::Bang)) {
            const TokenKind kind = previous().kind;
            const std::size_t pos = previous().position;
            std::size_t child = 0;
            if (!parseUnary(depth + 1, child)) return false;
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::Unary;
            node.unaryOp = kind == TokenKind::Minus
                               ? ExpressionUnaryOp::Negate
                               : (kind == TokenKind::Plus
                                      ? ExpressionUnaryOp::Plus
                                      : ExpressionUnaryOp::Not);
            node.position = pos;
            node.children = {child};
            return addNode(std::move(node), out, pos);
        }
        return parsePostfix(depth, out);
    }

    bool parsePostfix(std::size_t depth, std::size_t& out) {
        if (!parsePrimary(depth, out)) return false;
        for (;;) {
            if (match(TokenKind::LParen)) {
                const std::size_t pos = previous().position;
                if (ast_.nodes[out].kind != ExpressionNodeKind::Identifier) {
                    return fail("only named functions can be called", pos);
                }
                std::string name = ast_.nodes[out].text;
                std::vector<std::size_t> args;
                if (!check(TokenKind::RParen)) {
                    for (;;) {
                        std::size_t arg = 0;
                        if (!parseTernary(depth + 1, arg)) return false;
                        args.push_back(arg);
                        if (match(TokenKind::Comma)) {
                            if (check(TokenKind::RParen)) break;
                            continue;
                        }
                        break;
                    }
                }
                if (!expect(TokenKind::RParen, "')'")) return false;
                ExpressionAstNode node;
                node.kind = ExpressionNodeKind::Call;
                node.text = std::move(name);
                node.position = pos;
                node.children = std::move(args);
                if (!addNode(std::move(node), out, pos)) return false;
            } else if (match(TokenKind::LBracket)) {
                const std::size_t pos = previous().position;
                std::size_t index = 0;
                if (!parseTernary(depth + 1, index)) return false;
                if (!expect(TokenKind::RBracket, "']'")) return false;
                ExpressionAstNode node;
                node.kind = ExpressionNodeKind::Index;
                node.position = pos;
                node.children = {out, index};
                if (!addNode(std::move(node), out, pos)) return false;
            } else if (match(TokenKind::Dot)) {
                const std::size_t pos = previous().position;
                if (!check(TokenKind::Identifier)) {
                    return fail("expected field name after '.'", pos);
                }
                const std::string field = peek().text;
                ++index_;
                ExpressionAstNode node;
                node.kind = ExpressionNodeKind::Field;
                node.text = field;
                node.position = pos;
                node.children = {out};
                if (!addNode(std::move(node), out, pos)) return false;
            } else {
                break;
            }
        }
        return true;
    }

    bool parsePrimary(std::size_t depth, std::size_t& out) {
        if (!checkDepth(depth, peek().position)) return false;
        const Token token = peek();
        if (match(TokenKind::Number)) {
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::NumberLiteral;
            node.number = token.number;
            node.position = token.position;
            return addNode(std::move(node), out, token.position);
        }
        if (match(TokenKind::String)) {
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::StringLiteral;
            node.text = token.text;
            node.position = token.position;
            return addNode(std::move(node), out, token.position);
        }
        if (match(TokenKind::Identifier)) {
            if (token.text == "true" || token.text == "false") {
                ExpressionAstNode node;
                node.kind = ExpressionNodeKind::BoolLiteral;
                node.boolean = token.text == "true";
                node.position = token.position;
                return addNode(std::move(node), out, token.position);
            }
            if (token.text == "null") {
                ExpressionAstNode node;
                node.kind = ExpressionNodeKind::NullLiteral;
                node.position = token.position;
                return addNode(std::move(node), out, token.position);
            }
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::Identifier;
            node.text = token.text;
            node.position = token.position;
            return addNode(std::move(node), out, token.position);
        }
        if (match(TokenKind::LParen)) {
            const std::size_t pos = token.position;
            if (!parseTernary(depth + 1, out)) return false;
            if (!expect(TokenKind::RParen, "')'")) return false;
            (void)pos;
            return true;
        }
        if (match(TokenKind::LBracket)) {
            const std::size_t pos = token.position;
            std::vector<std::size_t> items;
            if (!check(TokenKind::RBracket)) {
                for (;;) {
                    std::size_t item = 0;
                    if (!parseTernary(depth + 1, item)) return false;
                    items.push_back(item);
                    if (match(TokenKind::Comma)) {
                        if (check(TokenKind::RBracket)) break;
                        continue;
                    }
                    break;
                }
            }
            if (!expect(TokenKind::RBracket, "']'")) return false;
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::ArrayLiteral;
            node.position = pos;
            node.children = std::move(items);
            return addNode(std::move(node), out, pos);
        }
        if (match(TokenKind::LBrace)) {
            const std::size_t pos = token.position;
            std::vector<std::size_t> values;
            std::vector<std::string> keys;
            if (!check(TokenKind::RBrace)) {
                for (;;) {
                    std::string key;
                    if (check(TokenKind::Identifier)) {
                        key = peek().text;
                        ++index_;
                    } else if (check(TokenKind::String)) {
                        key = peek().text;
                        ++index_;
                    } else {
                        return fail("expected object literal key", peek().position);
                    }
                    for (const std::string& existing : keys) {
                        if (existing == key) {
                            return fail("duplicate object literal key '" + key + "'",
                                        token.position);
                        }
                    }
                    if (!expect(TokenKind::Colon, "':'")) return false;
                    std::size_t value = 0;
                    if (!parseTernary(depth + 1, value)) return false;
                    keys.push_back(std::move(key));
                    values.push_back(value);
                    if (match(TokenKind::Comma)) {
                        if (check(TokenKind::RBrace)) break;
                        continue;
                    }
                    break;
                }
            }
            if (!expect(TokenKind::RBrace, "'}'")) return false;
            ExpressionAstNode node;
            node.kind = ExpressionNodeKind::ObjectLiteral;
            node.position = pos;
            node.children = std::move(values);
            node.keys = std::move(keys);
            return addNode(std::move(node), out, pos);
        }
        return fail("unexpected token '" +
                        (token.kind == TokenKind::End ? std::string("end of input")
                                                      : token.text) +
                        "'",
                    token.position);
    }

    std::string_view source_;
    std::vector<Token> tokens_;
    const ExpressionLimits& limits_;
    ExpressionAst ast_;
    std::size_t index_ = 0;
    std::string error_;
};

} // namespace

Expression Expression::compile(std::string_view source,
                               const ExpressionLimits& limits,
                               std::string* error) {
    Expression result;
    result.source_ = std::string(source);
    std::vector<Token> tokens;
    std::string lexError;
    Lexer lexer(source);
    if (!lexer.tokenize(tokens, lexError)) {
        result.error_ = std::move(lexError);
        if (error) *error = result.error_;
        return result;
    }
    auto ast = std::make_shared<ExpressionAst>();
    Parser parser(source, std::move(tokens), limits);
    std::string parseError;
    if (!parser.parse(*ast, parseError)) {
        result.error_ = std::move(parseError);
        if (error) *error = result.error_;
        return result;
    }
    result.ast_ = std::move(ast);
    if (error) error->clear();
    return result;
}

std::size_t Expression::nodeCount() const {
    return ast_ ? ast_->nodes.size() : 0;
}
