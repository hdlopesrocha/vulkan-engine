#include "src/server/Value.hpp"

#include <utility>

namespace agentjson {

const std::string& Value::asString() const {
    static const std::string empty;
    return type_ == Type::String ? string_ : empty;
}

const Value* Value::find(std::string_view key) const {
    if (type_ != Type::Object) return nullptr;
    auto it = object_.find(std::string(key));
    return it == object_.end() ? nullptr : &it->second;
}

Value& Value::operator[](const std::string& key) {
    if (type_ != Type::Object) {
        type_ = Type::Object;
        array_.clear();
        string_.clear();
    }
    return object_[key];
}

void Value::push(Value v) {
    if (type_ != Type::Array) {
        type_ = Type::Array;
        object_.clear();
        string_.clear();
    }
    array_.push_back(std::move(v));
}

std::string Value::getString(std::string_view key, const std::string& fallback) const {
    const Value* v = find(key);
    return v && v->isString() ? v->asString() : fallback;
}

double Value::getNumber(std::string_view key, double fallback) const {
    const Value* v = find(key);
    return v && v->isNumber() ? v->asNumber() : fallback;
}

int Value::getInt(std::string_view key, int fallback) const {
    return static_cast<int>(getNumber(key, static_cast<double>(fallback)));
}

bool Value::getBool(std::string_view key, bool fallback) const {
    const Value* v = find(key);
    return v && v->isBool() ? v->asBool() : fallback;
}

} // namespace agentjson
