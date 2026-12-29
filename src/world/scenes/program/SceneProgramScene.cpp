#include "src/world/scenes/program/SceneProgramScene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/expr/ExpressionEvaluator.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/BrushMode.hpp"
#include "src/core/types/SpaceType.hpp"
#include "src/geometry/brushes/brush/ContourRainbowBrushPainter.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/ContourRainbow.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"
#include "src/geometry/sdf/composition/CompositeBrushSdf.hpp"
#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/FiniteRepetitionDistanceFunction.hpp"
#include "src/geometry/sdf/operations/MultiUnionDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/GoalNetDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RoundedBoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/StadiumBowlDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/StadiumRoofDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TerracedStandDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/geometry/text/TextObject.hpp"
#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/layers/SdfModelImpostor.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/landmarks/document/ModelDocumentLibrary.hpp"
#include "src/world/scenes/program/detail/SceneProgramData.hpp"

namespace {

const geojson::Value* member(const geojson::Value& object, const char* key) {
    if (!object.isObject() || !key) return nullptr;
    for (const auto& [name, value] : object.object) {
        if (name == key) return &value;
    }
    return nullptr;
}

bool exactIntegerRange(double value, long long minimum, long long maximum,
                       long long& out) {
    if (!std::isfinite(value)) return false;
    if (std::floor(value) != value) return false;
    if (value < static_cast<double>(minimum) ||
        value > static_cast<double>(maximum)) {
        return false;
    }
    out = static_cast<long long>(value);
    return true;
}

bool countProduct(const glm::ivec3& counts, uint64_t& out) {
    if (counts.x < 0 || counts.y < 0 || counts.z < 0) return false;
    const uint64_t maxU64 = std::numeric_limits<uint64_t>::max();
    uint64_t total = static_cast<uint64_t>(counts.x);
    for (uint64_t factor :
         {static_cast<uint64_t>(counts.y), static_cast<uint64_t>(counts.z)}) {
        if (factor != 0 && total > maxU64 / factor) return false;
        total *= factor;
    }
    out = total;
    return true;
}

bool jsonLiteralToValue(const geojson::Value& node,
                        const ExpressionLimits& limits, std::size_t depth,
                        ExpressionValue& out, std::string& error) {
    if (depth > limits.maxParseDepth) {
        error = "literal nesting exceeds limit";
        return false;
    }
    switch (node.type) {
        case geojson::Value::Type::Null:
            out = ExpressionValue::null();
            return true;
        case geojson::Value::Type::Bool:
            out = ExpressionValue::boolean(node.boolean);
            return true;
        case geojson::Value::Type::Number:
            if (!std::isfinite(node.number)) {
                error = "non-finite number";
                return false;
            }
            out = ExpressionValue::number(node.number);
            return true;
        case geojson::Value::Type::String:
            out = ExpressionValue::string(node.string);
            return true;
        case geojson::Value::Type::Array: {
            if (node.array.size() > limits.maxArrayLength) {
                error = "array exceeds limit";
                return false;
            }
            ExpressionValue::Array values;
            values.reserve(node.array.size());
            for (const geojson::Value& item : node.array) {
                ExpressionValue value;
                if (!jsonLiteralToValue(item, limits, depth + 1, value, error))
                    return false;
                values.push_back(std::move(value));
            }
            out = ExpressionValue::array(std::move(values));
            return true;
        }
        case geojson::Value::Type::Object: {
            if (node.object.size() > limits.maxArrayLength) {
                error = "record exceeds field limit";
                return false;
            }
            ExpressionValue::Record fields;
            fields.reserve(node.object.size());
            for (const auto& [key, valueNode] : node.object) {
                for (const auto& [existing, existingValue] : fields) {
                    (void)existingValue;
                    if (existing == key) {
                        error = "duplicate object key '" + key + "'";
                        return false;
                    }
                }
                ExpressionValue value;
                if (!jsonLiteralToValue(valueNode, limits, depth + 1, value,
                                        error)) {
                    return false;
                }
                fields.emplace_back(key, std::move(value));
            }
            out = ExpressionValue::record(std::move(fields));
            return true;
        }
    }
    error = "unknown JSON literal type";
    return false;
}

bool resolveStepPayload(const geojson::Value& stepNode, std::string& op,
                        const geojson::Value*& payload, std::string& error) {
    if (!stepNode.isObject()) {
        error = "step must be an object";
        return false;
    }
    if (const geojson::Value* opNode = member(stepNode, "op")) {
        if (opNode->type != geojson::Value::Type::String) {
            error = "step.op must be a string";
            return false;
        }
        op = opNode->string;
        payload = &stepNode;
        return true;
    }
    if (stepNode.object.size() == 1 && stepNode.object[0].second.isObject()) {
        op = stepNode.object[0].first;
        payload = &stepNode.object[0].second;
        return true;
    }
    error = "step is missing 'op'";
    return false;
}

struct RotationSpec {
    float yawRad = 0.0f;
    float pitchRad = 0.0f;
    float rollRad = 0.0f;
    bool hasYaw = false;
};

struct TransformSpec {
    glm::vec3 translate{0.0f};
    glm::vec3 scale{1.0f};
    RotationSpec rotation;
};

struct LatticeSpec {
    glm::ivec3 counts{1, 1, 1};
    glm::vec3 spacing{1.0f};
    glm::vec3 origin{0.0f};
    TransformSpec transform;
    std::size_t totalCount = 0;
};

struct ImpostorEmission {
    std::size_t definitionIndex = static_cast<std::size_t>(-1);
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    bool hasYaw = false;
    float yawRad = 0.0f;
    float scale = 1.0f;
    float sway = 0.0f;
    glm::vec3 tint{1.0f};
};

struct ResolvedMaterial {
    std::string name;
    int base = 0;
    bool procedural = true;
    glm::vec3 hsv{0.0f, 0.5f, 0.5f};
    bool hasImpostorTint = false;
    glm::vec3 impostorTint{1.0f};
    bool hasContourRainbow = false;
    ContourRainbowConfig contourRainbow;
};

struct ShapeTree {
    std::vector<std::unique_ptr<SignedDistanceFunction>> nodes;
    std::vector<std::unique_ptr<text::TextObject>> texts;
    std::vector<std::unique_ptr<BrushEntry>> brushEntries;
    const SignedDistanceFunction* root = nullptr;
};

struct ShapeInfo {
    bool clampThickness = false;
    float thickness = 0.0f;
};

template <typename T, typename... Args>
const T* addSdfNode(ShapeTree& tree, Args&&... args) {
    auto node = std::make_unique<T>(std::forward<Args>(args)...);
    const T* raw = node.get();
    tree.nodes.push_back(std::move(node));
    return raw;
}

glm::quat safeQuat(const glm::quat& rotation) {
    return glm::length(rotation) > 1.0e-8f
               ? glm::normalize(rotation)
               : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
}

glm::quat quatFromRotation(const RotationSpec& rotation) {
    const glm::quat qx =
        glm::angleAxis(rotation.pitchRad, glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::quat qy =
        glm::angleAxis(rotation.yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::quat qz =
        glm::angleAxis(rotation.rollRad, glm::vec3(0.0f, 0.0f, 1.0f));
    return qy * qx * qz;
}

ContourRainbowConfig latticeContourConfig(const ContourRainbowConfig& source,
                                          const LatticeSpec& lattice) {
    ContourRainbowConfig config = source;
    config.quantizeToLattice = true;
    config.latticeCounts = lattice.counts;
    config.latticeSpacing = lattice.spacing;
    config.latticeOrigin = lattice.origin;
    config.latticeTranslate = lattice.transform.translate;
    config.latticeScale = lattice.transform.scale;
    config.latticeRotation =
        safeQuat(quatFromRotation(lattice.transform.rotation));
    return config;
}

glm::vec3 safeScaleVec(const glm::vec3& scale) {
    return glm::max(glm::abs(scale), glm::vec3(1.0e-4f));
}

// Generic placed-composite transform: identical arithmetic to the built-in
// catalog's transformComposite/createPlaced, extended to a component scale.
void transformCompositePlaced(CompositeBrush& composite,
                              const glm::vec3& position,
                              const glm::quat& rotation,
                              const glm::vec3& scale) {
    const glm::quat safeRot = safeQuat(rotation);
    const glm::vec3 safeScale = safeScaleVec(scale);
    for (uint32_t i = 0; i < composite.primitiveCount(); ++i) {
        const CompositePrimitive* source = composite.primitive(i);
        if (!source) continue;
        CompositePrimitive p = *source;
        p.translate = position + safeRot * (p.translate * safeScale);
        p.rot = glm::normalize(safeRot * p.rot);
        p.scale *= safeScale;
        composite.setPrimitive(i, p);
    }
}

void placeBrushEntry(const BrushEntry& source, const glm::vec3& position,
                     const glm::quat& rotation, const glm::vec3& scale,
                     BrushEntry& out) {
    out = source;
    const glm::quat safeRot = safeQuat(rotation);
    const glm::vec3 safeScale = safeScaleVec(scale);
    transformCompositePlaced(out.composite, position, safeRot, safeScale);
    out.translate = position;
    out.rot = safeRot;
    out.scale = safeScale;
    out.yaw = 0.0f;
    out.pitch = 0.0f;
    out.roll = 0.0f;
}

struct EvalScopeGuard {
    ExpressionEvaluator* evaluator = nullptr;
    ~EvalScopeGuard() {
        if (evaluator) evaluator->popScope();
    }
};

} // namespace

namespace {

class ProgramExecutor {
public:
    ProgramExecutor(
        const SceneProgramData& data,
        const std::vector<SceneContentBuilder::SceneLayerInfo>& layers,
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers);

    bool run(bool resetLayers = true);
    std::vector<SceneContentBuilder::LayerImpostorBinding> takeBindings();
    const std::vector<std::size_t>& layerStampCounts() const { return layerStampCounts_; }
    std::vector<std::string> referencedLayers() const {
        std::vector<std::string> names;
        scanBlockLayers(data_.steps, names);
        for (const SceneProgramFunctionData& function : data_.functions) {
            if (!function.expressionBody) scanBlockLayers(function.steps, names);
        }
        return names;
    }
    const std::string& error() const { return error_; }

private:
    enum class Signal { None, Return, Break, Continue };

    // Evaluation helpers.
    bool evalSource(const std::string& source, ExpressionValue& out,
                    const std::string& context, std::string& error);
    bool evalExpressionNode(const geojson::Value& node, ExpressionValue& out,
                            const std::string& context, std::string& error,
                            std::size_t depth = 0);
    bool evalNumber(const geojson::Value& node, const std::string& context,
                    double& out, std::string& error);
    bool evalInt(const geojson::Value& node, const std::string& context,
                 int& out, std::string& error);
    bool evalUInt32(const geojson::Value& node, const std::string& context,
                    uint32_t& out, std::string& error);
    bool evalBool(const geojson::Value& node, const std::string& context,
                  bool& out, std::string& error);
    bool evalStringLiteral(const geojson::Value& node, const std::string& context,
                           std::string& out, std::string& error);
    bool evalStringLiteralOrExpr(const geojson::Value& node,
                                 const std::string& context, std::string& out,
                                 std::string& error);
    bool evalVec2(const geojson::Value& node, const std::string& context,
                  glm::vec2& out, std::string& error);
    bool evalVec3(const geojson::Value& node, const std::string& context,
                  glm::vec3& out, std::string& error);
    bool evalVec3OrScalar(const geojson::Value& node, const std::string& context,
                          glm::vec3& out, std::string& error);
    bool valueToVec3(const ExpressionValue& value, const std::string& context,
                     glm::vec3& out, std::string& error);
    bool valueToVec2(const ExpressionValue& value, const std::string& context,
                     glm::vec2& out, std::string& error);
    bool evalCounts(const geojson::Value& node, const std::string& context,
                    glm::ivec3& out, std::string& error);
    bool evalLetValue(const geojson::Value* valueNode,
                      const geojson::Value* exprNode, const std::string& context,
                      ExpressionValue& out, std::string& error);
    bool parseRotation(const geojson::Value& object, const std::string& context,
                       RotationSpec& out, std::string& error);
    bool parseTransform(const geojson::Value* node, const std::string& context,
                        TransformSpec& out, std::string& error);
    bool parseLattice(const geojson::Value& payload, const std::string& context,
                      LatticeSpec& out, std::string& error);
    bool evalCondition(const geojson::Value& node, const std::string& context,
                       bool& out, std::string& error);

    // Detail policy and host functions.
    double resolvedDetailValue(double requested) const;
    double thicknessDetailValue(double thickness) const;
    bool hostCallback(std::string_view name,
                      std::span<const ExpressionValue> args,
                      ExpressionValue& result, std::string& error);
    bool hostDetailFunction(const std::string& name,
                            std::span<const ExpressionValue> args,
                            ExpressionValue& result, std::string& error);
    bool callUserFunction(const SceneProgramFunctionData& function,
                          std::span<const ExpressionValue> args,
                          ExpressionValue& result, std::string& error);

    // Layer management.
    int findLayerByName(const std::string& name) const;
    bool resolveLayerByName(const std::string& name, int& index,
                            std::string& error);
    bool resolveLayerNode(const geojson::Value* layerNode,
                          const std::string& context, int& index,
                          std::string& error);
    void scanStepLayers(const geojson::Value& stepNode,
                        std::vector<std::string>& names) const;
    void scanBlockLayers(const geojson::Value& block,
                         std::vector<std::string>& names) const;
    bool resetLayers(const std::vector<std::string>& targetNames,
                     std::vector<bool>& targeted, std::string& error);
    Octree::OctreeNodeDataHandler& updateHandlerFor(int layerIndex);
    Octree::OctreeNodeDataHandler& deleteHandlerFor(int layerIndex);

    // Materials.
    bool resolveMaterial(const geojson::Value* materialNode,
                         const std::string& context, ResolvedMaterial& out,
                         std::string& error);

    // Shapes.
    bool parseBias(const geojson::Value& payload, const std::string& context,
                   double defaultBias, float& out, std::string& error);
    bool buildShape(const geojson::Value& shape, ShapeTree& tree, ShapeInfo& info,
                    float defaultBias, const std::string& context,
                    std::string& error, std::size_t depth = 0);

    // Steps.
    bool executeBlock(const geojson::Value& block, const std::string& context,
                      int loopDepth, Signal& signal, ExpressionValue& returnValue,
                      std::string& error);
    bool executeStep(const geojson::Value& stepNode, const std::string& context,
                     int loopDepth, Signal& signal, ExpressionValue& returnValue,
                     std::string& error);
    bool executeStamp(const geojson::Value& payload, const std::string& context,
                      std::string& error);
    bool executeRepeat(const geojson::Value& payload, const std::string& context,
                       std::string& error);
    bool executeEmitInstances(const geojson::Value& payload,
                              const std::string& context, std::string& error);
    bool parseImpostorEmission(const geojson::Value& impostorNode,
                               const ResolvedMaterial* material,
                               const std::string& context,
                               ImpostorEmission& out, std::string& error);
    bool emitLatticeInstances(const LatticeSpec& lattice,
                              const ImpostorEmission& emission,
                              const ContourRainbowConfig* contourTint,
                              const std::string& context, std::string& error);

    // Impostor baking.
    bool bakeImpostors(std::string& error);

    const SceneProgramData& data_;
    const std::vector<SceneContentBuilder::SceneLayerInfo>& layers_;
    std::vector<Octree*>& octrees_;
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers_;
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers_;
    ExpressionEvaluator evaluator_;

    std::string error_;
    bool loadedMaterialsForced_ = false;
    std::vector<Octree::OctreeNodeDataHandler> fallbackUpdate_;
    std::vector<Octree::OctreeNodeDataHandler> fallbackDelete_;
    std::vector<bool> targeted_;
    std::vector<bool> precleared_;
    std::vector<bool> layerUsed_;
    std::vector<std::size_t> layerStampCounts_;

    std::vector<bool> impostorUsed_;
    std::vector<std::vector<LayerImpostorInstance>> impostorInstances_;
    std::vector<SceneContentBuilder::LayerImpostorBinding> bindings_;

    std::map<std::string, std::size_t> labelCounts_;
    std::size_t stamps_ = 0;
    std::size_t instances_ = 0;
    std::size_t loopIterations_ = 0;
    std::size_t functionDepth_ = 0;
};

ProgramExecutor::ProgramExecutor(
    const SceneProgramData& data,
    const std::vector<SceneContentBuilder::SceneLayerInfo>& layers,
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers)
    : data_(data),
      layers_(layers),
      octrees_(octrees),
      updateHandlers_(updateHandlers),
      deleteHandlers_(deleteHandlers),
      evaluator_(data.expressionLimits),
      loadedMaterialsForced_(std::getenv("VULKAN_SCENE_LOADED_MATERIALS") != nullptr),
      fallbackUpdate_(octrees.size()),
      fallbackDelete_(octrees.size()),
      targeted_(octrees.size(), false),
      precleared_(octrees.size(), false),
      layerUsed_(octrees.size(), false),
      layerStampCounts_(octrees.size(), 0),
      impostorUsed_(data.impostors.size(), false),
      impostorInstances_(data.impostors.size()) {
    const auto noop = [](const OctreeNodeData&) {};
    for (std::size_t i = 0; i < octrees.size(); ++i) {
        fallbackUpdate_[i] = Octree::OctreeNodeDataHandler(noop);
        fallbackDelete_[i] = Octree::OctreeNodeDataHandler(noop);
    }
}

double ProgramExecutor::resolvedDetailValue(double requested) const {
    for (const SceneProgramDetailBucket& bucket : data_.detailBuckets) {
        if (!bucket.hasMax || requested <= bucket.maxRequested) {
            return bucket.minSize;
        }
    }
    return data_.detailBuckets.empty() ? 0.40 : data_.detailBuckets.back().minSize;
}

double ProgramExecutor::thicknessDetailValue(double thickness) const {
    const double t = std::max(thickness, 0.0);
    for (const SceneProgramThicknessBucket& bucket : data_.thicknessBuckets) {
        if (t >= bucket.minThickness) return bucket.minSize;
    }
    return data_.thicknessBuckets.empty() ? 0.05 : data_.thicknessBuckets.back().minSize;
}

bool ProgramExecutor::evalSource(const std::string& source,
                                 ExpressionValue& out,
                                 const std::string& context,
                                 std::string& error) {
    std::string evalError;
    if (!evaluator_.evaluateSource(source, out, evalError)) {
        error = context + ": " + (evalError.empty() ? "expression failed" : evalError);
        return false;
    }
    if (!out.isFinite()) {
        error = context + ": non-finite expression result";
        return false;
    }
    return true;
}

bool ProgramExecutor::evalExpressionNode(const geojson::Value& node,
                                         ExpressionValue& out,
                                         const std::string& context,
                                         std::string& error,
                                         std::size_t depth) {
    if (depth > data_.expressionLimits.maxParseDepth) {
        error = context + ": expression/value nesting exceeds limit";
        return false;
    }
    if (node.type == geojson::Value::Type::String) {
        return evalSource(node.string, out, context, error);
    }
    if (node.isObject()) {
        if (const geojson::Value* expr = member(node, "expr")) {
            if (expr->type != geojson::Value::Type::String) {
                error = context + ".expr must be a string";
                return false;
            }
            return evalSource(expr->string, out, context, error);
        }
        if (const geojson::Value* value = member(node, "value")) {
            std::string literalError;
            if (!jsonLiteralToValue(*value, data_.expressionLimits, depth + 1, out,
                                    literalError)) {
                error = context + ": " + literalError;
                return false;
            }
            return true;
        }
    }
    std::string literalError;
    if (!jsonLiteralToValue(node, data_.expressionLimits, depth + 1, out,
                            literalError)) {
        error = context + ": " + literalError;
        return false;
    }
    return true;
}

bool ProgramExecutor::evalNumber(const geojson::Value& node,
                                 const std::string& context, double& out,
                                 std::string& error) {
    if (node.type == geojson::Value::Type::Number) {
        if (!std::isfinite(node.number)) {
            error = context + ": non-finite number";
            return false;
        }
        out = node.number;
        return true;
    }
    ExpressionValue value;
    if (!evalExpressionNode(node, value, context, error)) return false;
    if (!value.isNumber()) {
        error = context + " expects a number, got " +
                std::string(ExpressionValue::typeName(value.type()));
        return false;
    }
    out = value.numberValue();
    if (!std::isfinite(out)) {
        error = context + ": non-finite number";
        return false;
    }
    return true;
}

bool ProgramExecutor::evalInt(const geojson::Value& node,
                              const std::string& context, int& out,
                              std::string& error) {
    double value = 0.0;
    if (!evalNumber(node, context, value, error)) return false;
    long long integer = 0;
    if (!exactIntegerRange(value, std::numeric_limits<int>::min(),
                           std::numeric_limits<int>::max(), integer)) {
        error = context + " expects a 32-bit integer";
        return false;
    }
    out = static_cast<int>(integer);
    return true;
}

bool ProgramExecutor::evalUInt32(const geojson::Value& node,
                                 const std::string& context, uint32_t& out,
                                 std::string& error) {
    double value = 0.0;
    if (!evalNumber(node, context, value, error)) return false;
    long long integer = 0;
    if (!exactIntegerRange(value, 0, 4294967295LL, integer)) {
        error = context + " expects an unsigned 32-bit integer";
        return false;
    }
    out = static_cast<uint32_t>(integer);
    return true;
}

bool ProgramExecutor::evalBool(const geojson::Value& node,
                               const std::string& context, bool& out,
                               std::string& error) {
    if (node.type == geojson::Value::Type::Bool) {
        out = node.boolean;
        return true;
    }
    ExpressionValue value;
    if (!evalExpressionNode(node, value, context, error)) return false;
    if (!value.isBool()) {
        error = context + " expects a bool, got " +
                std::string(ExpressionValue::typeName(value.type()));
        return false;
    }
    out = value.boolValue();
    return true;
}

bool ProgramExecutor::evalStringLiteral(const geojson::Value& node,
                                        const std::string& context,
                                        std::string& out, std::string& error) {
    if (node.type == geojson::Value::Type::String) {
        out = node.string;
        return true;
    }
    if (node.isObject()) {
        if (const geojson::Value* expr = member(node, "expr")) {
            if (expr->type != geojson::Value::Type::String) {
                error = context + ".expr must be a string";
                return false;
            }
            ExpressionValue value;
            if (!evalSource(expr->string, value, context, error)) return false;
            if (!value.isString()) {
                error = context + " expects a string, got " +
                        std::string(ExpressionValue::typeName(value.type()));
                return false;
            }
            out = value.stringValue();
            return true;
        }
        if (const geojson::Value* value = member(node, "value")) {
            return evalStringLiteral(*value, context, out, error);
        }
    }
    error = context + " must be a string or {expr: ...}";
    return false;
}

bool ProgramExecutor::evalStringLiteralOrExpr(const geojson::Value& node,
                                              const std::string& context,
                                              std::string& out,
                                              std::string& error) {
    return evalStringLiteral(node, context, out, error);
}

bool ProgramExecutor::valueToVec2(const ExpressionValue& value,
                                  const std::string& context, glm::vec2& out,
                                  std::string& error) {
    if (value.isVec2()) {
        out = value.vec2Value();
        return true;
    }
    if (value.isArray() && value.arrayItems().size() == 2 &&
        value.arrayItems()[0].isNumber() && value.arrayItems()[1].isNumber()) {
        const double x = value.arrayItems()[0].numberValue();
        const double y = value.arrayItems()[1].numberValue();
        if (std::isfinite(x) && std::isfinite(y)) {
            out = glm::vec2(static_cast<float>(x), static_cast<float>(y));
            return true;
        }
    }
    error = context + " expects a vec2, got " +
            std::string(ExpressionValue::typeName(value.type()));
    return false;
}

bool ProgramExecutor::valueToVec3(const ExpressionValue& value,
                                  const std::string& context, glm::vec3& out,
                                  std::string& error) {
    if (value.isVec3()) {
        out = value.vec3Value();
        return true;
    }
    if (value.isArray() && value.arrayItems().size() == 3) {
        glm::vec3 components(0.0f);
        for (int i = 0; i < 3; ++i) {
            const ExpressionValue& item = value.arrayItems()[static_cast<std::size_t>(i)];
            if (!item.isNumber() || !std::isfinite(item.numberValue())) {
                error = context + " expects three finite numbers";
                return false;
            }
            components[i] = static_cast<float>(item.numberValue());
        }
        out = components;
        return true;
    }
    error = context + " expects a vec3, got " +
            std::string(ExpressionValue::typeName(value.type()));
    return false;
}

bool ProgramExecutor::evalVec2(const geojson::Value& node,
                               const std::string& context, glm::vec2& out,
                               std::string& error) {
    if (node.isArray()) {
        if (node.array.size() != 2) {
            error = context + " expects 2 components";
            return false;
        }
        double x = 0.0;
        double y = 0.0;
        if (!evalNumber(node.array[0], context + "[0]", x, error) ||
            !evalNumber(node.array[1], context + "[1]", y, error)) {
            return false;
        }
        out = glm::vec2(static_cast<float>(x), static_cast<float>(y));
        return true;
    }
    ExpressionValue value;
    if (!evalExpressionNode(node, value, context, error)) return false;
    return valueToVec2(value, context, out, error);
}

bool ProgramExecutor::evalVec3(const geojson::Value& node,
                               const std::string& context, glm::vec3& out,
                               std::string& error) {
    if (node.isArray()) {
        if (node.array.size() != 3) {
            error = context + " expects 3 components";
            return false;
        }
        glm::vec3 components(0.0f);
        for (int i = 0; i < 3; ++i) {
            double component = 0.0;
            if (!evalNumber(node.array[static_cast<std::size_t>(i)],
                            context + "[" + std::to_string(i) + "]", component,
                            error)) {
                return false;
            }
            components[i] = static_cast<float>(component);
        }
        out = components;
        return true;
    }
    ExpressionValue value;
    if (!evalExpressionNode(node, value, context, error)) return false;
    return valueToVec3(value, context, out, error);
}

bool ProgramExecutor::evalVec3OrScalar(const geojson::Value& node,
                                       const std::string& context,
                                       glm::vec3& out, std::string& error) {
    if (node.type == geojson::Value::Type::Number) {
        double value = 0.0;
        if (!evalNumber(node, context, value, error)) return false;
        out = glm::vec3(static_cast<float>(value));
        return true;
    }
    if (node.isArray()) return evalVec3(node, context, out, error);
    ExpressionValue value;
    if (!evalExpressionNode(node, value, context, error)) return false;
    if (value.isNumber()) {
        const float component = static_cast<float>(value.numberValue());
        out = glm::vec3(component);
        return true;
    }
    return valueToVec3(value, context, out, error);
}

bool ProgramExecutor::evalCounts(const geojson::Value& node,
                                 const std::string& context, glm::ivec3& out,
                                 std::string& error) {
    auto toCount = [&](const geojson::Value& componentNode,
                       const std::string& componentContext, int& result) -> bool {
        double value = 0.0;
        if (!evalNumber(componentNode, componentContext, value, error))
            return false;
        long long integer = 0;
        if (!exactIntegerRange(value, 0, std::numeric_limits<int>::max(),
                               integer)) {
            error = componentContext + " must be a non-negative integer";
            return false;
        }
        result = static_cast<int>(integer);
        return true;
    };
    if (node.isArray()) {
        if (node.array.size() != 3) {
            error = context + " expects a scalar or vec3 count";
            return false;
        }
        int x = 0, y = 0, z = 0;
        if (!toCount(node.array[0], context + "[0]", x) ||
            !toCount(node.array[1], context + "[1]", y) ||
            !toCount(node.array[2], context + "[2]", z)) {
            return false;
        }
        out = glm::ivec3(x, y, z);
        return true;
    }
    ExpressionValue value;
    if (!evalExpressionNode(node, value, context, error)) return false;
    if (value.isNumber()) {
        long long integer = 0;
        if (!exactIntegerRange(value.numberValue(), 0,
                               std::numeric_limits<int>::max(), integer)) {
            error = context + " must be a non-negative integer";
            return false;
        }
        out = glm::ivec3(static_cast<int>(integer), 1, 1);
        return true;
    }
    if (value.isVec3()) {
        const glm::vec3 v = value.vec3Value();
        for (int i = 0; i < 3; ++i) {
            long long integer = 0;
            if (!exactIntegerRange(static_cast<double>(v[i]), 0,
                                   std::numeric_limits<int>::max(), integer)) {
                error = context + " components must be non-negative integers";
                return false;
            }
            out[i] = static_cast<int>(integer);
        }
        return true;
    }
    if (value.isArray() && value.arrayItems().size() == 3) {
        for (int i = 0; i < 3; ++i) {
            const ExpressionValue& item =
                value.arrayItems()[static_cast<std::size_t>(i)];
            long long integer = 0;
            if (!item.isNumber() ||
                !exactIntegerRange(item.numberValue(), 0,
                                   std::numeric_limits<int>::max(), integer)) {
                error = context + " components must be non-negative integers";
                return false;
            }
            out[i] = static_cast<int>(integer);
        }
        return true;
    }
    error = context + " expects a number or vec3/array count";
    return false;
}

bool ProgramExecutor::evalLetValue(const geojson::Value* valueNode,
                                   const geojson::Value* exprNode,
                                   const std::string& context,
                                   ExpressionValue& out, std::string& error) {
    if (exprNode) {
        if (exprNode->type != geojson::Value::Type::String) {
            error = context + ".expr must be a string";
            return false;
        }
        return evalSource(exprNode->string, out, context, error);
    }
    if (!valueNode) {
        error = context + " requires 'value' or 'expr'";
        return false;
    }
    if (valueNode->isObject()) {
        if (const geojson::Value* expr = member(*valueNode, "expr")) {
            if (expr->type != geojson::Value::Type::String) {
                error = context + ".expr must be a string";
                return false;
            }
            return evalSource(expr->string, out, context, error);
        }
        if (const geojson::Value* value = member(*valueNode, "value")) {
            std::string literalError;
            if (!jsonLiteralToValue(*value, data_.expressionLimits, 0, out,
                                    literalError)) {
                error = context + ": " + literalError;
                return false;
            }
            return true;
        }
    }
    std::string literalError;
    if (!jsonLiteralToValue(*valueNode, data_.expressionLimits, 0, out,
                            literalError)) {
        error = context + ": " + literalError;
        return false;
    }
    return true;
}

bool ProgramExecutor::evalCondition(const geojson::Value& node,
                                    const std::string& context, bool& out,
                                    std::string& error) {
    if (node.type == geojson::Value::Type::Bool) {
        out = node.boolean;
        return true;
    }
    ExpressionValue value;
    if (!evalExpressionNode(node, value, context, error)) return false;
    if (!value.isBool()) {
        error = context + " expects a bool condition, got " +
                std::string(ExpressionValue::typeName(value.type()));
        return false;
    }
    out = value.boolValue();
    return true;
}

bool ProgramExecutor::parseRotation(const geojson::Value& object,
                                    const std::string& context,
                                    RotationSpec& out, std::string& error) {
    out = RotationSpec{};
    const geojson::Value* yaw = member(object, "yaw");
    const geojson::Value* yawDeg = member(object, "yawDeg");
    const geojson::Value* yawRad = member(object, "yawRad");
    const geojson::Value* pitch = member(object, "pitch");
    const geojson::Value* pitchDeg = member(object, "pitchDeg");
    const geojson::Value* pitchRad = member(object, "pitchRad");
    const geojson::Value* roll = member(object, "roll");
    const geojson::Value* rollDeg = member(object, "rollDeg");
    const geojson::Value* rollRad = member(object, "rollRad");
    const geojson::Value* rotation = member(object, "rotation");
    const geojson::Value* rotationDeg = member(object, "rotationDeg");
    const geojson::Value* rotationRad = member(object, "rotationRad");

    const int yawCount = (yaw ? 1 : 0) + (yawDeg ? 1 : 0) + (yawRad ? 1 : 0);
    const int pitchCount = (pitch ? 1 : 0) + (pitchDeg ? 1 : 0) + (pitchRad ? 1 : 0);
    const int rollCount = (roll ? 1 : 0) + (rollDeg ? 1 : 0) + (rollRad ? 1 : 0);
    const int rotationCount =
        (rotation ? 1 : 0) + (rotationDeg ? 1 : 0) + (rotationRad ? 1 : 0);
    if (yawCount > 1 || pitchCount > 1 || rollCount > 1) {
        error = context + ": specify only one of yaw/yawDeg/yawRad, "
                          "pitch/pitchDeg/pitchRad, roll/rollDeg/rollRad";
        return false;
    }
    if (rotationCount > 1) {
        error = context + ": specify only one of rotation/rotationDeg/rotationRad";
        return false;
    }
    if (rotationCount > 0 && (yawCount + pitchCount + rollCount) > 0) {
        error = context + ": specify either rotation or yaw/pitch/roll, not both";
        return false;
    }
    auto readDegrees = [&](const geojson::Value* node, const char* name,
                           float& outRad) -> bool {
        double value = 0.0;
        if (!evalNumber(*node, context + "." + name, value, error)) return false;
        outRad = glm::radians(static_cast<float>(value));
        return true;
    };
    auto readRadians = [&](const geojson::Value* node, const char* name,
                           float& outRad) -> bool {
        double value = 0.0;
        if (!evalNumber(*node, context + "." + name, value, error)) return false;
        outRad = static_cast<float>(value);
        return true;
    };
    if (yaw) {
        if (!readDegrees(yaw, "yaw", out.yawRad)) return false;
        out.hasYaw = true;
    } else if (yawDeg) {
        if (!readDegrees(yawDeg, "yawDeg", out.yawRad)) return false;
        out.hasYaw = true;
    } else if (yawRad) {
        if (!readRadians(yawRad, "yawRad", out.yawRad)) return false;
        out.hasYaw = true;
    }
    if (pitch) {
        if (!readDegrees(pitch, "pitch", out.pitchRad)) return false;
    } else if (pitchDeg) {
        if (!readDegrees(pitchDeg, "pitchDeg", out.pitchRad)) return false;
    } else if (pitchRad) {
        if (!readRadians(pitchRad, "pitchRad", out.pitchRad)) return false;
    }
    if (roll) {
        if (!readDegrees(roll, "roll", out.rollRad)) return false;
    } else if (rollDeg) {
        if (!readDegrees(rollDeg, "rollDeg", out.rollRad)) return false;
    } else if (rollRad) {
        if (!readRadians(rollRad, "rollRad", out.rollRad)) return false;
    }
    if (rotation || rotationDeg || rotationRad) {
        const geojson::Value* chosen = rotation ? rotation
                                                : (rotationDeg ? rotationDeg
                                                               : rotationRad);
        const bool radians = rotationRad != nullptr;
        glm::vec3 euler(0.0f);
        if (!evalVec3(*chosen, context + ".rotation", euler, error)) return false;
        if (radians) {
            out.yawRad = euler.x;
            out.pitchRad = euler.y;
            out.rollRad = euler.z;
        } else {
            out.yawRad = glm::radians(euler.x);
            out.pitchRad = glm::radians(euler.y);
            out.rollRad = glm::radians(euler.z);
        }
        out.hasYaw = true;
    }
    return true;
}

bool ProgramExecutor::parseTransform(const geojson::Value* node,
                                     const std::string& context,
                                     TransformSpec& out, std::string& error) {
    out = TransformSpec{};
    if (!node) return true;
    if (!node->isObject()) {
        error = context + " must be an object";
        return false;
    }
    const geojson::Value* translate = member(*node, "translate");
    const geojson::Value* position = member(*node, "position");
    if (translate && position) {
        error = context + ": specify either translate or position, not both";
        return false;
    }
    if (translate || position) {
        if (!evalVec3(*(translate ? translate : position), context + ".translate",
                      out.translate, error)) {
            return false;
        }
    }
    if (const geojson::Value* scale = member(*node, "scale")) {
        if (!evalVec3OrScalar(*scale, context + ".scale", out.scale, error))
            return false;
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(out.scale[i]) || out.scale[i] <= 0.0f) {
                error = context + ".scale must contain positive finite components";
                return false;
            }
        }
    }
    if (!parseRotation(*node, context, out.rotation, error)) return false;
    return true;
}

bool ProgramExecutor::parseLattice(const geojson::Value& payload,
                                   const std::string& context,
                                   LatticeSpec& out, std::string& error) {
    out = LatticeSpec{};
    const geojson::Value* countNode = member(payload, "count");
    if (!countNode) countNode = member(payload, "counts");
    if (!countNode) {
        error = context + " requires 'count'";
        return false;
    }
    if (!evalCounts(*countNode, context + ".count", out.counts, error))
        return false;
    const geojson::Value* spacingNode = member(payload, "spacing");
    if (!spacingNode) {
        error = context + " requires 'spacing'";
        return false;
    }
    if (!evalVec3OrScalar(*spacingNode, context + ".spacing", out.spacing, error))
        return false;
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(out.spacing[i]) || out.spacing[i] <= 0.0f) {
            error = context + ".spacing must contain positive finite components";
            return false;
        }
    }
    if (const geojson::Value* originNode = member(payload, "origin")) {
        if (!evalVec3(*originNode, context + ".origin", out.origin, error))
            return false;
    } else {
        out.origin = glm::vec3(
            -0.5f * static_cast<float>(out.counts.x - 1) * out.spacing.x,
            -0.5f * static_cast<float>(out.counts.y - 1) * out.spacing.y,
            -0.5f * static_cast<float>(out.counts.z - 1) * out.spacing.z);
    }
    if (!parseTransform(member(payload, "transform"), context + ".transform",
                        out.transform, error)) {
        return false;
    }
    uint64_t total = 0;
    if (!countProduct(out.counts, total)) {
        error = context + ": repeat count product overflows";
        return false;
    }
    if (total > static_cast<uint64_t>(data_.maxInstances)) {
        error = context + ": repeat count " + std::to_string(total) +
                " exceeds instance limit (" +
                std::to_string(data_.maxInstances) + ")";
        return false;
    }
    out.totalCount = static_cast<std::size_t>(total);
    return true;
}

int ProgramExecutor::findLayerByName(const std::string& name) const {
    for (std::size_t i = 0; i < layers_.size(); ++i) {
        if (layers_[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

bool ProgramExecutor::resolveLayerByName(const std::string& name, int& index,
                                         std::string& error) {
    index = findLayerByName(name);
    if (index < 0) {
        std::string available;
        for (const auto& layer : layers_) {
            if (!available.empty()) available += ", ";
            available += layer.name;
        }
        error = "unknown layer '" + name + "' (available: " +
                (available.empty() ? "none" : available) + ")";
        return false;
    }
    if (static_cast<std::size_t>(index) >= octrees_.size() ||
        octrees_[static_cast<std::size_t>(index)] == nullptr) {
        error = "layer '" + name + "' has no octree";
        return false;
    }
    if (precleared_[static_cast<std::size_t>(index)] &&
        !layerUsed_[static_cast<std::size_t>(index)]) {
        // Dynamic layer expression targeted a layer that was not statically
        // known to be used: re-create its root so it is usable.
        octrees_[static_cast<std::size_t>(index)]->reset();
        precleared_[static_cast<std::size_t>(index)] = false;
    }
    layerUsed_[static_cast<std::size_t>(index)] = true;
    return true;
}

bool ProgramExecutor::resolveLayerNode(const geojson::Value* layerNode,
                                       const std::string& context, int& index,
                                       std::string& error) {
    if (!layerNode) {
        return resolveLayerByName(data_.defaultLayer, index, error);
    }
    std::string name;
    if (!evalStringLiteralOrExpr(*layerNode, context + ".layer", name, error))
        return false;
    return resolveLayerByName(name, index, error);
}

void ProgramExecutor::scanStepLayers(const geojson::Value& stepNode,
                                     std::vector<std::string>& names) const {
    std::string op;
    const geojson::Value* payload = nullptr;
    std::string ignored;
    if (!resolveStepPayload(stepNode, op, payload, ignored)) return;
    auto addLayer = [&](const std::string& name) {
        if (std::find(names.begin(), names.end(), name) == names.end()) {
            names.push_back(name);
        }
    };
    if (op == "if") {
        const geojson::Value* thenNode = member(*payload, "then");
        if (!thenNode) thenNode = member(*payload, "body");
        if (thenNode) scanBlockLayers(*thenNode, names);
        if (const geojson::Value* elseNode = member(*payload, "else"))
            scanBlockLayers(*elseNode, names);
        return;
    }
    if (op == "for") {
        if (const geojson::Value* body = member(*payload, "body"))
            scanBlockLayers(*body, names);
        return;
    }
    if (op != "stamp" && op != "repeat" && op != "emitInstances") return;
    const geojson::Value* layerNode = member(*payload, "layer");
    const geojson::Value* impostorNode = member(*payload, "impostor");
    bool hasImpostorLayer = false;
    if (impostorNode && impostorNode->isObject()) {
        const geojson::Value* defNode = member(*impostorNode, "definition");
        if (!defNode) defNode = member(*impostorNode, "name");
        if (defNode && defNode->type == geojson::Value::Type::String) {
            for (const SceneProgramImpostorData& def : data_.impostors) {
                if (def.name == defNode->string) {
                    addLayer(def.layer);
                    hasImpostorLayer = true;
                    break;
                }
            }
        }
    }
    if (layerNode) {
        if (layerNode->type == geojson::Value::Type::String) {
            addLayer(layerNode->string);
        }
    } else if (!hasImpostorLayer) {
        addLayer(data_.defaultLayer);
    }
}

void ProgramExecutor::scanBlockLayers(const geojson::Value& block,
                                      std::vector<std::string>& names) const {
    if (block.isArray()) {
        for (const geojson::Value& step : block.array) scanStepLayers(step, names);
    } else if (block.isObject()) {
        scanStepLayers(block, names);
    }
}

bool ProgramExecutor::resetLayers(const std::vector<std::string>& targetNames,
                                  std::vector<bool>& targeted,
                                  std::string& error) {
    if (octrees_.empty()) {
        error = "no octree layers provided";
        return false;
    }
    if (octrees_[0] == nullptr) {
        error = "octree layer 0 is null";
        return false;
    }
    targeted.assign(octrees_.size(), false);
    for (const std::string& name : targetNames) {
        const int index = findLayerByName(name);
        if (index < 0) {
            std::string available;
            for (const auto& layer : layers_) {
                if (!available.empty()) available += ", ";
                available += layer.name;
            }
            error = "unknown layer '" + name + "' (available: " +
                    (available.empty() ? "none" : available) + ")";
            return false;
        }
        if (static_cast<std::size_t>(index) >= octrees_.size() ||
            octrees_[static_cast<std::size_t>(index)] == nullptr) {
            error = "layer '" + name + "' has no octree";
            return false;
        }
        targeted[static_cast<std::size_t>(index)] = true;
    }
    for (std::size_t i = 0; i < octrees_.size(); ++i) {
        Octree* tree = octrees_[i];
        if (!tree) continue;
        tree->setMin(data_.rootMin);
        tree->setLength(data_.rootLength);
        tree->reset();
        if (!targeted[i] && tree->root) {
            tree->root->setType(SpaceType::Empty);
            tree->root->setBrush(DISCARD_BRUSH_INDEX);
            precleared_[i] = true;
        } else {
            precleared_[i] = false;
        }
    }
    return true;
}

Octree::OctreeNodeDataHandler& ProgramExecutor::updateHandlerFor(int layerIndex) {
    if (layerIndex >= 0 &&
        static_cast<std::size_t>(layerIndex) < updateHandlers_.size() &&
        updateHandlers_[static_cast<std::size_t>(layerIndex)]) {
        return updateHandlers_[static_cast<std::size_t>(layerIndex)];
    }
    return fallbackUpdate_[static_cast<std::size_t>(layerIndex)];
}

Octree::OctreeNodeDataHandler& ProgramExecutor::deleteHandlerFor(int layerIndex) {
    if (layerIndex >= 0 &&
        static_cast<std::size_t>(layerIndex) < deleteHandlers_.size() &&
        deleteHandlers_[static_cast<std::size_t>(layerIndex)]) {
        return deleteHandlers_[static_cast<std::size_t>(layerIndex)];
    }
    return fallbackDelete_[static_cast<std::size_t>(layerIndex)];
}

bool ProgramExecutor::resolveMaterial(const geojson::Value* materialNode,
                                      const std::string& context,
                                      ResolvedMaterial& out, std::string& error) {
    auto lookup = [&](const std::string& name) -> bool {
        for (const SceneProgramMaterialData& material : data_.materials) {
            if (material.name == name) {
                out.name = material.name;
                out.base = material.base;
                out.procedural =
                    loadedMaterialsForced_ ? false : material.procedural;
                out.hsv = material.hsv;
                out.hasImpostorTint = material.hasImpostorTint;
                out.impostorTint = material.impostorTint;
                out.hasContourRainbow = material.hasContourRainbow;
                out.contourRainbow = material.contourRainbow;
                return true;
            }
        }
        error = context + ": unknown material '" + name + "'";
        return false;
    };
    out = ResolvedMaterial{};
    if (!materialNode) {
        if (data_.hasDefaultMaterial) {
            if (!lookup(data_.defaultMaterial)) return false;
            return true;
        }
        out.procedural = !loadedMaterialsForced_;
        return true;
    }
    if (materialNode->type == geojson::Value::Type::String) {
        return lookup(materialNode->string);
    }
    if (materialNode->type == geojson::Value::Type::Number) {
        double value = 0.0;
        if (!evalNumber(*materialNode, context + ".material", value, error))
            return false;
        long long integer = 0;
        if (!exactIntegerRange(value, 0, 0x7fffffffLL, integer)) {
            error = context + ": material index must be a non-negative integer";
            return false;
        }
        out.base = static_cast<int>(integer);
        out.procedural = !loadedMaterialsForced_;
        return true;
    }
    if (!materialNode->isObject()) {
        error = context + ": material must be a name, index, object or expression";
        return false;
    }
    if (const geojson::Value* expr = member(*materialNode, "expr")) {
        if (expr->type != geojson::Value::Type::String) {
            error = context + ".material.expr must be a string";
            return false;
        }
        ExpressionValue value;
        if (!evalSource(expr->string, value, context + ".material", error))
            return false;
        if (value.isString()) return lookup(value.stringValue());
        error = context + ": material expression must produce a string";
        return false;
    }
    if (const geojson::Value* nameNode = member(*materialNode, "name")) {
        std::string name;
        if (!evalStringLiteral(*nameNode, context + ".material.name", name,
                               error)) {
            return false;
        }
        return lookup(name);
    }
    const geojson::Value* baseNode = member(*materialNode, "base");
    if (!baseNode) baseNode = member(*materialNode, "index");
    if (!baseNode) {
        error = context + ": material object requires 'base' or 'index'";
        return false;
    }
    double baseValue = 0.0;
    if (!evalNumber(*baseNode, context + ".material.base", baseValue, error))
        return false;
    long long baseInteger = 0;
    if (!exactIntegerRange(baseValue, 0, 0x7fffffffLL, baseInteger)) {
        error = context + ".material.base must be a non-negative integer";
        return false;
    }
    out.base = static_cast<int>(baseInteger);
    out.procedural = !loadedMaterialsForced_;
    if (const geojson::Value* procedural = member(*materialNode, "procedural")) {
        bool value = true;
        if (!evalBool(*procedural, context + ".material.procedural", value,
                      error)) {
            return false;
        }
        out.procedural = !loadedMaterialsForced_ && value;
    }
    if (const geojson::Value* hsvNode = member(*materialNode, "hsv")) {
        if (!evalVec3(*hsvNode, context + ".material.hsv", out.hsv, error))
            return false;
    }
    if (const geojson::Value* tintNode = member(*materialNode, "impostorTint")) {
        if (!evalVec3(*tintNode, context + ".material.impostorTint",
                      out.impostorTint, error)) {
            return false;
        }
        out.hasImpostorTint = true;
    }
    return true;
}

bool ProgramExecutor::parseBias(const geojson::Value& payload,
                                const std::string& context, double defaultBias,
                                float& out, std::string& error) {
    const geojson::Value* biasNode = member(payload, "bias");
    if (!biasNode) {
        out = static_cast<float>(defaultBias);
        return true;
    }
    double value = 0.0;
    if (!evalNumber(*biasNode, context + ".bias", value, error)) return false;
    if (value < 0.0) {
        error = context + ".bias must be non-negative";
        return false;
    }
    out = static_cast<float>(value);
    return true;
}

bool ProgramExecutor::buildShape(const geojson::Value& shape, ShapeTree& tree,
                                 ShapeInfo& info, float defaultBias,
                                 const std::string& context, std::string& error,
                                 std::size_t depth) {
    if (depth > data_.expressionLimits.maxParseDepth) {
        error = context + ": shape nesting exceeds limit";
        return false;
    }
    if (!shape.isObject()) {
        error = context + ": shape must be an object";
        return false;
    }
    std::string kind;
    const geojson::Value* payload = &shape;
    if (const geojson::Value* type = member(shape, "type")) {
        if (type->type != geojson::Value::Type::String) {
            error = context + ".type must be a string";
            return false;
        }
        kind = type->string;
    } else if (const geojson::Value* kindNode = member(shape, "kind")) {
        if (kindNode->type != geojson::Value::Type::String) {
            error = context + ".kind must be a string";
            return false;
        }
        kind = kindNode->string;
    } else if (shape.object.size() == 1 && shape.object[0].second.isObject()) {
        kind = shape.object[0].first;
        payload = &shape.object[0].second;
    } else {
        error = context + ": shape must have a 'type' field or a single shape key";
        return false;
    }
    if (!payload->isObject()) {
        error = context + ": shape payload must be an object";
        return false;
    }
    info = ShapeInfo{};
    float bias = static_cast<float>(data_.sdfBias);
    if (!parseBias(*payload, context, defaultBias, bias, error)) return false;

    const auto requireMember = [&](const char* key,
                                   const geojson::Value*& outNode) -> bool {
        outNode = member(*payload, key);
        if (!outNode) {
            error = context + ": " + kind + " requires '" + key + "'";
            return false;
        }
        return true;
    };

    if (kind == "box") {
        glm::vec3 center(0.0f);
        glm::vec3 half(0.0f);
        const geojson::Value* centerNode = member(*payload, "center");
        const geojson::Value* halfNode = member(*payload, "half");
        const geojson::Value* minNode = member(*payload, "min");
        const geojson::Value* maxNode = member(*payload, "max");
        if (minNode || maxNode) {
            if (!minNode || !maxNode) {
                error = context + ": box requires both min and max";
                return false;
            }
            glm::vec3 minValue(0.0f);
            glm::vec3 maxValue(0.0f);
            if (!evalVec3(*minNode, context + ".min", minValue, error) ||
                !evalVec3(*maxNode, context + ".max", maxValue, error)) {
                return false;
            }
            if (glm::any(glm::greaterThan(minValue, maxValue))) {
                error = context + ": box max must be >= min";
                return false;
            }
            center = 0.5f * (minValue + maxValue);
            half = 0.5f * (maxValue - minValue);
        } else {
            if (!halfNode) {
                error = context + ": box requires 'half' or 'min'/'max'";
                return false;
            }
            if (!evalVec3(*halfNode, context + ".half", half, error)) return false;
            if (centerNode &&
                !evalVec3(*centerNode, context + ".center", center, error)) {
                return false;
            }
        }
        const glm::vec3 safeHalf = glm::max(glm::abs(half), glm::vec3(0.002f));
        RotationSpec rotation;
        if (!parseRotation(*payload, context, rotation, error)) return false;
        const Transformation model(safeHalf, center, quatFromRotation(rotation));
        tree.root = addSdfNode<BoxDistanceFunction>(tree, model, bias);
        info.clampThickness = true;
        info.thickness = 2.0f * std::min(safeHalf.x,
                                         std::min(safeHalf.y, safeHalf.z));
        return true;
    }
    if (kind == "sphere") {
        glm::vec3 center(0.0f);
        if (const geojson::Value* centerNode = member(*payload, "center")) {
            if (!evalVec3(*centerNode, context + ".center", center, error))
                return false;
        }
        const geojson::Value* radiiNode = member(*payload, "radii");
        const geojson::Value* radiusNode = member(*payload, "radius");
        if (radiiNode && radiusNode) {
            error = context + ": sphere requires either radius or radii, not both";
            return false;
        }
        glm::vec3 radii(1.0f);
        if (radiiNode) {
            if (!evalVec3(*radiiNode, context + ".radii", radii, error))
                return false;
        } else if (radiusNode) {
            double radius = 0.0;
            if (!evalNumber(*radiusNode, context + ".radius", radius, error))
                return false;
            radii = glm::vec3(static_cast<float>(radius));
        } else {
            error = context + ": sphere requires 'radius' or 'radii'";
            return false;
        }
        const glm::vec3 safeRadii = glm::max(glm::abs(radii), glm::vec3(0.01f));
        RotationSpec rotation;
        if (!parseRotation(*payload, context, rotation, error)) return false;
        const Transformation model(safeRadii, center, quatFromRotation(rotation));
        tree.root = addSdfNode<SphereDistanceFunction>(tree, model, bias);
        return true;
    }
    if (kind == "capsule") {
        const geojson::Value* aNode = nullptr;
        const geojson::Value* bNode = nullptr;
        const geojson::Value* rNode = nullptr;
        if (!requireMember("a", aNode) || !requireMember("b", bNode) ||
            !requireMember("radius", rNode)) {
            return false;
        }
        glm::vec3 a(0.0f);
        glm::vec3 b(0.0f);
        double radius = 0.0;
        if (!evalVec3(*aNode, context + ".a", a, error) ||
            !evalVec3(*bNode, context + ".b", b, error) ||
            !evalNumber(*rNode, context + ".radius", radius, error)) {
            return false;
        }
        if (radius <= 0.0 || !std::isfinite(radius)) {
            error = context + ": capsule radius must be positive";
            return false;
        }
        const glm::vec3 mid = 0.5f * (a + b);
        const Transformation model(glm::vec3(1.0f), mid,
                                   glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        tree.root = addSdfNode<CapsuleDistanceFunction>(
            tree, a - mid, b - mid, static_cast<float>(radius), model, bias);
        info.clampThickness = true;
        info.thickness = 2.0f * static_cast<float>(radius);
        return true;
    }
    if (kind == "torus") {
        glm::vec3 center(0.0f);
        if (const geojson::Value* centerNode = member(*payload, "center")) {
            if (!evalVec3(*centerNode, context + ".center", center, error))
                return false;
        }
        const geojson::Value* radiiNode = nullptr;
        if (!requireMember("radii", radiiNode)) return false;
        glm::vec2 radii(0.0f);
        if (!evalVec2(*radiiNode, context + ".radii", radii, error)) return false;
        if (radii.x <= 0.0f || radii.y <= 0.0f ||
            !std::isfinite(radii.x) || !std::isfinite(radii.y)) {
            error = context + ": torus radii must be positive";
            return false;
        }
        RotationSpec rotation;
        if (!parseRotation(*payload, context, rotation, error)) return false;
        const Transformation model(glm::vec3(1.0f), center,
                                   quatFromRotation(rotation));
        tree.root = addSdfNode<TorusDistanceFunction>(tree, radii, model, bias);
        return true;
    }
    if (kind == "cylinder") {
        glm::vec3 center(0.0f);
        if (const geojson::Value* centerNode = member(*payload, "center")) {
            if (!evalVec3(*centerNode, context + ".center", center, error))
                return false;
        }
        const geojson::Value* radiusNode = nullptr;
        const geojson::Value* heightNode = nullptr;
        if (!requireMember("radius", radiusNode) ||
            !requireMember("height", heightNode)) {
            return false;
        }
        double radius = 0.0;
        double height = 0.0;
        if (!evalNumber(*radiusNode, context + ".radius", radius, error) ||
            !evalNumber(*heightNode, context + ".height", height, error)) {
            return false;
        }
        if (radius <= 0.0 || height <= 0.0) {
            error = context + ": cylinder radius and height must be positive";
            return false;
        }
        RotationSpec rotation;
        if (!parseRotation(*payload, context, rotation, error)) return false;
        const Transformation model(
            glm::vec3(static_cast<float>(2.0 * radius),
                      static_cast<float>(0.5 * height),
                      static_cast<float>(2.0 * radius)),
            center, quatFromRotation(rotation));
        tree.root = addSdfNode<CylinderDistanceFunction>(tree, model, bias);
        return true;
    }
    if (kind == "taperedCapsule") {
        const geojson::Value* aNode = nullptr;
        const geojson::Value* bNode = nullptr;
        if (!requireMember("a", aNode) || !requireMember("b", bNode)) return false;
        glm::vec3 a(0.0f);
        glm::vec3 b(0.0f);
        if (!evalVec3(*aNode, context + ".a", a, error) ||
            !evalVec3(*bNode, context + ".b", b, error)) {
            return false;
        }
        glm::vec2 radii(0.0f);
        if (const geojson::Value* radiiNode = member(*payload, "radii")) {
            if (!evalVec2(*radiiNode, context + ".radii", radii, error))
                return false;
        } else {
            const geojson::Value* r1Node = nullptr;
            const geojson::Value* r2Node = nullptr;
            if (!requireMember("r1", r1Node) || !requireMember("r2", r2Node))
                return false;
            double r1 = 0.0;
            double r2 = 0.0;
            if (!evalNumber(*r1Node, context + ".r1", r1, error) ||
                !evalNumber(*r2Node, context + ".r2", r2, error)) {
                return false;
            }
            radii = glm::vec2(static_cast<float>(r1), static_cast<float>(r2));
        }
        if (radii.x <= 0.0f || radii.y <= 0.0f) {
            error = context + ": taperedCapsule radii must be positive";
            return false;
        }
        const glm::vec3 mid = 0.5f * (a + b);
        const Transformation model(glm::vec3(1.0f), mid,
                                   glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        tree.root = addSdfNode<TaperedCapsuleDistanceFunction>(
            tree, a - mid, b - mid, radii.x, radii.y, model, bias);
        info.clampThickness = true;
        info.thickness = 2.0f * std::min(radii.x, radii.y);
        return true;
    }
    if (kind == "roundedBox") {
        glm::vec3 center(0.0f);
        glm::vec3 half(0.0f);
        const geojson::Value* centerNode = member(*payload, "center");
        const geojson::Value* halfNode = member(*payload, "half");
        const geojson::Value* minNode = member(*payload, "min");
        const geojson::Value* maxNode = member(*payload, "max");
        if (minNode || maxNode) {
            if (!minNode || !maxNode) {
                error = context + ": roundedBox requires both min and max";
                return false;
            }
            glm::vec3 minValue(0.0f);
            glm::vec3 maxValue(0.0f);
            if (!evalVec3(*minNode, context + ".min", minValue, error) ||
                !evalVec3(*maxNode, context + ".max", maxValue, error)) {
                return false;
            }
            if (glm::any(glm::greaterThan(minValue, maxValue))) {
                error = context + ": roundedBox max must be >= min";
                return false;
            }
            center = 0.5f * (minValue + maxValue);
            half = 0.5f * (maxValue - minValue);
        } else {
            if (!halfNode) {
                error = context + ": roundedBox requires 'half' or 'min'/'max'";
                return false;
            }
            if (!evalVec3(*halfNode, context + ".half", half, error)) return false;
            if (centerNode &&
                !evalVec3(*centerNode, context + ".center", center, error)) {
                return false;
            }
        }
        double radius = 0.0;
        if (const geojson::Value* radiusNode = member(*payload, "radius")) {
            if (!evalNumber(*radiusNode, context + ".radius", radius, error))
                return false;
        } else if (const geojson::Value* cornerNode =
                       member(*payload, "cornerRadius")) {
            if (!evalNumber(*cornerNode, context + ".cornerRadius", radius, error))
                return false;
        }
        if (radius < 0.0) {
            error = context + ": roundedBox radius must be non-negative";
            return false;
        }
        const glm::vec3 safeHalf = glm::max(glm::abs(half), glm::vec3(0.002f));
        RotationSpec rotation;
        if (!parseRotation(*payload, context, rotation, error)) return false;
        const Transformation model(safeHalf, center, quatFromRotation(rotation));
        tree.root = addSdfNode<RoundedBoxDistanceFunction>(
            tree, model, static_cast<float>(radius), bias);
        info.clampThickness = true;
        info.thickness = 2.0f * std::min(safeHalf.x,
                                         std::min(safeHalf.y, safeHalf.z));
        return true;
    }
    if (kind == "stadiumBowl") {
        auto readVec2Field = [&](const char* key, const char* alias,
                                 glm::vec2& out) -> bool {
            const geojson::Value* node = member(*payload, key);
            if (!node && alias) node = member(*payload, alias);
            if (!node) {
                error = context + ": stadiumBowl requires '" + key + "'";
                return false;
            }
            return evalVec2(*node, context + "." + key, out, error);
        };
        glm::vec2 outer(0.0f);
        glm::vec2 inner(0.0f);
        if (!readVec2Field("outerHalfExtents", "outer", outer) ||
            !readVec2Field("innerHalfExtents", "inner", inner)) {
            return false;
        }
        double outerCorner = 0.0;
        double innerCorner = 0.0;
        double halfHeight = 0.0;
        if (const geojson::Value* node = member(*payload, "outerCornerRadius")) {
            if (!evalNumber(*node, context + ".outerCornerRadius", outerCorner,
                            error))
                return false;
        }
        if (const geojson::Value* node = member(*payload, "innerCornerRadius")) {
            if (!evalNumber(*node, context + ".innerCornerRadius", innerCorner,
                            error))
                return false;
        }
        const geojson::Value* heightNode = nullptr;
        if (!requireMember("halfHeight", heightNode)) return false;
        if (!evalNumber(*heightNode, context + ".halfHeight", halfHeight, error))
            return false;
        if (halfHeight <= 0.0) {
            error = context + ": stadiumBowl halfHeight must be positive";
            return false;
        }
        glm::vec3 center(0.0f);
        const geojson::Value* centerNode = member(*payload, "position");
        if (!centerNode) centerNode = member(*payload, "center");
        if (centerNode &&
            !evalVec3(*centerNode, context + ".position", center, error)) {
            return false;
        }
        RotationSpec rotation;
        if (!parseRotation(*payload, context, rotation, error)) return false;
        const Transformation model(glm::vec3(1.0f), center,
                                   quatFromRotation(rotation));
        tree.root = addSdfNode<StadiumBowlDistanceFunction>(
            tree, outer, static_cast<float>(outerCorner), inner,
            static_cast<float>(innerCorner), static_cast<float>(halfHeight),
            model, bias);
        return true;
    }
    if (kind == "terracedStand") {
        const geojson::Value* innerNode = member(*payload, "innerHalfExtents");
        if (!innerNode) innerNode = member(*payload, "inner");
        if (!innerNode) {
            error = context + ": terracedStand requires 'innerHalfExtents'";
            return false;
        }
        glm::vec2 inner(0.0f);
        if (!evalVec2(*innerNode, context + ".innerHalfExtents", inner, error))
            return false;
        double innerCorner = 0.0;
        if (const geojson::Value* node = member(*payload, "innerCornerRadius")) {
            if (!evalNumber(*node, context + ".innerCornerRadius", innerCorner,
                            error))
                return false;
        }
        const geojson::Value* rowNode = nullptr;
        const geojson::Value* treadNode = nullptr;
        const geojson::Value* heightNode = nullptr;
        if (!requireMember("rowCount", rowNode) ||
            !requireMember("treadDepth", treadNode) ||
            !requireMember("rowHeight", heightNode)) {
            return false;
        }
        int rowCount = 0;
        double treadDepth = 0.0;
        double rowHeight = 0.0;
        if (!evalInt(*rowNode, context + ".rowCount", rowCount, error) ||
            !evalNumber(*treadNode, context + ".treadDepth", treadDepth, error) ||
            !evalNumber(*heightNode, context + ".rowHeight", rowHeight, error)) {
            return false;
        }
        if (rowCount < 0 || rowCount > 256) {
            error = context + ": terracedStand rowCount must be in [0, 256]";
            return false;
        }
        if (treadDepth <= 0.0 || rowHeight <= 0.0) {
            error = context + ": terracedStand treadDepth/rowHeight must be positive";
            return false;
        }
        double baseHeight = 0.0;
        if (const geojson::Value* node = member(*payload, "baseHeight")) {
            if (!evalNumber(*node, context + ".baseHeight", baseHeight, error))
                return false;
        }
        glm::vec3 center(0.0f);
        const geojson::Value* centerNode = member(*payload, "position");
        if (!centerNode) centerNode = member(*payload, "center");
        if (centerNode &&
            !evalVec3(*centerNode, context + ".position", center, error)) {
            return false;
        }
        RotationSpec rotation;
        if (!parseRotation(*payload, context, rotation, error)) return false;
        const Transformation model(glm::vec3(1.0f), center,
                                   quatFromRotation(rotation));
        tree.root = addSdfNode<TerracedStandDistanceFunction>(
            tree, inner, static_cast<float>(innerCorner), rowCount,
            static_cast<float>(treadDepth), static_cast<float>(rowHeight),
            static_cast<float>(baseHeight), model, bias);
        return true;
    }
    if (kind == "stadiumRoof") {
        auto readVec2Field = [&](const char* key, const char* alias,
                                 glm::vec2& out) -> bool {
            const geojson::Value* node = member(*payload, key);
            if (!node && alias) node = member(*payload, alias);
            if (!node) {
                error = context + ": stadiumRoof requires '" + key + "'";
                return false;
            }
            return evalVec2(*node, context + "." + key, out, error);
        };
        glm::vec2 outer(0.0f);
        glm::vec2 inner(0.0f);
        if (!readVec2Field("outerHalfExtents", "outer", outer) ||
            !readVec2Field("innerHalfExtents", "inner", inner)) {
            return false;
        }
        double outerCorner = 0.0;
        double innerCorner = 0.0;
        double halfThickness = 0.0;
        if (const geojson::Value* node = member(*payload, "outerCornerRadius")) {
            if (!evalNumber(*node, context + ".outerCornerRadius", outerCorner,
                            error))
                return false;
        }
        if (const geojson::Value* node = member(*payload, "innerCornerRadius")) {
            if (!evalNumber(*node, context + ".innerCornerRadius", innerCorner,
                            error))
                return false;
        }
        const geojson::Value* thicknessNode = nullptr;
        if (!requireMember("halfThickness", thicknessNode)) return false;
        if (!evalNumber(*thicknessNode, context + ".halfThickness",
                        halfThickness, error)) {
            return false;
        }
        if (halfThickness <= 0.0) {
            error = context + ": stadiumRoof halfThickness must be positive";
            return false;
        }
        glm::vec3 center(0.0f);
        const geojson::Value* centerNode = member(*payload, "position");
        if (!centerNode) centerNode = member(*payload, "center");
        if (centerNode &&
            !evalVec3(*centerNode, context + ".position", center, error)) {
            return false;
        }
        RotationSpec rotation;
        if (!parseRotation(*payload, context, rotation, error)) return false;
        const Transformation model(glm::vec3(1.0f), center,
                                   quatFromRotation(rotation));
        tree.root = addSdfNode<StadiumRoofDistanceFunction>(
            tree, outer, static_cast<float>(outerCorner), inner,
            static_cast<float>(innerCorner), static_cast<float>(halfThickness),
            model, bias);
        return true;
    }
    if (kind == "goalNet") {
        const geojson::Value* extentsNode = nullptr;
        const geojson::Value* cordNode = nullptr;
        const geojson::Value* cellNode = nullptr;
        if (!requireMember("halfExtents", extentsNode) ||
            !requireMember("cordRadius", cordNode) ||
            !requireMember("cellSize", cellNode)) {
            return false;
        }
        glm::vec3 extents(0.0f);
        double cordRadius = 0.0;
        double cellSize = 0.0;
        if (!evalVec3(*extentsNode, context + ".halfExtents", extents, error) ||
            !evalNumber(*cordNode, context + ".cordRadius", cordRadius, error) ||
            !evalNumber(*cellNode, context + ".cellSize", cellSize, error)) {
            return false;
        }
        if (cordRadius < 0.0 || cellSize <= 0.0) {
            error = context + ": goalNet cordRadius must be >= 0 and cellSize > 0";
            return false;
        }
        glm::vec3 center(0.0f);
        const geojson::Value* centerNode = member(*payload, "position");
        if (!centerNode) centerNode = member(*payload, "center");
        if (centerNode &&
            !evalVec3(*centerNode, context + ".position", center, error)) {
            return false;
        }
        RotationSpec rotation;
        if (!parseRotation(*payload, context, rotation, error)) return false;
        const Transformation model(glm::vec3(1.0f), center,
                                   quatFromRotation(rotation));
        tree.root = addSdfNode<GoalNetDistanceFunction>(
            tree, extents, static_cast<float>(cordRadius),
            static_cast<float>(cellSize), model, bias);
        return true;
    }
    if (kind == "composite") {
        const geojson::Value* brushNode = nullptr;
        if (!requireMember("brush", brushNode)) return false;
        std::string brushName;
        if (!evalStringLiteral(*brushNode, context + ".brush", brushName, error))
            return false;
        const SceneProgramBrushData* source = nullptr;
        for (const SceneProgramBrushData& brush : data_.brushes) {
            if (brush.name == brushName) {
                source = &brush;
                break;
            }
        }
        if (!source) {
            error = context + ": unknown brush '" + brushName + "'";
            return false;
        }
        if (!source->entry.useComposite || !source->entry.composite.hasRoot()) {
            error = context + ": brush '" + brushName + "' is not a composite";
            return false;
        }
        const CompositeBrushValidation validation =
            validateCompositeBrush(source->entry.composite);
        if (!validation.valid) {
            error = context + ": brush '" + brushName + "' invalid: " +
                    validation.message;
            return false;
        }
        glm::vec3 position(0.0f);
        const geojson::Value* positionNode = member(*payload, "position");
        if (!positionNode) positionNode = member(*payload, "translate");
        if (!positionNode) positionNode = member(*payload, "center");
        if (positionNode &&
            !evalVec3(*positionNode, context + ".position", position, error)) {
            return false;
        }
        RotationSpec rotation;
        if (!parseRotation(*payload, context, rotation, error)) return false;
        glm::vec3 scale(1.0f);
        if (const geojson::Value* scaleNode = member(*payload, "scale")) {
            if (!evalVec3OrScalar(*scaleNode, context + ".scale", scale, error))
                return false;
        }
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(scale[i])) {
                error = context + ".scale must be finite";
                return false;
            }
        }
        auto placed = std::make_unique<BrushEntry>();
        placeBrushEntry(source->entry, position, quatFromRotation(rotation), scale,
                        *placed);
        const CompositeBrush& placedComposite = placed->composite;
        tree.brushEntries.push_back(std::move(placed));
        tree.root =
            addSdfNode<CompositeBrushSdf>(tree, placedComposite);
        return true;
    }
    if (kind == "finiteRepeat") {
        const geojson::Value* childNode = member(*payload, "shape");
        if (!childNode) childNode = member(*payload, "child");
        if (!childNode) {
            error = context + ": finiteRepeat requires 'shape'";
            return false;
        }
        ShapeInfo ignoredInfo;
        if (!buildShape(*childNode, tree, ignoredInfo, bias, context + ".shape",
                        error, depth + 1)) {
            return false;
        }
        const SignedDistanceFunction* childRoot = tree.root;
        const geojson::Value* countsNode = member(*payload, "counts");
        if (!countsNode) countsNode = member(*payload, "count");
        if (!countsNode) {
            error = context + ": finiteRepeat requires 'counts'";
            return false;
        }
        glm::ivec3 counts(1, 1, 1);
        if (!evalCounts(*countsNode, context + ".counts", counts, error))
            return false;
        const geojson::Value* spacingNode = nullptr;
        if (!requireMember("spacing", spacingNode)) return false;
        glm::vec3 spacing(1.0f);
        if (!evalVec3OrScalar(*spacingNode, context + ".spacing", spacing, error))
            return false;
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(spacing[i]) || spacing[i] <= 0.0f) {
                error = context + ".spacing must contain positive finite components";
                return false;
            }
        }
        glm::vec3 origin(0.0f);
        if (const geojson::Value* originNode = member(*payload, "origin")) {
            if (!evalVec3(*originNode, context + ".origin", origin, error))
                return false;
        }
        TransformSpec transform;
        if (!parseTransform(member(*payload, "transform"), context + ".transform",
                            transform, error)) {
            return false;
        }
        uint64_t total = 0;
        if (!countProduct(counts, total)) {
            error = context + ": finiteRepeat count product overflows";
            return false;
        }
        if (total > static_cast<uint64_t>(data_.maxInstances)) {
            error = context + ": finiteRepeat count exceeds limit (" +
                    std::to_string(data_.maxInstances) + ")";
            return false;
        }
        const Transformation model(transform.scale, transform.translate,
                                   quatFromRotation(transform.rotation));
        tree.root = addSdfNode<FiniteRepetitionDistanceFunction>(
            tree, *childRoot, counts, spacing, origin, model, bias);
        (void)childRoot;
        return true;
    }
    if (kind == "multiUnion") {
        const geojson::Value* shapesNode = nullptr;
        if (!requireMember("shapes", shapesNode)) return false;
        if (!shapesNode->isArray() || shapesNode->array.empty()) {
            error = context + ": multiUnion requires a non-empty shapes array";
            return false;
        }
        std::vector<const SignedDistanceFunction*> children;
        children.reserve(shapesNode->array.size());
        for (std::size_t i = 0; i < shapesNode->array.size(); ++i) {
            ShapeInfo ignoredInfo;
            if (!buildShape(shapesNode->array[i], tree, ignoredInfo, bias,
                            context + ".shapes[" + std::to_string(i) + "]",
                            error, depth + 1)) {
                return false;
            }
            children.push_back(tree.root);
        }
        tree.root = addSdfNode<MultiUnionDistanceFunction>(tree, children);
        return true;
    }
    if (kind == "text") {
        const geojson::Value* textNode = nullptr;
        if (!requireMember("text", textNode)) return false;
        std::string content;
        if (!evalStringLiteral(*textNode, context + ".text", content, error))
            return false;
        auto object = std::make_unique<text::TextObject>();
        text::TextObject::Config& cfg = object->config();
        cfg.enabled = true;
        cfg.text = content;
        if (const geojson::Value* fontNode = member(*payload, "fontPath")) {
            if (!evalStringLiteral(*fontNode, context + ".fontPath", cfg.fontPath,
                                   error)) {
                return false;
            }
        }
        auto readOptional = [&](const char* key, double& out,
                                bool positive) -> bool {
            const geojson::Value* node = member(*payload, key);
            if (!node) return true;
            if (!evalNumber(*node, context + "." + key, out, error)) return false;
            if (positive && out <= 0.0) {
                error = context + "." + key + " must be positive";
                return false;
            }
            return true;
        };
        double height = 1.0;
        double width = 0.0;
        double depthMeters = 0.1;
        double letterSpacing = 0.0;
        double wordSpacing = 0.0;
        double lineSpacing = 1.0;
        double scale = 1.0;
        if (!readOptional("heightMeters", height, true) ||
            !readOptional("widthMeters", width, false) ||
            !readOptional("depthMeters", depthMeters, true) ||
            !readOptional("letterSpacingEm", letterSpacing, false) ||
            !readOptional("wordSpacingEm", wordSpacing, false) ||
            !readOptional("lineSpacing", lineSpacing, true) ||
            !readOptional("scale", scale, true)) {
            return false;
        }
        cfg.heightMeters = static_cast<float>(height);
        cfg.widthMeters = static_cast<float>(width);
        cfg.depthMeters = static_cast<float>(depthMeters);
        cfg.letterSpacingEm = static_cast<float>(letterSpacing);
        cfg.wordSpacingEm = static_cast<float>(wordSpacing);
        cfg.lineSpacing = static_cast<float>(lineSpacing);
        cfg.scale = static_cast<float>(scale);
        cfg.position = glm::vec3(0.0f);
        if (const geojson::Value* posNode = member(*payload, "position")) {
            if (!evalVec3(*posNode, context + ".position", cfg.position, error))
                return false;
        }
        const geojson::Value* rotationNode = member(*payload, "rotation");
        const geojson::Value* eulerNode = member(*payload, "euler");
        const geojson::Value* rotationDegNode = member(*payload, "rotationDeg");
        const int rotationForms = (rotationNode ? 1 : 0) + (eulerNode ? 1 : 0) +
                                  (rotationDegNode ? 1 : 0);
        const bool hasAxisRotation =
            member(*payload, "yaw") || member(*payload, "yawDeg") ||
            member(*payload, "yawRad") || member(*payload, "pitch") ||
            member(*payload, "pitchDeg") || member(*payload, "pitchRad") ||
            member(*payload, "roll") || member(*payload, "rollDeg") ||
            member(*payload, "rollRad");
        if (rotationForms > 1) {
            error = context + ": specify only one of rotation/euler/rotationDeg";
            return false;
        }
        if (rotationForms > 0 && hasAxisRotation) {
            error = context + ": specify either rotation or yaw/pitch/roll, not both";
            return false;
        }
        if (rotationForms > 0) {
            const geojson::Value* chosen =
                rotationNode ? rotationNode
                             : (eulerNode ? eulerNode : rotationDegNode);
            glm::vec3 euler(0.0f);
            if (!evalVec3(*chosen, context + ".rotation", euler, error))
                return false;
            if (rotationDegNode) euler = glm::radians(euler);
            cfg.rotation = euler;
        } else if (hasAxisRotation) {
            RotationSpec rotation;
            if (!parseRotation(*payload, context, rotation, error)) return false;
            cfg.rotation = glm::vec3(rotation.pitchRad, rotation.yawRad,
                                     rotation.rollRad);
        }
        if (!object->rebuild()) {
            error = context + ": text build failed for '" + content +
                    "': " + object->error();
            return false;
        }
        const text::TextDistanceFunction* field = object->cpuSdf();
        if (!field) {
            error = context + ": text produced no SDF";
            return false;
        }
        tree.texts.push_back(std::move(object));
        tree.root = field;
        return true;
    }
    error = context + ": unknown shape type '" + kind + "'";
    return false;
}

bool ProgramExecutor::executeStamp(const geojson::Value& payload,
                                   const std::string& context,
                                   std::string& error) {
    const geojson::Value* shapeNode = member(payload, "shape");
    if (!shapeNode) {
        error = context + ": stamp requires 'shape'";
        return false;
    }
    std::string label;
    if (const geojson::Value* labelNode = member(payload, "label")) {
        if (!evalStringLiteral(*labelNode, context + ".label", label, error))
            return false;
    }
    const std::string shapeContext =
        label.empty() ? context + ".shape" : context + ".shape['" + label + "']";
    if (stamps_ >= data_.maxStamps) {
        error = context + ": stamp limit exceeded (max " +
                std::to_string(data_.maxStamps) + ")";
        return false;
    }
    int layerIndex = -1;
    if (!resolveLayerNode(member(payload, "layer"), context, layerIndex, error))
        return false;
    ResolvedMaterial material;
    if (!resolveMaterial(member(payload, "material"), context, material, error))
        return false;
    double tile = data_.defaultTile;
    if (const geojson::Value* tileNode = member(payload, "tile")) {
        if (!evalNumber(*tileNode, context + ".tile", tile, error)) return false;
        if (!(tile > 0.0)) {
            error = context + ".tile must be positive";
            return false;
        }
    }
    bool hasExplicitMinSize = false;
    double explicitMinSize = 0.0;
    if (const geojson::Value* minSizeNode = member(payload, "minSize")) {
        if (!evalNumber(*minSizeNode, context + ".minSize", explicitMinSize,
                        error)) {
            return false;
        }
        if (!(explicitMinSize > 0.0)) {
            error = context + ".minSize must be positive";
            return false;
        }
        hasExplicitMinSize = true;
    }
    double simplifierTolerance = data_.simplifier;
    if (const geojson::Value* node = member(payload, "simplifier")) {
        if (!evalNumber(*node, context + ".simplifier", simplifierTolerance,
                        error)) {
            return false;
        }
        if (simplifierTolerance < 0.0) {
            error = context + ".simplifier must be non-negative";
            return false;
        }
    }
    double sdfBias = data_.sdfBias;
    if (const geojson::Value* node = member(payload, "sdfBias")) {
        if (!evalNumber(*node, context + ".sdfBias", sdfBias, error))
            return false;
        if (sdfBias < 0.0) {
            error = context + ".sdfBias must be non-negative";
            return false;
        }
    }
    ShapeTree tree;
    ShapeInfo shapeInfo;
    if (!buildShape(*shapeNode, tree, shapeInfo, static_cast<float>(sdfBias),
                    shapeContext, error)) {
        return false;
    }
    if (!tree.root) {
        error = context + ": shape produced no SDF";
        return false;
    }
    double minSize = hasExplicitMinSize ? explicitMinSize
                                        : resolvedDetailValue(tile);
    if (!hasExplicitMinSize && shapeInfo.clampThickness) {
        minSize = std::min(minSize, thicknessDetailValue(shapeInfo.thickness));
    }
    if (!(minSize > 0.0) || !std::isfinite(minSize)) {
        error = context + ": resolved minSize is not positive/finite";
        return false;
    }
    bool removeGeometry = false;
    if (const geojson::Value* operationNode = member(payload, "operation")) {
        std::string operation;
        if (operationNode->type == geojson::Value::Type::String)
            operation = operationNode->string;
        else if (!evalStringLiteral(*operationNode, context + ".operation",
                                    operation, error))
            return false;
        if (operation == "delete" || operation == "subtract" ||
            operation == "remove") {
            removeGeometry = true;
        } else if (operation != "add" && !operation.empty()) {
            error = context + ".operation must be 'add' or 'delete'";
            return false;
        }
    }
    Octree* treePtr = octrees_[static_cast<std::size_t>(layerIndex)];
    const int brushIndex =
        material.procedural ? makeProceduralBrush(material.base) : material.base;
    std::unique_ptr<BrushPainter> brush;
    if (material.hasContourRainbow) {
        brush = std::make_unique<ContourRainbowBrushPainter>(
            brushIndex, material.contourRainbow);
    } else {
        brush = std::make_unique<SimpleBrush>(brushIndex, material.hsv);
    }
    TriplanarMappingPainter painter(
        glm::vec2(static_cast<float>(data_.painterScale)));
    Simplifier simplifier(static_cast<float>(simplifierTolerance));
    if (removeGeometry) {
        treePtr->apply(DeleteSignedDistanceOperation(), *tree.root, *brush,
                       painter, static_cast<float>(minSize), simplifier,
                       updateHandlerFor(layerIndex), deleteHandlerFor(layerIndex));
    } else {
        treePtr->apply(AddSignedDistanceOperation(), *tree.root, *brush, painter,
                       static_cast<float>(minSize), simplifier,
                       updateHandlerFor(layerIndex), deleteHandlerFor(layerIndex));
    }
    ++stamps_;
    ++layerStampCounts_[static_cast<std::size_t>(layerIndex)];
    if (!label.empty()) ++labelCounts_[label];
    return true;
}

bool ProgramExecutor::parseImpostorEmission(
    const geojson::Value& impostorNode, const ResolvedMaterial* material,
    const std::string& context, ImpostorEmission& out, std::string& error) {
    if (!impostorNode.isObject()) {
        error = context + ".impostor must be an object";
        return false;
    }
    const geojson::Value* defNode = member(impostorNode, "definition");
    if (!defNode) defNode = member(impostorNode, "name");
    if (!defNode) {
        error = context + ".impostor requires 'definition' or 'name'";
        return false;
    }
    std::string defName;
    if (!evalStringLiteral(*defNode, context + ".impostor.definition", defName,
                           error)) {
        return false;
    }
    out = ImpostorEmission{};
    out.definitionIndex = static_cast<std::size_t>(-1);
    for (std::size_t i = 0; i < data_.impostors.size(); ++i) {
        if (data_.impostors[i].name == defName) {
            out.definitionIndex = i;
            break;
        }
    }
    if (out.definitionIndex == static_cast<std::size_t>(-1)) {
        error = context + ": unknown impostor definition '" + defName + "'";
        return false;
    }
    if (const geojson::Value* normalNode = member(impostorNode, "normal")) {
        if (!evalVec3(*normalNode, context + ".impostor.normal", out.normal,
                      error)) {
            return false;
        }
    }
    const geojson::Value* yaw = member(impostorNode, "yaw");
    const geojson::Value* yawDeg = member(impostorNode, "yawDeg");
    const geojson::Value* yawRad = member(impostorNode, "yawRad");
    const int yawCount = (yaw ? 1 : 0) + (yawDeg ? 1 : 0) + (yawRad ? 1 : 0);
    if (yawCount > 1) {
        error = context + ".impostor: specify only one of yaw/yawDeg/yawRad";
        return false;
    }
    if (yawCount == 1) {
        double value = 0.0;
        const geojson::Value* chosen = yaw ? yaw : (yawDeg ? yawDeg : yawRad);
        if (!evalNumber(*chosen, context + ".impostor.yaw", value, error))
            return false;
        out.hasYaw = true;
        out.yawRad = yawRad ? static_cast<float>(value)
                            : glm::radians(static_cast<float>(value));
    }
    if (const geojson::Value* scaleNode = member(impostorNode, "scale")) {
        double value = 0.0;
        if (!evalNumber(*scaleNode, context + ".impostor.scale", value, error))
            return false;
        if (!(value > 0.0)) {
            error = context + ".impostor.scale must be positive";
            return false;
        }
        out.scale = static_cast<float>(value);
    }
    if (const geojson::Value* swayNode = member(impostorNode, "sway")) {
        double value = 0.0;
        if (!evalNumber(*swayNode, context + ".impostor.sway", value, error))
            return false;
        out.sway = static_cast<float>(value);
    }
    if (const geojson::Value* tintNode = member(impostorNode, "tint")) {
        if (!evalVec3(*tintNode, context + ".impostor.tint", out.tint, error))
            return false;
    } else if (material && material->hasImpostorTint) {
        out.tint = material->impostorTint;
    } else {
        out.tint = glm::vec3(1.0f);
    }
    impostorUsed_[out.definitionIndex] = true;
    return true;
}

bool ProgramExecutor::emitLatticeInstances(const LatticeSpec& lattice,
                                           const ImpostorEmission& emission,
                                           const ContourRainbowConfig* contourTint,
                                           const std::string& context,
                                           std::string& error) {
    if (emission.definitionIndex >= data_.impostors.size()) {
        error = context + ": invalid impostor definition index";
        return false;
    }
    const glm::vec3 scale = lattice.transform.scale;
    const float maxScale = std::max(scale.x, std::max(scale.y, scale.z));
    const float minScale = std::min(scale.x, std::min(scale.y, scale.z));
    if (maxScale - minScale > 1.0e-5f * std::max(maxScale, 1.0f)) {
        error = context +
                ": repeats with impostor instances require a uniform transform scale";
        return false;
    }
    if (lattice.totalCount > data_.maxInstances ||
        instances_ > data_.maxInstances - lattice.totalCount) {
        error = context + ": instance limit exceeded (max " +
                std::to_string(data_.maxInstances) + ")";
        return false;
    }
    const SceneProgramImpostorData& def =
        data_.impostors[emission.definitionIndex];
    (void)def;
    std::vector<LayerImpostorInstance>& target =
        impostorInstances_[emission.definitionIndex];
    target.reserve(target.size() + lattice.totalCount);
    const glm::quat rotation = quatFromRotation(lattice.transform.rotation);
    const float yaw =
        emission.hasYaw ? emission.yawRad : lattice.transform.rotation.yawRad;
    for (int ix = 0; ix < lattice.counts.x; ++ix) {
        for (int iy = 0; iy < lattice.counts.y; ++iy) {
            for (int iz = 0; iz < lattice.counts.z; ++iz) {
                const glm::vec3 local =
                    lattice.origin +
                    glm::vec3(static_cast<float>(ix) * lattice.spacing.x,
                              static_cast<float>(iy) * lattice.spacing.y,
                              static_cast<float>(iz) * lattice.spacing.z);
                LayerImpostorInstance instance;
                instance.position =
                    lattice.transform.translate + rotation * (scale * local);
                instance.normal = emission.normal;
                instance.yaw = yaw;
                instance.scale = scale.x * emission.scale;
                instance.sway = emission.sway;
                instance.tint = contourTint
                                    ? ContourRainbow::impostorTint(*contourTint,
                                                                   instance.position)
                                    : emission.tint;
                target.push_back(instance);
            }
        }
    }
    instances_ += lattice.totalCount;
    return true;
}

bool ProgramExecutor::executeRepeat(const geojson::Value& payload,
                                    const std::string& context,
                                    std::string& error) {
    const geojson::Value* shapeNode = member(payload, "shape");
    if (!shapeNode) shapeNode = member(payload, "model");
    if (!shapeNode) {
        error = context + ": repeat requires 'shape' or 'model'";
        return false;
    }
    std::string label;
    if (const geojson::Value* labelNode = member(payload, "label")) {
        if (!evalStringLiteral(*labelNode, context + ".label", label, error))
            return false;
    }
    const std::string shapeContext =
        label.empty() ? context + ".shape" : context + ".shape['" + label + "']";
    LatticeSpec lattice;
    if (!parseLattice(payload, context, lattice, error)) return false;
    ResolvedMaterial material;
    if (!resolveMaterial(member(payload, "material"), context, material, error))
        return false;
    const geojson::Value* impostorNode = member(payload, "impostor");
    ImpostorEmission emission;
    const SceneProgramImpostorData* impostorDef = nullptr;
    if (impostorNode) {
        if (!parseImpostorEmission(*impostorNode, &material, context, emission,
                                   error)) {
            return false;
        }
        impostorDef = &data_.impostors[emission.definitionIndex];
    }
    std::string layerName;
    const geojson::Value* layerNode = member(payload, "layer");
    if (layerNode) {
        if (!evalStringLiteralOrExpr(*layerNode, context + ".layer", layerName,
                                     error)) {
            return false;
        }
    } else if (impostorDef) {
        layerName = impostorDef->layer;
    } else {
        layerName = data_.defaultLayer;
    }
    int layerIndex = -1;
    if (!resolveLayerByName(layerName, layerIndex, error)) return false;
    if (impostorDef) {
        int defLayerIndex = -1;
        if (!resolveLayerByName(impostorDef->layer, defLayerIndex, error))
            return false;
        if (layerIndex != defLayerIndex) {
            error = context + ": repeat layer '" + layerName +
                    "' does not match impostor definition layer '" +
                    impostorDef->layer + "'";
            return false;
        }
    }
    if (stamps_ >= data_.maxStamps) {
        error = context + ": stamp limit exceeded (max " +
                std::to_string(data_.maxStamps) + ")";
        return false;
    }
    double tile = data_.defaultTile;
    if (const geojson::Value* tileNode = member(payload, "tile")) {
        if (!evalNumber(*tileNode, context + ".tile", tile, error)) return false;
        if (!(tile > 0.0)) {
            error = context + ".tile must be positive";
            return false;
        }
    }
    bool hasExplicitMinSize = false;
    double explicitMinSize = 0.0;
    if (const geojson::Value* minSizeNode = member(payload, "minSize")) {
        if (!evalNumber(*minSizeNode, context + ".minSize", explicitMinSize,
                        error)) {
            return false;
        }
        if (!(explicitMinSize > 0.0)) {
            error = context + ".minSize must be positive";
            return false;
        }
        hasExplicitMinSize = true;
    }
    double simplifierTolerance = data_.simplifier;
    if (const geojson::Value* node = member(payload, "simplifier")) {
        if (!evalNumber(*node, context + ".simplifier", simplifierTolerance,
                        error)) {
            return false;
        }
        if (simplifierTolerance < 0.0) {
            error = context + ".simplifier must be non-negative";
            return false;
        }
    }
    double sdfBias = data_.sdfBias;
    if (const geojson::Value* node = member(payload, "sdfBias")) {
        if (!evalNumber(*node, context + ".sdfBias", sdfBias, error))
            return false;
        if (sdfBias < 0.0) {
            error = context + ".sdfBias must be non-negative";
            return false;
        }
    }
    ShapeTree tree;
    ShapeInfo shapeInfo;
    if (!buildShape(*shapeNode, tree, shapeInfo, static_cast<float>(sdfBias),
                    shapeContext, error)) {
        return false;
    }
    if (!tree.root) {
        error = context + ": repeat shape produced no SDF";
        return false;
    }
    const SignedDistanceFunction* childRoot = tree.root;
    const Transformation model(lattice.transform.scale,
                               lattice.transform.translate,
                               quatFromRotation(lattice.transform.rotation));
    tree.root = addSdfNode<FiniteRepetitionDistanceFunction>(
        tree, *childRoot, lattice.counts, lattice.spacing, lattice.origin, model,
        static_cast<float>(sdfBias));
    const double minSize =
        hasExplicitMinSize ? explicitMinSize : resolvedDetailValue(tile);
    if (!(minSize > 0.0) || !std::isfinite(minSize)) {
        error = context + ": resolved minSize is not positive/finite";
        return false;
    }
    bool removeGeometry = false;
    if (const geojson::Value* operationNode = member(payload, "operation")) {
        std::string operation;
        if (operationNode->type == geojson::Value::Type::String)
            operation = operationNode->string;
        else if (!evalStringLiteral(*operationNode, context + ".operation",
                                    operation, error))
            return false;
        if (operation == "delete" || operation == "subtract" ||
            operation == "remove") {
            removeGeometry = true;
        } else if (operation != "add" && !operation.empty()) {
            error = context + ".operation must be 'add' or 'delete'";
            return false;
        }
    }
    Octree* treePtr = octrees_[static_cast<std::size_t>(layerIndex)];
    const int brushIndex =
        material.procedural ? makeProceduralBrush(material.base) : material.base;
    const ContourRainbowConfig contourConfig =
        material.hasContourRainbow
            ? latticeContourConfig(material.contourRainbow, lattice)
            : ContourRainbowConfig{};
    std::unique_ptr<BrushPainter> brush;
    if (material.hasContourRainbow) {
        brush = std::make_unique<ContourRainbowBrushPainter>(brushIndex,
                                                              contourConfig);
    } else {
        brush = std::make_unique<SimpleBrush>(brushIndex, material.hsv);
    }
    TriplanarMappingPainter painter(
        glm::vec2(static_cast<float>(data_.painterScale)));
    Simplifier simplifier(static_cast<float>(simplifierTolerance));
    if (removeGeometry) {
        treePtr->apply(DeleteSignedDistanceOperation(), *tree.root, *brush,
                       painter, static_cast<float>(minSize), simplifier,
                       updateHandlerFor(layerIndex), deleteHandlerFor(layerIndex));
    } else {
        treePtr->apply(AddSignedDistanceOperation(), *tree.root, *brush, painter,
                       static_cast<float>(minSize), simplifier,
                       updateHandlerFor(layerIndex), deleteHandlerFor(layerIndex));
    }
    ++stamps_;
    ++layerStampCounts_[static_cast<std::size_t>(layerIndex)];
    if (!label.empty()) ++labelCounts_[label];
    if (impostorNode) {
        if (!emitLatticeInstances(
                lattice, emission,
                material.hasContourRainbow ? &contourConfig : nullptr, context,
                error))
            return false;
    }
    return true;
}

bool ProgramExecutor::executeEmitInstances(const geojson::Value& payload,
                                           const std::string& context,
                                           std::string& error) {
    if (const geojson::Value* labelNode = member(payload, "label")) {
        std::string label;
        if (!evalStringLiteral(*labelNode, context + ".label", label, error))
            return false;
    }
    ResolvedMaterial material;
    ResolvedMaterial* materialPtr = nullptr;
    if (const geojson::Value* materialNode = member(payload, "material")) {
        if (!resolveMaterial(materialNode, context, material, error))
            return false;
        materialPtr = &material;
    }
    const geojson::Value* impostorNode = member(payload, "impostor");
    if (!impostorNode) {
        error = context + ": emitInstances requires 'impostor'";
        return false;
    }
    ImpostorEmission emission;
    if (!parseImpostorEmission(*impostorNode, materialPtr, context, emission,
                               error)) {
        return false;
    }
    LatticeSpec lattice;
    if (!parseLattice(payload, context, lattice, error)) return false;
    const SceneProgramImpostorData& def =
        data_.impostors[emission.definitionIndex];
    if (const geojson::Value* layerNode = member(payload, "layer")) {
        std::string layerName;
        if (!evalStringLiteralOrExpr(*layerNode, context + ".layer", layerName,
                                     error)) {
            return false;
        }
        if (layerName != def.layer) {
            error = context + ": emitInstances layer '" + layerName +
                    "' does not match impostor definition layer '" + def.layer +
                    "'";
            return false;
        }
    }
    int layerIndex = -1;
    if (!resolveLayerByName(def.layer, layerIndex, error)) return false;
    return emitLatticeInstances(
        lattice, emission,
        materialPtr && materialPtr->hasContourRainbow
            ? &materialPtr->contourRainbow
            : nullptr,
        context, error);
}

bool ProgramExecutor::executeBlock(const geojson::Value& block,
                                   const std::string& context, int loopDepth,
                                   Signal& signal, ExpressionValue& returnValue,
                                   std::string& error) {
    if (block.isArray()) {
        for (std::size_t i = 0; i < block.array.size(); ++i) {
            if (!executeStep(block.array[i],
                             context + "[" + std::to_string(i) + "]", loopDepth,
                             signal, returnValue, error)) {
                return false;
            }
            if (signal != Signal::None) return true;
        }
        return true;
    }
    if (block.isObject()) {
        return executeStep(block, context, loopDepth, signal, returnValue, error);
    }
    error = context + " must be an array of steps";
    return false;
}

bool ProgramExecutor::executeStep(const geojson::Value& stepNode,
                                  const std::string& context, int loopDepth,
                                  Signal& signal, ExpressionValue& returnValue,
                                  std::string& error) {
    std::string op;
    const geojson::Value* payload = nullptr;
    std::string stepError;
    if (!resolveStepPayload(stepNode, op, payload, stepError)) {
        error = context + ": " + stepError;
        return false;
    }
    const geojson::Value& step = *payload;
    if (op == "let") {
        const geojson::Value* varsNode = member(step, "vars");
        if (varsNode) {
            for (const auto& [name, valueNode] : varsNode->object) {
                ExpressionValue value;
                if (!evalLetValue(&valueNode, nullptr, context + "." + name,
                                  value, error)) {
                    return false;
                }
                std::string declareError;
                if (!evaluator_.declare(name, std::move(value), declareError)) {
                    error = context + ": " + declareError;
                    return false;
                }
            }
        }
        const geojson::Value* nameNode = member(step, "name");
        if (nameNode) {
            if (nameNode->type != geojson::Value::Type::String) {
                error = context + ".name must be a string";
                return false;
            }
            ExpressionValue value;
            if (!evalLetValue(member(step, "value"), member(step, "expr"),
                              context, value, error)) {
                return false;
            }
            std::string declareError;
            if (!evaluator_.declare(nameNode->string, std::move(value),
                                    declareError)) {
                error = context + ": " + declareError;
                return false;
            }
        }
        return true;
    }
    if (op == "set") {
        const geojson::Value* nameNode = member(step, "name");
        if (!nameNode || nameNode->type != geojson::Value::Type::String) {
            error = context + ": set requires a string 'name'";
            return false;
        }
        ExpressionValue value;
        if (!evalLetValue(member(step, "value"), member(step, "expr"), context,
                          value, error)) {
            return false;
        }
        std::string assignError;
        if (!evaluator_.assign(nameNode->string, value, assignError)) {
            error = context + ": " + assignError;
            return false;
        }
        return true;
    }
    if (op == "if") {
        const geojson::Value* condNode = member(step, "cond");
        if (!condNode) condNode = member(step, "condition");
        if (!condNode) {
            error = context + ": if requires 'cond'";
            return false;
        }
        bool condition = false;
        if (!evalCondition(*condNode, context + ".cond", condition, error))
            return false;
        const geojson::Value* branch = nullptr;
        if (condition) {
            branch = member(step, "then");
            if (!branch) branch = member(step, "body");
        } else {
            branch = member(step, "else");
        }
        if (!branch) return true;
        evaluator_.pushScope();
        EvalScopeGuard scope{&evaluator_};
        return executeBlock(*branch, context + (condition ? ".then" : ".else"),
                            loopDepth, signal, returnValue, error);
    }
    if (op == "for") {
        const geojson::Value* varNode = member(step, "var");
        if (!varNode) varNode = member(step, "index");
        if (!varNode || varNode->type != geojson::Value::Type::String) {
            error = context + ": for requires a string 'var'";
            return false;
        }
        const geojson::Value* fromNode = member(step, "from");
        const geojson::Value* toNode = member(step, "to");
        if (!fromNode || !toNode) {
            error = context + ": for requires 'from' and 'to'";
            return false;
        }
        double from = 0.0;
        double to = 0.0;
        double stepValue = 1.0;
        if (!evalNumber(*fromNode, context + ".from", from, error) ||
            !evalNumber(*toNode, context + ".to", to, error)) {
            return false;
        }
        if (const geojson::Value* stepSizeNode = member(step, "step")) {
            if (!evalNumber(*stepSizeNode, context + ".step", stepValue, error))
                return false;
        }
        if (stepValue == 0.0) {
            error = context + ".step must not be zero";
            return false;
        }
        const geojson::Value* body = member(step, "body");
        if (!body) {
            error = context + ": for requires 'body'";
            return false;
        }
        double index = from;
        while (stepValue > 0.0 ? index < to : index > to) {
            if (loopIterations_ >= data_.maxLoopIterations) {
                error = context + ": loop iteration limit exceeded (max " +
                        std::to_string(data_.maxLoopIterations) + ")";
                return false;
            }
            ++loopIterations_;
            evaluator_.pushScope();
            EvalScopeGuard scope{&evaluator_};
            std::string declareError;
            if (!evaluator_.declare(varNode->string, ExpressionValue::number(index),
                                    declareError)) {
                error = context + ": " + declareError;
                return false;
            }
            if (!executeBlock(*body, context + ".body", loopDepth + 1, signal,
                              returnValue, error)) {
                return false;
            }
            if (signal == Signal::Return) return true;
            if (signal == Signal::Break) {
                signal = Signal::None;
                break;
            }
            if (signal == Signal::Continue) signal = Signal::None;
            index += stepValue;
            if (!std::isfinite(index)) {
                error = context + ": for loop index became non-finite";
                return false;
            }
        }
        return true;
    }
    if (op == "call") {
        const geojson::Value* nameNode = member(step, "name");
        if (!nameNode || nameNode->type != geojson::Value::Type::String) {
            error = context + ": call requires a string 'name'";
            return false;
        }
        std::vector<ExpressionValue> args;
        if (const geojson::Value* argsNode = member(step, "args")) {
            if (!argsNode->isArray()) {
                error = context + ".args must be an array";
                return false;
            }
            args.reserve(argsNode->array.size());
            for (std::size_t i = 0; i < argsNode->array.size(); ++i) {
                ExpressionValue value;
                if (!evalExpressionNode(
                        argsNode->array[i], value,
                        context + ".args[" + std::to_string(i) + "]", error)) {
                    return false;
                }
                args.push_back(std::move(value));
            }
        }
        const SceneProgramFunctionData* function = nullptr;
        for (const SceneProgramFunctionData& fn : data_.functions) {
            if (fn.name == nameNode->string) {
                function = &fn;
                break;
            }
        }
        if (!function) {
            error = context + ": unknown function '" + nameNode->string + "'";
            return false;
        }
        ExpressionValue ignored;
        return callUserFunction(*function,
                                std::span<const ExpressionValue>(args), ignored,
                                error);
    }
    if (op == "return") {
        ExpressionValue value = ExpressionValue::null();
        if (const geojson::Value* exprNode = member(step, "expr")) {
            if (exprNode->type != geojson::Value::Type::String) {
                error = context + ".expr must be a string";
                return false;
            }
            if (!evalSource(exprNode->string, value, context, error))
                return false;
        } else if (const geojson::Value* valueNode = member(step, "value")) {
            if (!evalLetValue(valueNode, nullptr, context, value, error))
                return false;
        }
        returnValue = std::move(value);
        signal = Signal::Return;
        return true;
    }
    if (op == "break" || op == "continue") {
        if (loopDepth <= 0) {
            error = context + ": '" + op + "' is only valid inside a for loop";
            return false;
        }
        signal = op == "break" ? Signal::Break : Signal::Continue;
        return true;
    }
    if (op == "stamp") {
        return executeStamp(step, context, error);
    }
    if (op == "repeat") {
        return executeRepeat(step, context, error);
    }
    if (op == "emitInstances") {
        return executeEmitInstances(step, context, error);
    }
    error = context + ": unknown step op '" + op + "'";
    return false;
}

bool ProgramExecutor::hostDetailFunction(const std::string& name,
                                         std::span<const ExpressionValue> args,
                                         ExpressionValue& result,
                                         std::string& error) {
    if (args.empty() || args.size() > 2) {
        error = "function '" + name + "' expects 1 or 2 arguments, got " +
                std::to_string(args.size());
        return false;
    }
    if (!args[0].isNumber() || !std::isfinite(args[0].numberValue())) {
        error = "function '" + name + "' expects a finite number as first argument";
        return false;
    }
    const double input = args[0].numberValue();
    const bool thicknessMode = name == "thicknessDetail";
    std::vector<SceneProgramDetailBucket> detailBuckets;
    std::vector<SceneProgramThicknessBucket> thicknessBuckets;
    if (args.size() == 2) {
        if (!args[1].isArray() || args[1].arrayItems().empty()) {
            error = "function '" + name +
                    "' expects a non-empty bucket array as second argument";
            return false;
        }
        const auto& items = args[1].arrayItems();
        bool allNumbers = true;
        for (const ExpressionValue& item : items) {
            if (!item.isNumber()) {
                allNumbers = false;
                break;
            }
        }
        if (allNumbers) {
            if (items.size() % 2 != 0) {
                error = "function '" + name +
                        "' flat bucket array must contain max/minSize pairs";
                return false;
            }
            for (std::size_t i = 0; i < items.size(); i += 2) {
                const double threshold = items[i].numberValue();
                const double minSize = items[i + 1].numberValue();
                if (!std::isfinite(threshold) || !std::isfinite(minSize) ||
                    !(minSize > 0.0)) {
                    error = "function '" + name +
                            "': bucket thresholds and minSize must be finite "
                            "and minSize > 0";
                    return false;
                }
                if (thicknessMode) {
                    thicknessBuckets.push_back({threshold, minSize});
                } else {
                    detailBuckets.push_back({threshold, true, minSize});
                }
            }
        } else {
            for (std::size_t i = 0; i < items.size(); ++i) {
                if (!items[i].isRecord()) {
                    error = "function '" + name +
                            "' buckets must be records or flat number pairs";
                    return false;
                }
                const ExpressionValue* minSize =
                    items[i].findField("minSize");
                if (!minSize || !minSize->isNumber() ||
                    !(minSize->numberValue() > 0.0) ||
                    !std::isfinite(minSize->numberValue())) {
                    error = "function '" + name +
                            "': bucket record requires positive finite 'minSize'";
                    return false;
                }
                if (thicknessMode) {
                    const ExpressionValue* minField = items[i].findField("min");
                    if (!minField) minField = items[i].findField("minThickness");
                    if (!minField || !minField->isNumber() ||
                        !std::isfinite(minField->numberValue())) {
                        error = "function '" + name +
                                "': thickness bucket requires finite 'min'";
                        return false;
                    }
                    thicknessBuckets.push_back(
                        {minField->numberValue(), minSize->numberValue()});
                } else {
                    SceneProgramDetailBucket bucket;
                    bucket.minSize = minSize->numberValue();
                    const ExpressionValue* maxField = items[i].findField("max");
                    if (maxField) {
                        if (!maxField->isNumber() ||
                            !std::isfinite(maxField->numberValue())) {
                            error = "function '" + name +
                                    "': bucket 'max' must be finite";
                            return false;
                        }
                        bucket.maxRequested = maxField->numberValue();
                        bucket.hasMax = true;
                    } else if (i + 1 != items.size()) {
                        error = "function '" + name +
                                "': only the last detail bucket may omit 'max'";
                        return false;
                    }
                    detailBuckets.push_back(bucket);
                }
            }
        }
    }
    if (thicknessMode) {
        const auto& buckets =
            args.size() == 2 ? thicknessBuckets : data_.thicknessBuckets;
        const double t = std::max(input, 0.0);
        double out = buckets.empty() ? 0.05 : buckets.back().minSize;
        for (const SceneProgramThicknessBucket& bucket : buckets) {
            if (t >= bucket.minThickness) {
                out = bucket.minSize;
                break;
            }
        }
        result = ExpressionValue::number(out);
        return true;
    }
    const auto& buckets = args.size() == 2 ? detailBuckets : data_.detailBuckets;
    double out = buckets.empty() ? 0.40 : buckets.back().minSize;
    for (const SceneProgramDetailBucket& bucket : buckets) {
        if (!bucket.hasMax || input <= bucket.maxRequested) {
            out = bucket.minSize;
            break;
        }
    }
    result = ExpressionValue::number(out);
    return true;
}

bool ProgramExecutor::callUserFunction(const SceneProgramFunctionData& function,
                                       std::span<const ExpressionValue> args,
                                       ExpressionValue& result,
                                       std::string& error) {
    if (functionDepth_ >= data_.expressionLimits.maxCallDepth) {
        error = "function call depth limit exceeded (max " +
                std::to_string(data_.expressionLimits.maxCallDepth) + ")";
        return false;
    }
    if (args.size() != function.params.size()) {
        error = "function '" + function.name + "' expects " +
                std::to_string(function.params.size()) + " argument" +
                (function.params.size() == 1 ? "" : "s") + ", got " +
                std::to_string(args.size());
        return false;
    }
    struct DepthGuard {
        std::size_t& depth;
        ~DepthGuard() { --depth; }
    };
    ++functionDepth_;
    DepthGuard depthGuard{functionDepth_};
    evaluator_.pushScope();
    EvalScopeGuard scopeGuard{&evaluator_};
    for (std::size_t i = 0; i < function.params.size(); ++i) {
        std::string declareError;
        if (!evaluator_.declare(function.params[i], args[i], declareError)) {
            error = "function '" + function.name + "': " + declareError;
            return false;
        }
    }
    if (function.expressionBody) {
        return evalSource(function.expression, result,
                          "function '" + function.name + "'", error);
    }
    Signal signal = Signal::None;
    ExpressionValue returned = ExpressionValue::null();
    if (!executeBlock(function.steps, "function '" + function.name + "'", 0,
                      signal, returned, error)) {
        return false;
    }
    if (signal == Signal::Break || signal == Signal::Continue) {
        error = "function '" + function.name +
                "': break/continue escaped outside a loop";
        return false;
    }
    result = signal == Signal::Return ? returned : ExpressionValue::null();
    return true;
}

bool ProgramExecutor::hostCallback(std::string_view name,
                                   std::span<const ExpressionValue> args,
                                   ExpressionValue& result,
                                   std::string& error) {
    if (name == "resolvedDetail" || name == "thicknessDetail") {
        return hostDetailFunction(std::string(name), args, result, error);
    }
    for (const SceneProgramFunctionData& function : data_.functions) {
        if (function.name == name) {
            return callUserFunction(function, args, result, error);
        }
    }
    error = "unknown function '" + std::string(name) + "'";
    return false;
}

bool ProgramExecutor::bakeImpostors(std::string& error) {
    for (std::size_t i = 0; i < data_.impostors.size(); ++i) {
        if (!impostorUsed_[i]) continue;
        const SceneProgramImpostorData& def = data_.impostors[i];
        const std::string context = "program.impostors." + def.name;
        int layerIndex = -1;
        if (!resolveLayerByName(def.layer, layerIndex, error)) return false;
        ShapeTree tree;
        ShapeInfo shapeInfo;
        if (!buildShape(def.model, tree, shapeInfo,
                        static_cast<float>(data_.sdfBias),
                        context + ".model", error)) {
            return false;
        }
        if (!tree.root) {
            error = context + ".model produced no SDF";
            return false;
        }
        glm::vec3 boundsMin(0.0f);
        glm::vec3 boundsMax(0.0f);
        glm::vec3 albedo(0.0f);
        if (!evalVec3(def.boundsMin, context + ".boundsMin", boundsMin, error) ||
            !evalVec3(def.boundsMax, context + ".boundsMax", boundsMax, error) ||
            !evalVec3(def.linearAlbedo, context + ".linearAlbedo", albedo,
                      error)) {
            return false;
        }
        if (boundsMax.x <= boundsMin.x || boundsMax.y <= boundsMin.y ||
            boundsMax.z <= boundsMin.z) {
            error = context + ": boundsMax must exceed boundsMin on every axis";
            return false;
        }
        uint32_t seed = 0;
        if (!evalUInt32(def.seed, context + ".seed", seed, error)) return false;
        int maxSteps = 56;
        if (!evalInt(def.maxSteps, context + ".maxSteps", maxSteps, error))
            return false;
        if (maxSteps < 1 || maxSteps > 4096) {
            error = context + ".maxSteps must be in [1, 4096]";
            return false;
        }
        double surfaceEpsilon = 0.004;
        if (!evalNumber(def.surfaceEpsilon, context + ".surfaceEpsilon",
                        surfaceEpsilon, error)) {
            return false;
        }
        if (!(surfaceEpsilon > 0.0) || !std::isfinite(surfaceEpsilon)) {
            error = context + ".surfaceEpsilon must be positive and finite";
            return false;
        }
        int tileResolution = 128;
        if (!evalInt(def.tileResolution, context + ".tileResolution",
                     tileResolution, error)) {
            return false;
        }
        if (tileResolution < 16 || tileResolution > 256) {
            error = context + ".tileResolution must be in [16, 256]";
            return false;
        }
        double handoffDistance = 0.0;
        if (!evalNumber(def.handoffDistance, context + ".handoffDistance",
                        handoffDistance, error)) {
            return false;
        }
        if (handoffDistance < 0.0 || !std::isfinite(handoffDistance)) {
            error = context + ".handoffDistance must be non-negative and finite";
            return false;
        }
        const std::shared_ptr<const LayerImpostorAtlas> atlas =
            bakeSdfModelImpostorAtlas(
                *tree.root, boundsMin, boundsMax, albedo, seed,
                static_cast<uint32_t>(maxSteps),
                static_cast<float>(surfaceEpsilon),
                static_cast<uint32_t>(tileResolution));
        if (!atlas) {
            error = context + ": failed to bake impostor atlas";
            return false;
        }
        auto asset = std::make_shared<LayerImpostor>();
        asset->atlasData = atlas;
        asset->instances = impostorInstances_[i];
        asset->impostorDistance = static_cast<float>(handoffDistance);
        asset->revision = atlas->revision;
        if (!asset->valid()) {
            error = context + ": baked impostor atlas is invalid";
            return false;
        }
        const uint64_t atlasBytes =
            static_cast<uint64_t>(atlas->atlas.size()) +
            static_cast<uint64_t>(atlas->normalAtlas.size()) +
            (LayerImpostor::kMipChainBytes > atlas->atlas.size()
                 ? LayerImpostor::kMipChainBytes - atlas->atlas.size()
                 : 0u);
        std::cout << "\t[SceneProgram] impostor name='" << def.name
                  << "' layer='" << def.layer << "' index=" << layerIndex
                  << " realSdfInstances=" << asset->instances.size()
                  << " impostorInstances=" << asset->instances.size()
                  << " atlases=1 atlasBytes=" << atlasBytes
                  << " impostorDistance=" << asset->impostorDistance << "m\n";
        bindings_.push_back(
            {static_cast<std::size_t>(layerIndex),
             std::shared_ptr<const LayerImpostor>(asset)});
    }
    std::sort(bindings_.begin(), bindings_.end(),
              [](const SceneContentBuilder::LayerImpostorBinding& a,
                 const SceneContentBuilder::LayerImpostorBinding& b) {
                  return a.layerIndex < b.layerIndex;
              });
    return true;
}

bool ProgramExecutor::run(bool resetLayers) {
    evaluator_.resetBudget();
    evaluator_.setHostCall(
        [this](std::string_view name, std::span<const ExpressionValue> args,
               ExpressionValue& result, std::string& error) {
            return hostCallback(name, args, result, error);
        });

    std::vector<std::string> targetNames;
    scanBlockLayers(data_.steps, targetNames);
    for (const SceneProgramFunctionData& function : data_.functions) {
        if (!function.expressionBody) scanBlockLayers(function.steps, targetNames);
    }

    std::vector<bool> targeted;
    if (resetLayers) {
        if (!this->resetLayers(targetNames, targeted, error_)) return false;
    } else {
        targeted.assign(octrees_.size(), false);
        precleared_.assign(octrees_.size(), false);
    }
    targeted_ = targeted;
    layerUsed_.assign(octrees_.size(), false);
    layerStampCounts_.assign(octrees_.size(), 0);
    impostorUsed_.assign(data_.impostors.size(), false);
    impostorInstances_.assign(data_.impostors.size(), {});
    bindings_.clear();
    labelCounts_.clear();
    stamps_ = 0;
    instances_ = 0;
    loopIterations_ = 0;
    functionDepth_ = 0;

    evaluator_.pushScope();
    EvalScopeGuard constantsScope{&evaluator_};
    for (const auto& [name, value] : data_.constants.recordFields()) {
        std::string declareError;
        if (!evaluator_.declare(name, value, declareError)) {
            error_ = "program.constants." + name + ": " + declareError;
            return false;
        }
    }
    evaluator_.pushScope();
    EvalScopeGuard stepsScope{&evaluator_};

    Signal signal = Signal::None;
    ExpressionValue returnValue;
    if (!executeBlock(data_.steps, "program.steps", 0, signal, returnValue,
                      error_)) {
        return false;
    }
    if (signal == Signal::Break || signal == Signal::Continue) {
        error_ = "program.steps: break/continue outside loop";
        return false;
    }
    if (!bakeImpostors(error_)) return false;

    std::cout << "\t[SceneProgram] built:";
    for (std::size_t i = 0; i < octrees_.size(); ++i) {
        if (layerStampCounts_[i] == 0) continue;
        std::string layerName = "layer" + std::to_string(i);
        if (i < layers_.size()) layerName = layers_[i].name;
        std::cout << " " << layerName << "(stamps=" << layerStampCounts_[i]
                  << ")";
    }
    std::cout << " stamps=" << stamps_ << " instances=" << instances_
              << " impostors=" << bindings_.size();
    if (!labelCounts_.empty()) {
        std::cout << " labels={";
        bool firstLabel = true;
        for (const auto& [name, count] : labelCounts_) {
            if (!firstLabel) std::cout << ", ";
            firstLabel = false;
            std::cout << name << ":" << count;
        }
        std::cout << "}";
    }
    std::cout << "\n";
    return true;
}

std::vector<SceneContentBuilder::LayerImpostorBinding>
ProgramExecutor::takeBindings() {
    return std::move(bindings_);
}

} // namespace

struct SceneProgramScene::Impl {
    std::vector<SceneContentBuilder::SceneLayerInfo> layers;
    bool hasExplicitProgram = false;
    SceneProgram program;
    std::vector<SceneContentBuilder::LayerImpostorBinding> bindings;
    std::string error;
    bool succeeded = false;
};

SceneProgramScene::SceneProgramScene() : impl_(std::make_unique<Impl>()) {}

SceneProgramScene::SceneProgramScene(SceneProgram program)
    : impl_(std::make_unique<Impl>()) {
    impl_->program = std::move(program);
    impl_->hasExplicitProgram = true;
    if (!impl_->program.valid()) impl_->error = impl_->program.error();
}

SceneProgramScene::~SceneProgramScene() = default;

bool SceneProgramScene::setProgram(const geojson::Value& program,
                                   std::string* error) {
    impl_->program = SceneProgram::parse(program, error);
    impl_->hasExplicitProgram = true;
    impl_->bindings.clear();
    impl_->succeeded = false;
    impl_->error = impl_->program.valid() ? std::string() : impl_->program.error();
    if (!impl_->program.valid() && error && error->empty()) *error = impl_->error;
    return impl_->program.valid();
}

bool SceneProgramScene::setProgramJson(const std::string& json,
                                       std::string* error) {
    impl_->program = SceneProgram::parseJson(json, error);
    impl_->hasExplicitProgram = true;
    impl_->bindings.clear();
    impl_->succeeded = false;
    impl_->error = impl_->program.valid() ? std::string() : impl_->program.error();
    if (!impl_->program.valid() && error && error->empty()) *error = impl_->error;
    return impl_->program.valid();
}

const SceneProgram& SceneProgramScene::program() const {
    return impl_->program;
}

void SceneProgramScene::setSceneLayers(
    const std::vector<SceneContentBuilder::SceneLayerInfo>& layers) {
    impl_->layers = layers;
}

void SceneProgramScene::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    impl_->bindings.clear();
    impl_->error.clear();
    impl_->succeeded = false;

    auto reportError = [&](const std::string& message) {
        impl_->error = message;
        std::cerr << "[SceneProgram] " << message << "\n";
    };

    if (!impl_->hasExplicitProgram) {
        if (!sceneDocument()) {
            reportError("no scene program set and no SceneDocument attached");
            return;
        }
        const geojson::Value* programNode =
            sceneDocument()->configObject("program");
        if (programNode) {
            std::string parseError;
            impl_->program = SceneProgram::parse(*programNode, &parseError);
            if (!impl_->program.valid()) {
                reportError("invalid scene program: " +
                            (parseError.empty() ? impl_->program.error()
                                                : parseError));
                return;
            }
        } else {
            // Model-program scene: sceneConfiguration.models lists `.vkmodel`
            // references. Program-bearing models execute sequentially into the
            // shared octrees; flat operation models stamp normally.
            const geojson::Value* modelsNode =
                sceneDocument()->configMember("models");
            if (!modelsNode || !modelsNode->isArray()) {
                reportError("scene document has no sceneConfiguration.program "
                            "or sceneConfiguration.models array");
                return;
            }
            struct ModelEntry {
                std::string file;
                std::string modelType;
                std::string layer;
                geojson::Value program;
                bool hasProgram = false;
                ModelDocument flatModel;
                bool hasFlatModel = false;
            };
            std::vector<ModelEntry> entries;
            ModelDocumentLibrary fallbackLibrary;
            bool fallbackLoaded = false;
            for (size_t i = 0; i < modelsNode->array.size(); ++i) {
                const geojson::Value& node = modelsNode->array[i];
                if (!node.isObject()) {
                    reportError("sceneConfiguration.models[" +
                                std::to_string(i) + "] must be an object");
                    return;
                }
                ModelEntry entry;
                documentJsonReadString(node, "file", entry.file);
                documentJsonReadString(node, "model", entry.modelType);
                documentJsonReadString(node, "layer", entry.layer);
                ModelDocument model;
                std::string loadError;
                bool loaded = false;
                if (!entry.file.empty()) {
                    ModelDocumentLibrary::resolveDocumentPath(entry.file);
                    const std::string resolved =
                        ModelDocumentLibrary::resolveDocumentPath(entry.file);
                    loaded = model.loadFromFile(resolved, &loadError);
                } else if (!entry.modelType.empty()) {
                    if (!fallbackLoaded) {
                        fallbackLibrary.loadBuiltins();
                        fallbackLoaded = true;
                    }
                    const ModelDocument* found =
                        fallbackLibrary.findByType(entry.modelType);
                    if (found) {
                        model = *found;
                        loaded = true;
                    } else {
                        loadError = "model type not found";
                    }
                } else {
                    loadError = "entry requires 'file' or 'model'";
                }
                if (!loaded) {
                    reportError("sceneConfiguration.models[" +
                                std::to_string(i) + "]: " + loadError);
                    return;
                }
                if (model.hasProgram()) {
                    entry.program = model.program;
                    entry.hasProgram = true;
                } else {
                    entry.flatModel = std::move(model);
                    entry.hasFlatModel = true;
                }
                entries.push_back(std::move(entry));
            }

            // Determine the shared root cube from the first program model (or
            // sceneConfiguration rootHalfExtent/rootMinY as a fallback).
            glm::vec3 rootMin(-512.0f, -512.0f, -512.0f);
            float rootLength = 1024.0f;
            bool haveRoot = false;
            for (const ModelEntry& entry : entries) {
                if (!entry.hasProgram) continue;
                const geojson::Value* root =
                    documentJsonMember(entry.program, "root");
                if (!root || !root->isObject()) continue;
                glm::vec3 minValue(0.0f);
                double length = 0.0;
                if (documentJsonReadVec3(documentJsonMember(*root, "min"),
                                         minValue) &&
                    documentJsonReadNumber(*root, "length", length) &&
                    length > 0.0) {
                    rootMin = minValue;
                    rootLength = static_cast<float>(length);
                    haveRoot = true;
                    break;
                }
            }
            if (!haveRoot && sceneDocument()) {
                const geojson::Value& cfg = sceneDocument()->sceneConfiguration;
                double half = 512.0;
                documentJsonReadNumber(cfg, "rootHalfExtent", half);
                double minY = -half;
                documentJsonReadNumber(cfg, "rootMinY", minY);
                rootMin = glm::vec3(static_cast<float>(-half),
                                    static_cast<float>(minY),
                                    static_cast<float>(-half));
                rootLength = static_cast<float>(2.0 * half);
            }
            if (octrees.empty() || !octrees[0]) {
                reportError("octree layer 0 is null");
                return;
            }
            for (Octree* tree : octrees) {
                if (!tree) continue;
                tree->setMin(rootMin);
                tree->setLength(rootLength);
                tree->reset();
            }
            std::vector<bool> layerUsed(octrees.size(), false);
            for (const ModelEntry& entry : entries) {
                if (entry.hasFlatModel) {
                    if (entry.layer.empty()) continue; // resolved below
                    int layerIndex = -1;
                    for (size_t l = 0; l < impl_->layers.size(); ++l)
                        if (impl_->layers[l].name == entry.layer) layerIndex = static_cast<int>(l);
                    if (layerIndex >= 0 &&
                        static_cast<size_t>(layerIndex) < octrees.size() &&
                        octrees[static_cast<size_t>(layerIndex)]) {
                        Octree& tree = *octrees[static_cast<size_t>(layerIndex)];
                        tree.setMin(rootMin);
                        tree.setLength(rootLength);
                        tree.reset();
                        Octree::OctreeNodeDataHandler noop =
                            [](const OctreeNodeData&) {};
                        std::string stampError;
                        if (!entry.flatModel.stamp(tree, noop, noop,
                                                   glm::vec3(0.0f), 0.0f,
                                                   &stampError)) {
                            reportError("model stamp failed: " + stampError);
                            return;
                        }
                        layerUsed[static_cast<size_t>(layerIndex)] = true;
                    }
                }
                if (!entry.hasProgram) continue;
                SceneProgram program =
                    SceneProgram::parse(entry.program);
                if (!program.valid()) {
                    reportError("model program parse failed: " + program.error());
                    return;
                }
                ProgramExecutor executor(*program.data_, impl_->layers, octrees,
                                         updateHandlers, deleteHandlers);
                for (const std::string& layerName : executor.referencedLayers()) {
                    for (size_t l = 0; l < impl_->layers.size(); ++l) {
                        if (impl_->layers[l].name != layerName) continue;
                        if (l < octrees.size() && octrees[l] &&
                            (!octrees[l]->root ||
                             octrees[l]->root->getType() == SpaceType::Empty)) {
                            octrees[l]->setMin(rootMin);
                            octrees[l]->setLength(rootLength);
                            octrees[l]->reset();
                        }
                        break;
                    }
                }
                if (!executor.run(false)) {
                    reportError(executor.error().empty()
                                    ? "model program failed"
                                    : executor.error());
                    return;
                }
                for (size_t l = 0; l < octrees.size(); ++l) {
                    if (executor.layerStampCounts()[l] > 0) layerUsed[l] = true;
                }
                std::vector<SceneContentBuilder::LayerImpostorBinding> bindings =
                    executor.takeBindings();
                for (auto& binding : bindings) {
                    bool replaced = false;
                    for (auto& existing : impl_->bindings) {
                        if (existing.layerIndex == binding.layerIndex) {
                            existing = std::move(binding);
                            replaced = true;
                            break;
                        }
                    }
                    if (!replaced) impl_->bindings.push_back(std::move(binding));
                }
            }
            for (size_t l = 0; l < octrees.size(); ++l) {
                if (!octrees[l]) continue;
                if (!layerUsed[l] && octrees[l]->root) {
                    octrees[l]->root->setType(SpaceType::Empty);
                    octrees[l]->root->setBrush(DISCARD_BRUSH_INDEX);
                }
            }
            std::sort(impl_->bindings.begin(), impl_->bindings.end(),
                      [](const SceneContentBuilder::LayerImpostorBinding& a,
                         const SceneContentBuilder::LayerImpostorBinding& b) {
                          return a.layerIndex < b.layerIndex;
                      });
            impl_->succeeded = true;
            return;
        }
    }
    if (!impl_->program.valid()) {
        reportError("invalid scene program: " + impl_->program.error());
        return;
    }
    const SceneProgramData& data = *impl_->program.data_;
    ProgramExecutor executor(data, impl_->layers, octrees, updateHandlers,
                             deleteHandlers);
    if (!executor.run()) {
        reportError(executor.error().empty() ? "scene program failed"
                                             : executor.error());
        return;
    }
    impl_->bindings = executor.takeBindings();
    impl_->succeeded = true;
}

std::vector<SceneContentBuilder::LayerImpostorBinding>
SceneProgramScene::layerImpostors() const {
    return impl_->bindings;
}

const geojson::Value* SceneProgramScene::graphicsPolicy() const {
    return impl_->program.graphicsPolicy();
}

ExpressionValue SceneProgramScene::graphicsPolicyValue() const {
    return impl_->program.graphicsPolicyValue();
}

std::vector<int> SceneProgramScene::proceduralMaterialBases() const {
    return impl_->program.proceduralMaterialBases();
}

bool SceneProgramScene::materialBaseHsv(int base, glm::vec3& hsv) const {
    return impl_->program.materialBaseHsv(base, hsv);
}

const std::string& SceneProgramScene::error() const {
    return impl_->error;
}

bool SceneProgramScene::succeeded() const {
    return impl_->succeeded;
}
