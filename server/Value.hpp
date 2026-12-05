#pragma once

// Dependency-free JSON value tree used by the agent control API and by the
// scene/app code that builds command responses. The parser/writer and the
// base64 helpers live in AgentApi.hpp; this header owns only the value type.

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <utility>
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
    const std::string& asString() const;

    const std::vector<Value>& items() const { return array_; }
    std::vector<Value>& items() { return array_; }

    const std::map<std::string, Value>& fields() const { return object_; }
    std::map<std::string, Value>& fields() { return object_; }

    const Value* find(std::string_view key) const;

    Value& operator[](const std::string& key);

    void push(Value v);

    // Convenience typed accessors for command payloads.
    std::string getString(std::string_view key, const std::string& fallback = {}) const;
    double getNumber(std::string_view key, double fallback = 0.0) const;
    int getInt(std::string_view key, int fallback = 0) const;
    bool getBool(std::string_view key, bool fallback = false) const;

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    std::vector<Value> array_;
    std::map<std::string, Value> object_;
};

} // namespace agentjson
