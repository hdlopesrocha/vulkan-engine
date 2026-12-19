#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

// Deterministic pretty-printing JSON writer used by the animation project
// and render-manifest documents. Keys and values are emitted in caller order
// with two-space indentation; numbers use the shortest round-trip decimal
// representation so files are stable and locale independent.
class JsonWriter {
public:
    JsonWriter();

    void beginObject();
    void endObject();
    void beginArray();
    void endArray();
    void key(std::string_view key);
    void string(std::string_view value);
    void number(double value);
    void integer(long long value);
    void boolean(bool value);
    void nullValue();
    void raw(std::string_view json);

    const std::string& str() const { return out_; }

private:
    struct Scope {
        bool object = true;
        bool first = true;
    };

    void beforeValue();
    void newlineIndent(size_t depth);
    static void appendEscaped(std::string_view value, std::string& out);

    std::string out_;
    std::vector<Scope> stack_;
    bool expectingValue_ = false;
};
