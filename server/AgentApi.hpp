#pragma once

// Small dependency-free JSON + base64 helpers for the agent control API.
//
// The engine already ships a binary chunk protocol (ChunkProtocol.hpp) for the
// bundled viewer. Agent clients (LLM tools, scripts, `websocat`) are far easier
// to drive with line-oriented JSON, so WebServer accepts WebSocket *text*
// frames as JSON commands and replies with JSON text frames. Nothing here
// depends on Vulkan, the scene or the transport; it is a tiny value tree with
// a recursive-descent parser and a deterministic writer.

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace agentjson {

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Value() = default;
    explicit Value(bool v) : type_(Type::Bool), bool_(v) {}
    explicit Value(double v) : type_(Type::Number), number_(v) {}
    explicit Value(int v) : type_(Type::Number), number_(static_cast<double>(v)) {}
    explicit Value(unsigned v) : type_(Type::Number), number_(static_cast<double>(v)) {}
    explicit Value(int64_t v) : type_(Type::Number), number_(static_cast<double>(v)) {}
    explicit Value(uint64_t v) : type_(Type::Number), number_(static_cast<double>(v)) {}
    explicit Value(float v) : type_(Type::Number), number_(static_cast<double>(v)) {}
    explicit Value(const char* v) : type_(Type::String), string_(v ? v : "") {}
    explicit Value(std::string v) : type_(Type::String), string_(std::move(v)) {}

    static Value array() {
        Value v;
        v.type_ = Type::Array;
        return v;
    }
    static Value object() {
        Value v;
        v.type_ = Type::Object;
        return v;
    }

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isArray() const { return type_ == Type::Array; }
    bool isObject() const { return type_ == Type::Object; }

    bool asBool(bool fallback = false) const {
        return type_ == Type::Bool ? bool_ : fallback;
    }
    double asNumber(double fallback = 0.0) const {
        return type_ == Type::Number ? number_ : fallback;
    }
    const std::string& asString() const {
        static const std::string empty;
        return type_ == Type::String ? string_ : empty;
    }

    const std::vector<Value>& items() const { return array_; }
    std::vector<Value>& items() { return array_; }

    const std::map<std::string, Value>& fields() const { return object_; }
    std::map<std::string, Value>& fields() { return object_; }

    const Value* find(std::string_view key) const {
        if (type_ != Type::Object) return nullptr;
        auto it = object_.find(std::string(key));
        return it == object_.end() ? nullptr : &it->second;
    }

    Value& operator[](const std::string& key) {
        if (type_ != Type::Object) {
            type_ = Type::Object;
            array_.clear();
            string_.clear();
        }
        return object_[key];
    }

    void push(Value v) {
        if (type_ != Type::Array) {
            type_ = Type::Array;
            object_.clear();
            string_.clear();
        }
        array_.push_back(std::move(v));
    }

    // Convenience typed accessors for command payloads.
    std::string getString(std::string_view key, const std::string& fallback = {}) const {
        const Value* v = find(key);
        return v && v->isString() ? v->asString() : fallback;
    }
    double getNumber(std::string_view key, double fallback = 0.0) const {
        const Value* v = find(key);
        return v && v->isNumber() ? v->asNumber() : fallback;
    }
    int getInt(std::string_view key, int fallback = 0) const {
        return static_cast<int>(getNumber(key, static_cast<double>(fallback)));
    }
    bool getBool(std::string_view key, bool fallback = false) const {
        const Value* v = find(key);
        return v && v->isBool() ? v->asBool() : fallback;
    }

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<Value> array_;
    std::map<std::string, Value> object_;
};

// Parses one complete JSON value. On failure `error` describes the first
// syntax problem and the returned value is Null. UTF-8 input is passed through;
// \uXXXX escapes (including surrogate pairs) are encoded as UTF-8.
Value parse(std::string_view text, std::string& error);

// Deterministic compact writer (object keys sorted). Non-finite numbers become
// null, so a dump is always valid JSON.
std::string dump(const Value& value);

// Standard base64 (RFC 4648, no line breaks) for binary image payloads.
std::string base64Encode(const uint8_t* data, size_t size);
std::string base64Encode(const std::vector<uint8_t>& data);

} // namespace agentjson
