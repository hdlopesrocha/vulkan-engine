# Expression core API

```cpp
struct ExpressionLimits {
    std::size_t maxParseDepth = 128;
    std::size_t maxParseNodes = 16384;
    std::size_t maxEvalDepth = 256;
    std::size_t maxEvalSteps = 10000000;
    std::size_t maxCallDepth = 64;
    std::size_t maxArrayLength = 100000;
};
```

## `ExpressionValue`

```cpp
class ExpressionValue {
public:
    enum class Type { Null, Bool, Number, String, Vec2, Vec3, Vec4, Array, Record };
    using Array = std::vector<ExpressionValue>;
    using Record = std::vector<std::pair<std::string, ExpressionValue>>;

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

    Type type() const;
    bool isNull/isBool/isNumber/isString/isVec2/isVec3/isVec4/isArray/isRecord/isVector/isNumeric() const;
    bool boolValue() const;
    double numberValue() const;
    const std::string& stringValue() const;
    glm::vec2 vec2Value() const;
    glm::vec3 vec3Value() const;
    glm::vec4 vec4Value() const;
    const Array& arrayItems() const; Array& arrayItems();
    const Record& recordFields() const; Record& recordFields();
    const ExpressionValue* findField(std::string_view key) const;
    ExpressionValue* findField(std::string_view key);
    void setField(std::string key, ExpressionValue value);
    std::size_t size() const;
    bool isFinite() const;
    bool equals(const ExpressionValue& other) const;
    std::string describe() const;
    static const char* typeName(Type type);
};
```

## `Expression`

```cpp
class Expression {
public:
    Expression();
    static Expression compile(std::string_view source,
                              const ExpressionLimits& limits = ExpressionLimits(),
                              std::string* error = nullptr);
    bool valid() const;
    const std::string& error() const;
    const std::string& source() const;
    std::size_t nodeCount() const;
};
```

## `ExpressionEvaluator`

```cpp
class ExpressionEvaluator {
public:
    using HostCall = std::function<bool(
        std::string_view name, std::span<const ExpressionValue> args,
        ExpressionValue& result, std::string& error)>;

    explicit ExpressionEvaluator(const ExpressionLimits& limits = ExpressionLimits());

    const ExpressionLimits& limits() const;
    void setHostCall(HostCall host);          // unknown/direct user-function calls
    void resetBudget();
    std::size_t stepsUsed() const;

    Expression compileCached(std::string_view source, std::string& error);
    bool evaluate(const Expression& expression, ExpressionValue& result,
                  std::string& error);
    bool evaluateSource(std::string_view source, ExpressionValue& result,
                        std::string& error);

    void pushScope();
    void popScope();
    std::size_t scopeDepth() const;
    bool declare(std::string_view name, ExpressionValue value, std::string& error);
    bool assign(std::string_view name, const ExpressionValue& value,
                std::string& error);
    bool lookup(std::string_view name, ExpressionValue& result) const;
    bool hasVariable(std::string_view name) const;

    static bool isValidIdentifier(std::string_view name);
    static bool isBuiltinFunction(std::string_view name);
    static bool isBuiltinConstant(std::string_view name);
    static bool isReservedWord(std::string_view name);
};
```

The evaluator's constructor installs one bottom scope holding `pi`, `halfPi`,
`tau`. `compileCached`/`evaluateSource` parse each unique source string once and
cache the compiled AST for the evaluator's lifetime. The host callback receives
calls to non-built-in function names; built-in `call("name", args...)` routes to
the same host path (or another built-in). `ExpressionEvaluator` has no mutable
globals. The expression core is used by `SceneProgramScene`
(`src/world/scenes/program/`); `scripts/test_scene_program.sh` (176 checks)
covers this API and the program runner, including hash parity with the
historical Football Stadium hash helpers. See [README.md](README.md) for the
syntax and built-in catalogue.
