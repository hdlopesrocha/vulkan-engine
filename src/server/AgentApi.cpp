#include "src/server/AgentApi.hpp"

#include "src/server/Value.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace agentjson {
namespace {

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

class Parser {
public:
    Parser(std::string_view text, std::string& error)
        : text_(text), error_(error) {}

    bool parse(Value& out) {
        skipSpace();
        if (!parseValue(out, 0)) return false;
        skipSpace();
        if (pos_ != text_.size()) {
            fail("trailing characters after JSON value");
            return false;
        }
        return true;
    }

private:
    void fail(const char* message) {
        if (error_.empty()) {
            error_ = std::string(message) + " at byte " + std::to_string(pos_);
        }
    }

    void skipSpace() {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++pos_;
            else break;
        }
    }

    bool consume(char c) {
        if (pos_ < text_.size() && text_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool parseValue(Value& out, int depth) {
        if (depth > 128) {
            fail("nesting too deep");
            return false;
        }
        if (pos_ >= text_.size()) {
            fail("unexpected end of input");
            return false;
        }
        const char c = text_[pos_];
        switch (c) {
            case '{': return parseObject(out, depth + 1);
            case '[': return parseArray(out, depth + 1);
            case '"': {
                std::string s;
                if (!parseString(s)) return false;
                out = Value(std::move(s));
                return true;
            }
            case 't':
                if (text_.substr(pos_, 4) == "true") {
                    pos_ += 4;
                    out = Value(true);
                    return true;
                }
                break;
            case 'f':
                if (text_.substr(pos_, 5) == "false") {
                    pos_ += 5;
                    out = Value(false);
                    return true;
                }
                break;
            case 'n':
                if (text_.substr(pos_, 4) == "null") {
                    pos_ += 4;
                    out = Value();
                    return true;
                }
                break;
            default:
                if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);
                break;
        }
        fail("unexpected character");
        return false;
    }

    bool parseObject(Value& out, int depth) {
        ++pos_; // '{'
        out = Value::object();
        skipSpace();
        if (consume('}')) return true;
        while (true) {
            skipSpace();
            if (pos_ >= text_.size() || text_[pos_] != '"') {
                fail("expected object key string");
                return false;
            }
            std::string key;
            if (!parseString(key)) return false;
            skipSpace();
            if (!consume(':')) {
                fail("expected ':' after object key");
                return false;
            }
            skipSpace();
            Value value;
            if (!parseValue(value, depth)) return false;
            out[key] = std::move(value);
            skipSpace();
            if (consume('}')) return true;
            if (!consume(',')) {
                fail("expected ',' or '}' in object");
                return false;
            }
        }
    }

    bool parseArray(Value& out, int depth) {
        ++pos_; // '['
        out = Value::array();
        skipSpace();
        if (consume(']')) return true;
        while (true) {
            skipSpace();
            Value value;
            if (!parseValue(value, depth)) return false;
            out.push(std::move(value));
            skipSpace();
            if (consume(']')) return true;
            if (!consume(',')) {
                fail("expected ',' or ']' in array");
                return false;
            }
        }
    }

    bool parseString(std::string& out) {
        if (!consume('"')) {
            fail("expected '\"'");
            return false;
        }
        out.clear();
        while (pos_ < text_.size()) {
            const unsigned char c = static_cast<unsigned char>(text_[pos_++]);
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= text_.size()) {
                    fail("unterminated escape");
                    return false;
                }
                const char esc = text_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u': {
                        uint32_t cp = 0;
                        if (!parseHex4(cp)) return false;
                        // Combine a UTF-16 surrogate pair.
                        if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 1 < text_.size() &&
                            text_[pos_] == '\\' && text_[pos_ + 1] == 'u') {
                            const size_t saved = pos_;
                            pos_ += 2;
                            uint32_t low = 0;
                            if (!parseHex4(low)) return false;
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                            } else {
                                // Not a low surrogate: emit the high one and
                                // rewind so the next sequence parses normally.
                                pos_ = saved;
                            }
                        }
                        appendUtf8(out, cp);
                        break;
                    }
                    default:
                        fail("invalid string escape");
                        return false;
                }
            } else if (c < 0x20) {
                fail("raw control character in string");
                return false;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
        fail("unterminated string");
        return false;
    }

    bool parseHex4(uint32_t& out) {
        if (pos_ + 4 > text_.size()) {
            fail("truncated \\u escape");
            return false;
        }
        out = 0;
        for (int i = 0; i < 4; ++i) {
            const int d = hexDigit(text_[pos_ + static_cast<size_t>(i)]);
            if (d < 0) {
                fail("invalid \\u escape");
                return false;
            }
            out = (out << 4) | static_cast<uint32_t>(d);
        }
        pos_ += 4;
        return true;
    }

    bool parseNumber(Value& out) {
        const size_t start = pos_;
        if (consume('-')) {}
        // Integer part.
        if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') {
            fail("invalid number");
            return false;
        }
        if (text_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        // Fraction.
        if (pos_ < text_.size() && text_[pos_] == '.') {
            ++pos_;
            if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') {
                fail("invalid number fraction");
                return false;
            }
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        // Exponent.
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) ++pos_;
            if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') {
                fail("invalid number exponent");
                return false;
            }
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        const std::string token(text_.substr(start, pos_ - start));
        char* end = nullptr;
        const double value = std::strtod(token.c_str(), &end);
        if (!end || *end != '\0') {
            fail("invalid number");
            return false;
        }
        out = Value(value);
        return true;
    }

    std::string_view text_;
    std::string& error_;
    size_t pos_ = 0;
};

void dumpNumber(std::string& out, double value) {
    if (!std::isfinite(value)) {
        out += "null";
        return;
    }
    // Print integral values without a trailing ".0"; keeps ids readable.
    if (std::fabs(value) < 9.0e15 && value == std::floor(value)) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(value));
        out += buf;
        return;
    }
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%.17g", value);
    out += buf;
}

void dumpString(std::string& out, const std::string& s) {
    out.push_back('"');
    for (const unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    out.push_back('"');
}

void dumpValue(std::string& out, const Value& value) {
    switch (value.type()) {
        case Value::Type::Null: out += "null"; break;
        case Value::Type::Bool: out += value.asBool() ? "true" : "false"; break;
        case Value::Type::Number: dumpNumber(out, value.asNumber()); break;
        case Value::Type::String: dumpString(out, value.asString()); break;
        case Value::Type::Array: {
            out.push_back('[');
            bool first = true;
            for (const Value& item : value.items()) {
                if (!first) out.push_back(',');
                first = false;
                dumpValue(out, item);
            }
            out.push_back(']');
            break;
        }
        case Value::Type::Object: {
            out.push_back('{');
            bool first = true;
            for (const auto& [key, item] : value.fields()) {
                if (!first) out.push_back(',');
                first = false;
                dumpString(out, key);
                out.push_back(':');
                dumpValue(out, item);
            }
            out.push_back('}');
            break;
        }
    }
}

} // namespace

Value parse(std::string_view text, std::string& error) {
    error.clear();
    Value value;
    Parser parser(text, error);
    if (!parser.parse(value)) return Value();
    return value;
}

std::string dump(const Value& value) {
    std::string out;
    out.reserve(256);
    dumpValue(out, value);
    return out;
}

std::string base64Encode(const uint8_t* data, size_t size) {
    static const char kTable[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((size + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < size; i += 3) {
        const uint32_t n = (static_cast<uint32_t>(data[i]) << 16) |
                           (static_cast<uint32_t>(data[i + 1]) << 8) |
                           static_cast<uint32_t>(data[i + 2]);
        out.push_back(kTable[(n >> 18) & 0x3F]);
        out.push_back(kTable[(n >> 12) & 0x3F]);
        out.push_back(kTable[(n >> 6) & 0x3F]);
        out.push_back(kTable[n & 0x3F]);
    }
    if (i < size) {
        const uint32_t remaining = static_cast<uint32_t>(size - i);
        uint32_t n = static_cast<uint32_t>(data[i]) << 16;
        if (remaining == 2) n |= static_cast<uint32_t>(data[i + 1]) << 8;
        out.push_back(kTable[(n >> 18) & 0x3F]);
        out.push_back(kTable[(n >> 12) & 0x3F]);
        out.push_back(remaining == 2 ? kTable[(n >> 6) & 0x3F] : '=');
        out.push_back('=');
    }
    return out;
}

std::string base64Encode(const std::vector<uint8_t>& data) {
    return base64Encode(data.data(), data.size());
}

} // namespace agentjson
