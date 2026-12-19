#include "src/core/io/JsonWriter.hpp"

#include <charconv>
#include <cmath>
#include <cstdio>

JsonWriter::JsonWriter() = default;

void JsonWriter::newlineIndent(size_t depth) {
    out_.push_back('\n');
    out_.append(depth * 2, ' ');
}

void JsonWriter::beforeValue() {
    if (expectingValue_) {
        expectingValue_ = false;
        return;
    }
    if (stack_.empty()) return;
    Scope& scope = stack_.back();
    if (!scope.first) out_.push_back(',');
    scope.first = false;
    newlineIndent(stack_.size());
}

void JsonWriter::appendEscaped(std::string_view value, std::string& out) {
    out.push_back('"');
    for (const char ch : value) {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20u) {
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

void JsonWriter::beginObject() {
    beforeValue();
    out_.push_back('{');
    stack_.push_back(Scope{true, true});
}

void JsonWriter::endObject() {
    if (stack_.empty()) return;
    const bool empty = stack_.back().first;
    stack_.pop_back();
    if (!empty) newlineIndent(stack_.size());
    out_.push_back('}');
}

void JsonWriter::beginArray() {
    beforeValue();
    out_.push_back('[');
    stack_.push_back(Scope{false, true});
}

void JsonWriter::endArray() {
    if (stack_.empty()) return;
    const bool empty = stack_.back().first;
    stack_.pop_back();
    if (!empty) newlineIndent(stack_.size());
    out_.push_back(']');
}

void JsonWriter::key(std::string_view keyName) {
    if (stack_.empty() || !stack_.back().object) return;
    Scope& scope = stack_.back();
    if (!scope.first) out_.push_back(',');
    scope.first = false;
    newlineIndent(stack_.size());
    appendEscaped(keyName, out_);
    out_ += ": ";
    expectingValue_ = true;
}

void JsonWriter::string(std::string_view value) {
    beforeValue();
    appendEscaped(value, out_);
}

void JsonWriter::number(double value) {
    beforeValue();
    if (!std::isfinite(value)) {
        out_ += "0";
        return;
    }
    char buf[64];
    const auto res = std::to_chars(buf, buf + sizeof(buf), value);
    if (res.ec == std::errc()) {
        out_.append(buf, res.ptr);
    } else {
        std::snprintf(buf, sizeof(buf), "%.17g", value);
        out_ += buf;
    }
}

void JsonWriter::integer(long long value) {
    beforeValue();
    char buf[32];
    const auto res = std::to_chars(buf, buf + sizeof(buf), value);
    if (res.ec == std::errc()) out_.append(buf, res.ptr);
    else out_ += "0";
}

void JsonWriter::boolean(bool value) {
    beforeValue();
    out_ += value ? "true" : "false";
}

void JsonWriter::nullValue() {
    beforeValue();
    out_ += "null";
}

void JsonWriter::raw(std::string_view json) {
    beforeValue();
    out_.append(json);
}
