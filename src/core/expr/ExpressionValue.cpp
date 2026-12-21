#include "src/core/expr/ExpressionValue.hpp"

#include <cmath>
#include <cstdio>
#include <sstream>

namespace {

std::string numberText(double value) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.12g", value);
    return std::string(buffer);
}

std::string vectorText(const glm::vec4& v, int dimension) {
    std::string out = "(";
    for (int i = 0; i < dimension; ++i) {
        if (i > 0) out += ", ";
        out += numberText(static_cast<double>(v[static_cast<glm::length_t>(i)]));
    }
    out += ")";
    return out;
}

} // namespace

ExpressionValue ExpressionValue::null() {
    return ExpressionValue();
}

ExpressionValue ExpressionValue::boolean(bool value) {
    ExpressionValue out;
    out.type_ = Type::Bool;
    out.bool_ = value;
    return out;
}

ExpressionValue ExpressionValue::number(double value) {
    ExpressionValue out;
    out.type_ = Type::Number;
    out.number_ = value;
    return out;
}

ExpressionValue ExpressionValue::string(std::string value) {
    ExpressionValue out;
    out.type_ = Type::String;
    out.string_ = std::move(value);
    return out;
}

ExpressionValue ExpressionValue::vec2(float x, float y) {
    return vec2(glm::vec2(x, y));
}

ExpressionValue ExpressionValue::vec2(const glm::vec2& value) {
    ExpressionValue out;
    out.type_ = Type::Vec2;
    out.vec_ = glm::vec4(value.x, value.y, 0.0f, 0.0f);
    return out;
}

ExpressionValue ExpressionValue::vec3(const glm::vec3& value) {
    ExpressionValue out;
    out.type_ = Type::Vec3;
    out.vec_ = glm::vec4(value.x, value.y, value.z, 0.0f);
    return out;
}

ExpressionValue ExpressionValue::vec4(const glm::vec4& value) {
    ExpressionValue out;
    out.type_ = Type::Vec4;
    out.vec_ = value;
    return out;
}

ExpressionValue ExpressionValue::array(Array values) {
    ExpressionValue out;
    out.type_ = Type::Array;
    out.array_ = std::move(values);
    return out;
}

ExpressionValue ExpressionValue::record(Record entries) {
    ExpressionValue out;
    out.type_ = Type::Record;
    out.record_ = std::move(entries);
    return out;
}

const ExpressionValue* ExpressionValue::findField(std::string_view key) const {
    if (type_ != Type::Record) return nullptr;
    for (const auto& [name, value] : record_) {
        if (name == key) return &value;
    }
    return nullptr;
}

ExpressionValue* ExpressionValue::findField(std::string_view key) {
    if (type_ != Type::Record) return nullptr;
    for (auto& [name, value] : record_) {
        if (name == key) return &value;
    }
    return nullptr;
}

void ExpressionValue::setField(std::string key, ExpressionValue value) {
    if (type_ != Type::Record) {
        type_ = Type::Record;
        record_.clear();
    }
    for (auto& [name, existing] : record_) {
        if (name == key) {
            existing = std::move(value);
            return;
        }
    }
    record_.emplace_back(std::move(key), std::move(value));
}

std::size_t ExpressionValue::size() const {
    switch (type_) {
        case Type::Vec2: return 2;
        case Type::Vec3: return 3;
        case Type::Vec4: return 4;
        case Type::Array: return array_.size();
        case Type::Record: return record_.size();
        case Type::String: return string_.size();
        default: return 0;
    }
}

bool ExpressionValue::isFinite() const {
    switch (type_) {
        case Type::Number:
            return std::isfinite(number_);
        case Type::Vec2:
            return std::isfinite(vec_.x) && std::isfinite(vec_.y);
        case Type::Vec3:
            return std::isfinite(vec_.x) && std::isfinite(vec_.y) &&
                   std::isfinite(vec_.z);
        case Type::Vec4:
            return std::isfinite(vec_.x) && std::isfinite(vec_.y) &&
                   std::isfinite(vec_.z) && std::isfinite(vec_.w);
        case Type::Array:
            for (const ExpressionValue& item : array_) {
                if (!item.isFinite()) return false;
            }
            return true;
        case Type::Record:
            for (const auto& [name, value] : record_) {
                (void)name;
                if (!value.isFinite()) return false;
            }
            return true;
        default:
            return true;
    }
}

bool ExpressionValue::equals(const ExpressionValue& other) const {
    if (type_ != other.type_) return false;
    switch (type_) {
        case Type::Null:
            return true;
        case Type::Bool:
            return bool_ == other.bool_;
        case Type::Number:
            return number_ == other.number_;
        case Type::String:
            return string_ == other.string_;
        case Type::Vec2:
            return vec_.x == other.vec_.x && vec_.y == other.vec_.y;
        case Type::Vec3:
            return vec_.x == other.vec_.x && vec_.y == other.vec_.y &&
                   vec_.z == other.vec_.z;
        case Type::Vec4:
            return vec_ == other.vec_;
        case Type::Array:
            if (array_.size() != other.array_.size()) return false;
            for (std::size_t i = 0; i < array_.size(); ++i) {
                if (!array_[i].equals(other.array_[i])) return false;
            }
            return true;
        case Type::Record:
            if (record_.size() != other.record_.size()) return false;
            for (const auto& [key, value] : record_) {
                const ExpressionValue* peer = other.findField(key);
                if (!peer || !value.equals(*peer)) return false;
            }
            return true;
    }
    return false;
}

std::string ExpressionValue::describe() const {
    switch (type_) {
        case Type::Null: return "null";
        case Type::Bool: return bool_ ? "true" : "false";
        case Type::Number: return numberText(number_);
        case Type::String: return "\"" + string_ + "\"";
        case Type::Vec2: return "vec2" + vectorText(vec_, 2);
        case Type::Vec3: return "vec3" + vectorText(vec_, 3);
        case Type::Vec4: return "vec4" + vectorText(vec_, 4);
        case Type::Array: {
            std::string out = "[";
            for (std::size_t i = 0; i < array_.size(); ++i) {
                if (i > 0) out += ", ";
                out += array_[i].describe();
            }
            out += "]";
            return out;
        }
        case Type::Record: {
            std::string out = "{";
            for (std::size_t i = 0; i < record_.size(); ++i) {
                if (i > 0) out += ", ";
                out += record_[i].first + ": " + record_[i].second.describe();
            }
            out += "}";
            return out;
        }
    }
    return "?";
}

const char* ExpressionValue::typeName(Type type) {
    switch (type) {
        case Type::Null: return "null";
        case Type::Bool: return "bool";
        case Type::Number: return "number";
        case Type::String: return "string";
        case Type::Vec2: return "vec2";
        case Type::Vec3: return "vec3";
        case Type::Vec4: return "vec4";
        case Type::Array: return "array";
        case Type::Record: return "record";
    }
    return "unknown";
}
