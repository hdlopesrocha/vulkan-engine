# Composite SDF brush API

## Types

```cpp
enum class CompositeOperationType : uint32_t {
    Union = 0, Intersection = 1, Subtraction = 2,
    SmoothUnion = 3, SmoothIntersection = 4, SmoothSubtraction = 5,
    Blend = 6,
};
constexpr bool isSmoothOperation(CompositeOperationType);
constexpr std::string_view compositeOperationName(CompositeOperationType);

struct UnionParameters {};
struct IntersectionParameters {};
struct SubtractionParameters {};
struct SmoothOperationParameters { float k = 0.5f; };
struct BlendParameters { float factor = 0.5f; };

struct BrushOperand {
    uint32_t index = 0;
    bool isOperation = false;
    static BrushOperand primitive(uint32_t index);
    static BrushOperand operation(uint32_t index);
};

struct CompositePrimitive { /* BrushEntry SDF fields (sdfType 0..12, prism fields); see header */ };
CompositePrimitive compositePrimitiveFromEntry(const BrushEntry&);

struct OperationNode {
    using Parameters = std::variant<UnionParameters, IntersectionParameters,
                                    SubtractionParameters, SmoothOperationParameters,
                                    BlendParameters>;
    CompositeOperationType type;
    Parameters parameters;
    std::vector<BrushOperand> operands;
};

struct CompositeBrushValidation {
    bool valid;
    std::string message;
    uint32_t elementIndex;
    explicit operator bool() const;
};
```

## Authoritative model

```cpp
class CompositeBrush {
    uint32_t addPrimitive(const CompositePrimitive&);
    uint32_t addOperation(CompositeOperationType, std::span<const BrushOperand>,
                          const OperationNode::Parameters&);
    CompositePrimitive* primitive(uint32_t);
    const CompositePrimitive* primitive(uint32_t) const;
    OperationNode* operation(uint32_t);
    const OperationNode* operation(uint32_t) const;
    void setPrimitive(uint32_t, const CompositePrimitive&);
    void setParameters(uint32_t, const OperationNode::Parameters&);
    void setOperand(uint32_t operation, uint32_t operandIndex, BrushOperand);
    void appendOperand(uint32_t, BrushOperand);
    void removeOperand(uint32_t, uint32_t);
    void setRoot(BrushOperand);
    BrushOperand root() const;
    bool hasRoot() const;
    size_t primitiveCount() const;
    size_t operationCount() const;
    uint64_t revision() const;
    void clear();
};
```

## Evaluation, compilation, serialization

```cpp
class CompositeBrushEvaluator {
    CompositeBrushEvaluator(const CompositeBrush&, SvgShapeLoader loader = nullptr);
    float evaluate(const glm::vec3& p) const;
    bool valid() const;
    const BoundingSphere& bounds() const;
};

class CompositeBrushSdf : public SignedDistanceFunction {
    CompositeBrushSdf(const CompositeBrush&, SvgShapeLoader loader = nullptr);
    float distance(const glm::vec3&) const override;
    BoundingSphere getSphere(const Transformation&, float bias) const override;
    const BoundingSphere& bounds() const;
};

inline constexpr uint32_t kMaxCompositeDepth = 64;
inline constexpr uint32_t kMaxCompositeSlots = 256;
CompositeBrushValidation validateCompositeBrush(const CompositeBrush&);
CompiledCompositeBrush compileCompositeBrush(const CompositeBrush&);

class CompiledCompositeBrush {
    std::vector<CompositeInstruction> instructions;
    std::vector<glm::vec4> parameters;
    std::vector<CompositePrimitiveGpu> primitives;
    uint64_t sourceRevision;
    uint32_t resultSlot;
    bool valid;
    bool isUpToDateWith(const CompositeBrush&) const;
    void clear();
};

std::vector<uint8_t> serializeCompositeBrush(const CompositeBrush&);
bool deserializeCompositeBrush(std::span<const uint8_t>, CompositeBrush&);
```

The serializer binary format is magic `CMPSDFB2`, version 2; primitive records
append the prism fields (`prismSides`, `prismRadius`, `prismHalfDepth`) after
`svgTintFromFill`.

`compileCompositeBrush()` validates first, reserves contiguous operand-result
slots before emitting child subtrees, and appends instructions in post-order.
An empty/invalid input yields `valid == false`. Only
`isUpToDateWith()`-mismatching programs need recompilation.

## Complete BrushEntry JSON snapshots

```cpp
// BrushEntryJson.hpp
geojson::Value brushEntryToJson(const BrushEntry& entry);
bool brushEntryFromJson(const geojson::Value& node, BrushEntry& out,
                        std::string* error = nullptr);
```

Serializes every effective brush field (shape/operation/target layer/material,
transform, effect/falloff, secondary-SDF type/operation/segment/blend fields,
two-SDF interpolation target, SVG settings and recursive composite
primitives/operations/root) into a deterministic JSON object with a
`schemaVersion` field. Composite JSON omits derived revision/compiled data
and rebuilds the CPU value on decode; `brushEntryToJson()` round-trips exactly
for finite values. Animation brush commands use this codec so `CreateBrush`
and every `ApplyBrush` snapshot are self-contained and independent of later UI
edits. The `.vkscene` scene program is the other consumer:
`SceneProgram::parse()` decodes each entry of `sceneConfiguration.program.brushes`
with `brushEntryFromJson()` and validates/compiles composites. The Football
Stadium document embeds its eight complete graphs (`stadium-seat`,
`goal-frame`, `scoreboard`, `roof-support`, `advertising-board`, `handrail`,
`floodlight`, `bench`) there; there is no C++ built-in brush catalog. The
placed-composite placement arithmetic (rigid translation/rotation and uniform
or component scale baked into primitives) lives in `SceneProgramScene`.

`scripts/test_football_stadium_sdf.sh` parses the eight document brushes
directly out of `sceneConfiguration.program.brushes` via `BrushEntryJson` and
covers validation/compile/evaluation/serializer/JSON round-trips (168 checks);
`scripts/test_scene_program.sh` covers the generic program runner (176 checks).
