#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Minimal dependency-free JSON document model plus a parser for the trusted
// repository data the engine reads (the OSM GeoJSON extract under
// forest/). The parser accepts the full JSON grammar and reports malformed
// input as an error instead of throwing; callers own their schema handling.
//
// The document is deliberately generic: GeoJSON features keep their property
// order, which is what the forest reader relies on.
namespace geojson {

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<Value> array;
    std::vector<std::pair<std::string, Value>> object;

    // Returns the member called `key` for objects, nullptr otherwise.
    const Value *find(std::string_view key) const;

    // Returns the string payload, or nullptr when this is not a string.
    const std::string *asString() const;

    bool isArray() const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }
};

// Parses `text` into a document. Returns false and fills `error` when the text
// is not valid JSON; `value` is then left empty.
bool parse(const std::string &text, Value &value, std::string &error);

// Reads a whole file and parses it. Returns false with a descriptive `error`
// when the file cannot be opened, is empty or is not valid JSON.
bool parseFile(const std::string &path, Value &value, std::string &error);

}  // namespace geojson
