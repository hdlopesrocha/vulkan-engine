#include "src/core/io/GeoJsonValue.hpp"

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace geojson {

const Value *Value::find(std::string_view key) const {
    if (type != Type::Object) return nullptr;
    for (const auto &entry : object) {
        if (entry.first == key) return &entry.second;
    }
    return nullptr;
}

const std::string *Value::asString() const {
    return type == Type::String ? &string : nullptr;
}

namespace {

class JsonReader {
public:
    explicit JsonReader(const std::string &text) : text_(text) {}

    Value parse() {
        Value value = parseValue();
        skipWhitespace();
        if (pos_ != text_.size())
            throw std::runtime_error("trailing characters at byte " +
                                     std::to_string(pos_));
        return value;
    }

private:
    const std::string &text_;
    size_t pos_ = 0;

    [[noreturn]] void fail(const char *message) {
        throw std::runtime_error(std::string(message) + " at byte " +
                                 std::to_string(pos_));
    }

    void skipWhitespace() {
        while (pos_ < text_.size()) {
            const unsigned char c = static_cast<unsigned char>(text_[pos_]);
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    Value parseValue() {
        skipWhitespace();
        if (pos_ >= text_.size()) fail("unexpected end of JSON");
        switch (text_[pos_]) {
        case '{': return parseObject();
        case '[': return parseArray();
        case '"': {
            Value value;
            value.type = Value::Type::String;
            value.string = parseString();
            return value;
        }
        case 't':
            expect("true");
            {
                Value value;
                value.type = Value::Type::Bool;
                value.boolean = true;
                return value;
            }
        case 'f':
            expect("false");
            {
                Value value;
                value.type = Value::Type::Bool;
                value.boolean = false;
                return value;
            }
        case 'n':
            expect("null");
            return Value{};
        default:
            return parseNumber();
        }
    }

    Value parseObject() {
        Value value;
        value.type = Value::Type::Object;
        ++pos_;  // '{'
        skipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == '}') {
            ++pos_;
            return value;
        }
        for (;;) {
            skipWhitespace();
            if (pos_ >= text_.size() || text_[pos_] != '"')
                fail("expected object key");
            std::string key = parseString();
            skipWhitespace();
            if (pos_ >= text_.size() || text_[pos_] != ':')
                fail("expected ':'");
            ++pos_;
            value.object.emplace_back(std::move(key), parseValue());
            skipWhitespace();
            if (pos_ >= text_.size()) fail("unterminated object");
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == '}') {
                ++pos_;
                return value;
            }
            fail("expected ',' or '}'");
        }
    }

    Value parseArray() {
        Value value;
        value.type = Value::Type::Array;
        ++pos_;  // '['
        skipWhitespace();
        if (pos_ < text_.size() && text_[pos_] == ']') {
            ++pos_;
            return value;
        }
        for (;;) {
            value.array.push_back(parseValue());
            skipWhitespace();
            if (pos_ >= text_.size()) fail("unterminated array");
            if (text_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (text_[pos_] == ']') {
                ++pos_;
                return value;
            }
            fail("expected ',' or ']'");
        }
    }

    std::string parseString() {
        if (pos_ >= text_.size() || text_[pos_] != '"') fail("expected string");
        ++pos_;
        std::string out;
        while (pos_ < text_.size()) {
            const char c = text_[pos_++];
            if (c == '"') return out;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= text_.size()) fail("unterminated escape");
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
                unsigned codepoint = parseHex4();
                if (codepoint >= 0xD800 && codepoint <= 0xDBFF) {
                    if (pos_ + 1 >= text_.size() || text_[pos_] != '\\' ||
                        text_[pos_ + 1] != 'u')
                        fail("unpaired surrogate");
                    pos_ += 2;
                    const unsigned low = parseHex4();
                    if (low < 0xDC00 || low > 0xDFFF)
                        fail("invalid low surrogate");
                    codepoint = 0x10000 + ((codepoint - 0xD800) << 10) +
                                (low - 0xDC00);
                }
                appendUtf8(out, codepoint);
                break;
            }
            default: fail("invalid escape");
            }
        }
        fail("unterminated string");
    }

    unsigned parseHex4() {
        if (pos_ + 4 > text_.size()) fail("short unicode escape");
        unsigned value = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = text_[pos_++];
            value <<= 4;
            if (c >= '0' && c <= '9') value |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= static_cast<unsigned>(c - 'A' + 10);
            else fail("invalid unicode escape");
        }
        return value;
    }

    static void appendUtf8(std::string &out, unsigned codepoint) {
        if (codepoint <= 0x7F) {
            out.push_back(static_cast<char>(codepoint));
        } else if (codepoint <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else if (codepoint <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
        }
    }

    Value parseNumber() {
        const char *begin = text_.c_str() + pos_;
        char *end = nullptr;
        const double value = std::strtod(begin, &end);
        if (end == begin) fail("invalid number");
        pos_ = static_cast<size_t>(end - text_.c_str());
        Value out;
        out.type = Value::Type::Number;
        out.number = value;
        return out;
    }

    void expect(const char *literal) {
        const size_t length = std::strlen(literal);
        if (text_.compare(pos_, length, literal) != 0)
            fail("invalid literal");
        pos_ += length;
    }
};

}  // namespace

bool parse(const std::string &text, Value &value, std::string &error) {
    error.clear();
    value = Value{};
    if (text.empty()) {
        error = "empty document";
        return false;
    }
    try {
        value = JsonReader(text).parse();
    } catch (const std::exception &exception) {
        error = exception.what();
        value = Value{};
        return false;
    }
    return true;
}

bool parseFile(const std::string &path, Value &value, std::string &error) {
    error.clear();
    value = Value{};
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "could not open " + path;
        return false;
    }
    std::string text((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());
    if (text.empty()) {
        error = path + " is empty";
        return false;
    }
    if (!parse(text, value, error)) {
        error = path + ": " + error;
        return false;
    }
    return true;
}

}  // namespace geojson
