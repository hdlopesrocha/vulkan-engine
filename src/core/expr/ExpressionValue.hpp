#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

// Tagged value used by the scene-program expression language. Numbers are
// stored as double; vector constructors exist so SDF/transform APIs can consume
// them without an intermediate representation. Arrays and records keep their
// authored order (records are ordered maps) so expression evaluation and scene
// stamping are deterministic.
class ExpressionValue {
public:
    enum class Type { Null, Bool, Number, String, Vec2, Vec3, Vec4, Array, Record };

    using Array = std::vector<ExpressionValue>;
    using Record = std::vector<std::pair<std::string, ExpressionValue>>;

    ExpressionValue() = default;

    static ExpressionValue null();
    static ExpressionValue boolean(bool value);
    static ExpressionValue number(double value);
    static ExpressionValue string(std::string value);
    static ExpressionValue vec2(float x, float y);
    static ExpressionValue vec2(const glm::vec2& value);
    static ExpressionValue vec3(const glm::vec3& value);
    static ExpressionValue vec4(const glm::vec4& value);
    static ExpressionValue array(Array values);
    static ExpressionValue record(Record entries);

    Type type() const { return type_; }
    bool isNull() const { return type_ == Type::Null; }
    bool isBool() const { return type_ == Type::Bool; }
    bool isNumber() const { return type_ == Type::Number; }
    bool isString() const { return type_ == Type::String; }
    bool isVec2() const { return type_ == Type::Vec2; }
    bool isVec3() const { return type_ == Type::Vec3; }
    bool isVec4() const { return type_ == Type::Vec4; }
    bool isArray() const { return type_ == Type::Array; }
    bool isRecord() const { return type_ == Type::Record; }
    bool isVector() const {
        return type_ == Type::Vec2 || type_ == Type::Vec3 || type_ == Type::Vec4;
    }
    bool isNumeric() const { return type_ == Type::Number || isVector(); }

    bool boolValue() const { return bool_; }
    double numberValue() const { return number_; }
    const std::string& stringValue() const { return string_; }
    glm::vec2 vec2Value() const { return glm::vec2(vec_.x, vec_.y); }
    glm::vec3 vec3Value() const { return glm::vec3(vec_.x, vec_.y, vec_.z); }
    glm::vec4 vec4Value() const { return vec_; }

    const Array& arrayItems() const { return array_; }
    Array& arrayItems() { return array_; }
    const Record& recordFields() const { return record_; }
    Record& recordFields() { return record_; }

    const ExpressionValue* findField(std::string_view key) const;
    ExpressionValue* findField(std::string_view key);
    void setField(std::string key, ExpressionValue value);

    // Array/record/string element count, or vector component count.
    std::size_t size() const;

    // True when every number/vector component in this value (recursively) is
    // finite. Non-finite numbers are rejected by the evaluator.
    bool isFinite() const;

    // Deep value equality. Records compare by key set and values (ordered map
    // semantics), independent of field insertion order.
    bool equals(const ExpressionValue& other) const;

    // Compact human-readable form used in diagnostics/tests.
    std::string describe() const;

    static const char* typeName(Type type);

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double number_ = 0.0;
    std::string string_;
    glm::vec4 vec_{0.0f};
    Array array_;
    Record record_;
};
