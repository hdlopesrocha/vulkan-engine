#include "src/geometry/sdf/composition/BrushEntryJson.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <variant>
#include <vector>

#include "src/core/animation/AnimationJson.hpp"

namespace {

geojson::Value numberValue(double v) {
    geojson::Value out;
    out.type = geojson::Value::Type::Number;
    out.number = v;
    return out;
}
geojson::Value stringValue(const std::string& s) {
    geojson::Value out;
    out.type = geojson::Value::Type::String;
    out.string = s;
    return out;
}
geojson::Value boolValue(bool b) {
    geojson::Value out;
    out.type = geojson::Value::Type::Bool;
    out.boolean = b;
    return out;
}
geojson::Value objectValue() {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    return out;
}
geojson::Value arrayValue() {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    return out;
}
geojson::Value vec2Json(const glm::vec2& v) {
    geojson::Value a = arrayValue();
    a.array.push_back(numberValue(v.x));
    a.array.push_back(numberValue(v.y));
    return a;
}
geojson::Value vec3Json(const glm::vec3& v) {
    geojson::Value a = arrayValue();
    a.array.push_back(numberValue(v.x));
    a.array.push_back(numberValue(v.y));
    a.array.push_back(numberValue(v.z));
    return a;
}
geojson::Value quatJson(const glm::quat& q) {
    geojson::Value a = arrayValue();
    a.array.push_back(numberValue(q.w));
    a.array.push_back(numberValue(q.x));
    a.array.push_back(numberValue(q.y));
    a.array.push_back(numberValue(q.z));
    return a;
}
double readNumber(const geojson::Value& obj, const char* key, double fallback) {
    const auto* v = animationJsonMember(obj, key);
    return (v && animationJsonIsFiniteNumber(*v)) ? v->number : fallback;
}
int readInt(const geojson::Value& obj, const char* key, int fallback) {
    const auto* v = animationJsonMember(obj, key);
    return (v && animationJsonIsFiniteNumber(*v)) ? static_cast<int>(std::llround(v->number)) : fallback;
}
bool readBool(const geojson::Value& obj, const char* key, bool fallback) {
    const auto* v = animationJsonMember(obj, key);
    return (v && v->type == geojson::Value::Type::Bool) ? v->boolean : fallback;
}
std::string readString(const geojson::Value& obj, const char* key, const std::string& fallback) {
    const auto* v = animationJsonMember(obj, key);
    return (v && v->type == geojson::Value::Type::String) ? v->string : fallback;
}
glm::vec2 readVec2(const geojson::Value& obj, const char* key, const glm::vec2& fallback) {
    const auto* v = animationJsonMember(obj, key);
    if (!v || !v->isArray() || v->array.size() < 2) return fallback;
    return glm::vec2(static_cast<float>(v->array[0].number),
                     static_cast<float>(v->array[1].number));
}
glm::vec3 readVec3(const geojson::Value& obj, const char* key, const glm::vec3& fallback) {
    const auto* v = animationJsonMember(obj, key);
    if (!v || !v->isArray() || v->array.size() < 3) return fallback;
    return glm::vec3(static_cast<float>(v->array[0].number),
                     static_cast<float>(v->array[1].number),
                     static_cast<float>(v->array[2].number));
}
glm::quat readQuat(const geojson::Value& obj, const char* key, const glm::quat& fallback) {
    const auto* v = animationJsonMember(obj, key);
    if (!v || !v->isArray() || v->array.size() < 4) return fallback;
    glm::quat q(static_cast<float>(v->array[0].number),
                static_cast<float>(v->array[1].number),
                static_cast<float>(v->array[2].number),
                static_cast<float>(v->array[3].number));
    const float len2 = glm::dot(q, q);
    if (len2 < 1e-12f) return glm::quat(1, 0, 0, 0);
    return std::fabs(len2 - 1.0f) > 1e-4f ? glm::normalize(q) : q;
}
const char* secondaryOpName(SecondarySdfOperation op) {
    switch (op) {
        case SecondarySdfOperation::Displace: return "displace";
        case SecondarySdfOperation::Union: return "union";
        case SecondarySdfOperation::Intersection: return "intersection";
        case SecondarySdfOperation::Subtraction: return "subtraction";
    }
    return "displace";
}
SecondarySdfOperation parseSecondaryOp(const std::string& s) {
    if (s == "union") return SecondarySdfOperation::Union;
    if (s == "intersection") return SecondarySdfOperation::Intersection;
    if (s == "subtraction") return SecondarySdfOperation::Subtraction;
    return SecondarySdfOperation::Displace;
}

geojson::Value targetToJson(const BrushSdfTarget& t) {
    geojson::Value o = objectValue();
    animationJsonSetMember(o, "sdfType", numberValue(t.sdfType));
    animationJsonSetMember(o, "scale", vec3Json(t.scale));
    animationJsonSetMember(o, "translate", vec3Json(t.translate));
    animationJsonSetMember(o, "yaw", numberValue(t.yaw));
    animationJsonSetMember(o, "pitch", numberValue(t.pitch));
    animationJsonSetMember(o, "roll", numberValue(t.roll));
    animationJsonSetMember(o, "rot", quatJson(t.rot));
    animationJsonSetMember(o, "minSize", numberValue(t.minSize));
    animationJsonSetMember(o, "capsuleA", vec3Json(t.capsuleA));
    animationJsonSetMember(o, "capsuleB", vec3Json(t.capsuleB));
    animationJsonSetMember(o, "capsuleRadius", numberValue(t.capsuleRadius));
    animationJsonSetMember(o, "torusRadii", vec2Json(t.torusRadii));
    animationJsonSetMember(o, "taperedCylinderRadii", vec2Json(t.taperedCylinderRadii));
    animationJsonSetMember(o, "taperedCapsuleRadii", vec2Json(t.taperedCapsuleRadii));
    animationJsonSetMember(o, "prismSides", numberValue(t.prismSides));
    animationJsonSetMember(o, "prismRadius", numberValue(t.prismRadius));
    animationJsonSetMember(o, "prismHalfDepth", numberValue(t.prismHalfDepth));
    animationJsonSetMember(o, "sweepMode", boolValue(t.sweepMode));
    animationJsonSetMember(o, "previousTranslate", vec3Json(t.previousTranslate));
    animationJsonSetMember(o, "svgPath", stringValue(t.svgPath));
    animationJsonSetMember(o, "svgTintFromFill", boolValue(t.svgTintFromFill));
    return o;
}
BrushSdfTarget targetFromJson(const geojson::Value& o) {
    BrushSdfTarget t;
    t.sdfType = readInt(o, "sdfType", t.sdfType);
    t.scale = readVec3(o, "scale", t.scale);
    t.translate = readVec3(o, "translate", t.translate);
    t.yaw = static_cast<float>(readNumber(o, "yaw", t.yaw));
    t.pitch = static_cast<float>(readNumber(o, "pitch", t.pitch));
    t.roll = static_cast<float>(readNumber(o, "roll", t.roll));
    t.rot = readQuat(o, "rot", t.rot);
    t.minSize = static_cast<float>(readNumber(o, "minSize", t.minSize));
    t.capsuleA = readVec3(o, "capsuleA", t.capsuleA);
    t.capsuleB = readVec3(o, "capsuleB", t.capsuleB);
    t.capsuleRadius = static_cast<float>(readNumber(o, "capsuleRadius", t.capsuleRadius));
    t.torusRadii = readVec2(o, "torusRadii", t.torusRadii);
    t.taperedCylinderRadii = readVec2(o, "taperedCylinderRadii", t.taperedCylinderRadii);
    t.taperedCapsuleRadii = readVec2(o, "taperedCapsuleRadii", t.taperedCapsuleRadii);
    t.prismSides = readInt(o, "prismSides", t.prismSides);
    t.prismRadius = static_cast<float>(readNumber(o, "prismRadius", t.prismRadius));
    t.prismHalfDepth = static_cast<float>(readNumber(o, "prismHalfDepth", t.prismHalfDepth));
    t.sweepMode = readBool(o, "sweepMode", t.sweepMode);
    t.previousTranslate = readVec3(o, "previousTranslate", t.previousTranslate);
    t.svgPath = readString(o, "svgPath", t.svgPath);
    t.svgTintFromFill = readBool(o, "svgTintFromFill", t.svgTintFromFill);
    return t;
}

geojson::Value operandToJson(const BrushOperand& op) {
    geojson::Value o = objectValue();
    animationJsonSetMember(o, "index", numberValue(op.index));
    animationJsonSetMember(o, "isOperation", boolValue(op.isOperation));
    return o;
}
BrushOperand operandFromJson(const geojson::Value& o) {
    BrushOperand op;
    op.index = static_cast<uint32_t>(std::max(0, readInt(o, "index", 0)));
    op.isOperation = readBool(o, "isOperation", false);
    return op;
}
geojson::Value primitiveToJson(const CompositePrimitive& p) {
    geojson::Value o = objectValue();
    animationJsonSetMember(o, "sdfType", numberValue(p.sdfType));
    animationJsonSetMember(o, "materialIndex", numberValue(p.materialIndex));
    animationJsonSetMember(o, "scale", vec3Json(p.scale));
    animationJsonSetMember(o, "translate", vec3Json(p.translate));
    animationJsonSetMember(o, "rot", quatJson(p.rot));
    animationJsonSetMember(o, "minSize", numberValue(p.minSize));
    animationJsonSetMember(o, "useEffect", boolValue(p.useEffect));
    animationJsonSetMember(o, "effectType", numberValue(p.effectType));
    animationJsonSetMember(o, "effectAmplitude", numberValue(p.effectAmplitude));
    animationJsonSetMember(o, "effectFrequency", numberValue(p.effectFrequency));
    animationJsonSetMember(o, "effectThreshold", numberValue(p.effectThreshold));
    animationJsonSetMember(o, "effectCellSize", numberValue(p.effectCellSize));
    animationJsonSetMember(o, "effectBrightness", numberValue(p.effectBrightness));
    animationJsonSetMember(o, "effectContrast", numberValue(p.effectContrast));
    animationJsonSetMember(o, "capsuleA", vec3Json(p.capsuleA));
    animationJsonSetMember(o, "capsuleB", vec3Json(p.capsuleB));
    animationJsonSetMember(o, "capsuleRadius", numberValue(p.capsuleRadius));
    animationJsonSetMember(o, "torusRadii", vec2Json(p.torusRadii));
    animationJsonSetMember(o, "taperedCylinderRadii", vec2Json(p.taperedCylinderRadii));
    animationJsonSetMember(o, "taperedCapsuleRadii", vec2Json(p.taperedCapsuleRadii));
    animationJsonSetMember(o, "prismSides", numberValue(p.prismSides));
    animationJsonSetMember(o, "prismRadius", numberValue(p.prismRadius));
    animationJsonSetMember(o, "prismHalfDepth", numberValue(p.prismHalfDepth));
    animationJsonSetMember(o, "sweepMode", boolValue(p.sweepMode));
    animationJsonSetMember(o, "previousTranslate", vec3Json(p.previousTranslate));
    animationJsonSetMember(o, "hsv", vec3Json(p.hsv));
    animationJsonSetMember(o, "svgPath", stringValue(p.svgPath));
    animationJsonSetMember(o, "svgTintFromFill", boolValue(p.svgTintFromFill));
    return o;
}
CompositePrimitive primitiveFromJson(const geojson::Value& o) {
    CompositePrimitive p;
    p.sdfType = readInt(o, "sdfType", p.sdfType);
    p.materialIndex = readInt(o, "materialIndex", p.materialIndex);
    p.scale = readVec3(o, "scale", p.scale);
    p.translate = readVec3(o, "translate", p.translate);
    p.rot = readQuat(o, "rot", p.rot);
    p.minSize = static_cast<float>(readNumber(o, "minSize", p.minSize));
    p.useEffect = readBool(o, "useEffect", p.useEffect);
    p.effectType = readInt(o, "effectType", p.effectType);
    p.effectAmplitude = static_cast<float>(readNumber(o, "effectAmplitude", p.effectAmplitude));
    p.effectFrequency = static_cast<float>(readNumber(o, "effectFrequency", p.effectFrequency));
    p.effectThreshold = static_cast<float>(readNumber(o, "effectThreshold", p.effectThreshold));
    p.effectCellSize = static_cast<float>(readNumber(o, "effectCellSize", p.effectCellSize));
    p.effectBrightness = static_cast<float>(readNumber(o, "effectBrightness", p.effectBrightness));
    p.effectContrast = static_cast<float>(readNumber(o, "effectContrast", p.effectContrast));
    p.capsuleA = readVec3(o, "capsuleA", p.capsuleA);
    p.capsuleB = readVec3(o, "capsuleB", p.capsuleB);
    p.capsuleRadius = static_cast<float>(readNumber(o, "capsuleRadius", p.capsuleRadius));
    p.torusRadii = readVec2(o, "torusRadii", p.torusRadii);
    p.taperedCylinderRadii = readVec2(o, "taperedCylinderRadii", p.taperedCylinderRadii);
    p.taperedCapsuleRadii = readVec2(o, "taperedCapsuleRadii", p.taperedCapsuleRadii);
    p.prismSides = readInt(o, "prismSides", p.prismSides);
    p.prismRadius = static_cast<float>(readNumber(o, "prismRadius", p.prismRadius));
    p.prismHalfDepth = static_cast<float>(readNumber(o, "prismHalfDepth", p.prismHalfDepth));
    p.sweepMode = readBool(o, "sweepMode", p.sweepMode);
    p.previousTranslate = readVec3(o, "previousTranslate", p.previousTranslate);
    p.hsv = readVec3(o, "hsv", p.hsv);
    p.svgPath = readString(o, "svgPath", p.svgPath);
    p.svgTintFromFill = readBool(o, "svgTintFromFill", p.svgTintFromFill);
    return p;
}
geojson::Value operationToJson(const OperationNode& node) {
    geojson::Value o = objectValue();
    animationJsonSetMember(o, "type", numberValue(static_cast<int>(node.type)));
    switch (node.type) {
        case CompositeOperationType::SmoothUnion:
        case CompositeOperationType::SmoothIntersection:
        case CompositeOperationType::SmoothSubtraction: {
            const auto* p = std::get_if<SmoothOperationParameters>(&node.parameters);
            animationJsonSetMember(o, "k", numberValue(p ? p->k : 0.5f));
            break;
        }
        case CompositeOperationType::Blend: {
            const auto* p = std::get_if<BlendParameters>(&node.parameters);
            animationJsonSetMember(o, "factor", numberValue(p ? p->factor : 0.5f));
            break;
        }
        default: break;
    }
    geojson::Value ops = arrayValue();
    for (const BrushOperand& op : node.operands) ops.array.push_back(operandToJson(op));
    animationJsonSetMember(o, "operands", std::move(ops));
    return o;
}
CompositeBrush compositeFromJson(const geojson::Value& o, std::string* error) {
    CompositeBrush brush;
    const auto* prims = animationJsonMember(o, "primitives");
    const auto* ops = animationJsonMember(o, "operations");
    if (prims && prims->isArray()) {
        for (const geojson::Value& p : prims->array)
            brush.addPrimitive(primitiveFromJson(p));
    }
    if (ops && ops->isArray()) {
        for (const geojson::Value& node : ops->array) {
            const int typeInt = readInt(node, "type", 0);
            const auto type = static_cast<CompositeOperationType>(
                std::clamp(typeInt, 0, 6));
            std::vector<BrushOperand> operands;
            if (const auto* arr = animationJsonMember(node, "operands");
                arr && arr->isArray()) {
                for (const geojson::Value& item : arr->array)
                    operands.push_back(operandFromJson(item));
            }
            OperationNode::Parameters params = UnionParameters{};
            switch (type) {
                case CompositeOperationType::Intersection: params = IntersectionParameters{}; break;
                case CompositeOperationType::Subtraction: params = SubtractionParameters{}; break;
                case CompositeOperationType::SmoothUnion:
                case CompositeOperationType::SmoothIntersection:
                case CompositeOperationType::SmoothSubtraction: {
                    SmoothOperationParameters p;
                    p.k = static_cast<float>(readNumber(node, "k", 0.5));
                    params = p;
                    break;
                }
                case CompositeOperationType::Blend: {
                    BlendParameters p;
                    p.factor = static_cast<float>(readNumber(node, "factor", 0.5));
                    params = p;
                    break;
                }
                default: params = UnionParameters{}; break;
            }
            const uint32_t index = brush.addOperation(type, operands, params);
            (void)index;
        }
    }
    if (const auto* root = animationJsonMember(o, "root")) {
        const BrushOperand op = operandFromJson(*root);
        if (op.isOperation && op.index < brush.operationCount())
            brush.setRoot(op);
        else if (!op.isOperation && op.index < brush.primitiveCount())
            brush.setRoot(op);
    }
    if (error && brush.hasRoot() &&
        (brush.root().isOperation ? brush.root().index >= brush.operationCount()
                                  : brush.root().index >= brush.primitiveCount()))
        *error = "composite brush root index out of range";
    return brush;
}

geojson::Value compositeToJson(const CompositeBrush& c) {
    geojson::Value o = objectValue();
    geojson::Value prims = arrayValue();
    for (const CompositePrimitive& p : c.primitives()) prims.array.push_back(primitiveToJson(p));
    animationJsonSetMember(o, "primitives", std::move(prims));
    geojson::Value ops = arrayValue();
    for (const OperationNode& node : c.operations()) ops.array.push_back(operationToJson(node));
    animationJsonSetMember(o, "operations", std::move(ops));
    animationJsonSetMember(o, "root", operandToJson(c.root()));
    animationJsonSetMember(o, "hasRoot", boolValue(c.hasRoot()));
    return o;
}
bool finiteVec(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
} // namespace

geojson::Value brushEntryToJson(const BrushEntry& e) {
    geojson::Value o = objectValue();
    animationJsonSetMember(o, "schemaVersion", numberValue(1));
    animationJsonSetMember(o, "sdfType", numberValue(e.sdfType));
    animationJsonSetMember(o, "brushMode", numberValue(e.brushMode));
    animationJsonSetMember(o, "targetLayer", numberValue(e.targetLayer));
    animationJsonSetMember(o, "materialIndex", numberValue(e.materialIndex));
    animationJsonSetMember(o, "textureMixerId", numberValue(e.textureMixerId));
    animationJsonSetMember(o, "textureMixerBrush", numberValue(e.textureMixerBrush));
    animationJsonSetMember(o, "textureMixerBlend", numberValue(e.textureMixerBlend));
    animationJsonSetMember(o, "scale", vec3Json(e.scale));
    animationJsonSetMember(o, "translate", vec3Json(e.translate));
    animationJsonSetMember(o, "yaw", numberValue(e.yaw));
    animationJsonSetMember(o, "pitch", numberValue(e.pitch));
    animationJsonSetMember(o, "roll", numberValue(e.roll));
    animationJsonSetMember(o, "rot", quatJson(e.rot));
    animationJsonSetMember(o, "snapTranslation", vec3Json(e.snapTranslation));
    animationJsonSetMember(o, "surfaceNormal", vec3Json(e.surfaceNormal));
    animationJsonSetMember(o, "minSize", numberValue(e.minSize));
    animationJsonSetMember(o, "useEffect", boolValue(e.useEffect));
    animationJsonSetMember(o, "effectType", numberValue(e.effectType));
    animationJsonSetMember(o, "effectAmplitude", numberValue(e.effectAmplitude));
    animationJsonSetMember(o, "effectFrequency", numberValue(e.effectFrequency));
    animationJsonSetMember(o, "effectThreshold", numberValue(e.effectThreshold));
    animationJsonSetMember(o, "effectCellSize", numberValue(e.effectCellSize));
    animationJsonSetMember(o, "effectBrightness", numberValue(e.effectBrightness));
    animationJsonSetMember(o, "effectContrast", numberValue(e.effectContrast));
    animationJsonSetMember(o, "capsuleA", vec3Json(e.capsuleA));
    animationJsonSetMember(o, "capsuleB", vec3Json(e.capsuleB));
    animationJsonSetMember(o, "capsuleRadius", numberValue(e.capsuleRadius));
    animationJsonSetMember(o, "torusRadii", vec2Json(e.torusRadii));
    animationJsonSetMember(o, "taperedCylinderRadii", vec2Json(e.taperedCylinderRadii));
    animationJsonSetMember(o, "taperedCapsuleRadii", vec2Json(e.taperedCapsuleRadii));
    animationJsonSetMember(o, "prismSides", numberValue(e.prismSides));
    animationJsonSetMember(o, "prismRadius", numberValue(e.prismRadius));
    animationJsonSetMember(o, "prismHalfDepth", numberValue(e.prismHalfDepth));
    animationJsonSetMember(o, "sweepMode", boolValue(e.sweepMode));
    animationJsonSetMember(o, "previousTranslate", vec3Json(e.previousTranslate));
    animationJsonSetMember(o, "useSecondarySdf", boolValue(e.useSecondarySdf));
    animationJsonSetMember(o, "secondarySdfType", numberValue(e.secondarySdfType));
    animationJsonSetMember(o, "secondarySdfOperation", stringValue(secondaryOpName(e.secondarySdfOperation)));
    animationJsonSetMember(o, "secondarySdfDisplacement", numberValue(e.secondarySdfDisplacement));
    animationJsonSetMember(o, "secondarySdfRepeat", numberValue(e.secondarySdfRepeat));
    animationJsonSetMember(o, "secondarySdfSegmentTime", numberValue(e.secondarySdfSegmentTime));
    animationJsonSetMember(o, "secondarySdfVelocity", vec3Json(e.secondarySdfVelocity));
    animationJsonSetMember(o, "secondarySdfIntensity", numberValue(e.secondarySdfIntensity));
    animationJsonSetMember(o, "secondarySdfRadius", numberValue(e.secondarySdfRadius));
    animationJsonSetMember(o, "secondarySdfHeight", numberValue(e.secondarySdfHeight));
    animationJsonSetMember(o, "secondarySdfTopRadius", numberValue(e.secondarySdfTopRadius));
    animationJsonSetMember(o, "secondarySdfVariation", numberValue(e.secondarySdfVariation));
    animationJsonSetMember(o, "secondarySdfAxis", vec3Json(e.secondarySdfAxis));
    animationJsonSetMember(o, "secondarySdfAxisMode", numberValue(e.secondarySdfAxisMode));
    animationJsonSetMember(o, "secondarySdfCaps", boolValue(e.secondarySdfCaps));
    animationJsonSetMember(o, "secondarySdfTargetType", numberValue(e.secondarySdfTargetType));
    animationJsonSetMember(o, "secondarySdfBlend", numberValue(e.secondarySdfBlend));
    animationJsonSetMember(o, "secondarySdfBlendEasing", numberValue(e.secondarySdfBlendEasing));
    animationJsonSetMember(o, "secondarySdfBlendRamp", numberValue(e.secondarySdfBlendRamp));
    animationJsonSetMember(o, "secondarySdfBlendRampOffset", numberValue(e.secondarySdfBlendRampOffset));
    animationJsonSetMember(o, "secondarySdfBlendRampLength", numberValue(e.secondarySdfBlendRampLength));
    animationJsonSetMember(o, "secondarySdfTargetRadius", numberValue(e.secondarySdfTargetRadius));
    animationJsonSetMember(o, "secondarySdfTargetHeight", numberValue(e.secondarySdfTargetHeight));
    animationJsonSetMember(o, "secondarySdfTargetTopRadius", numberValue(e.secondarySdfTargetTopRadius));
    animationJsonSetMember(o, "renderEnabled", boolValue(e.renderEnabled));
    animationJsonSetMember(o, "opacity", numberValue(e.opacity));
    animationJsonSetMember(o, "hsv", vec3Json(e.hsv));
    animationJsonSetMember(o, "svgPath", stringValue(e.svgPath));
    animationJsonSetMember(o, "svgTintFromFill", boolValue(e.svgTintFromFill));
    animationJsonSetMember(o, "useInterpolation", boolValue(e.useInterpolation));
    animationJsonSetMember(o, "interpolationFactor", numberValue(e.interpolationFactor));
    animationJsonSetMember(o, "interpolationTarget", targetToJson(e.interpolationTarget));
    animationJsonSetMember(o, "useComposite", boolValue(e.useComposite));
    animationJsonSetMember(o, "composite", compositeToJson(e.composite));
    return o;
}

bool brushEntryFromJson(const geojson::Value& node, BrushEntry& out,
                        std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("brush entry must be an object");
    BrushEntry e;
    const auto getNumber = [&](const char* key, float& dst) {
        const auto* v = animationJsonMember(node, key);
        if (!v) return;
        if (animationJsonIsFiniteNumber(*v)) dst = static_cast<float>(v->number);
    };
    e.sdfType = readInt(node, "sdfType", e.sdfType);
    e.brushMode = readInt(node, "brushMode", e.brushMode);
    e.targetLayer = readInt(node, "targetLayer", e.targetLayer);
    e.materialIndex = readInt(node, "materialIndex", e.materialIndex);
    e.textureMixerId = readInt(node, "textureMixerId", e.textureMixerId);
    e.textureMixerBrush = readInt(node, "textureMixerBrush", e.textureMixerBrush);
    getNumber("textureMixerBlend", e.textureMixerBlend);
    e.scale = readVec3(node, "scale", e.scale);
    e.translate = readVec3(node, "translate", e.translate);
    e.yaw = readNumber(node, "yaw", e.yaw);
    e.pitch = readNumber(node, "pitch", e.pitch);
    e.roll = readNumber(node, "roll", e.roll);
    e.rot = readQuat(node, "rot", e.rot);
    e.snapTranslation = readVec3(node, "snapTranslation", e.snapTranslation);
    e.surfaceNormal = readVec3(node, "surfaceNormal", e.surfaceNormal);
    getNumber("minSize", e.minSize);
    e.useEffect = readBool(node, "useEffect", e.useEffect);
    e.effectType = readInt(node, "effectType", e.effectType);
    getNumber("effectAmplitude", e.effectAmplitude);
    getNumber("effectFrequency", e.effectFrequency);
    getNumber("effectThreshold", e.effectThreshold);
    getNumber("effectCellSize", e.effectCellSize);
    getNumber("effectBrightness", e.effectBrightness);
    getNumber("effectContrast", e.effectContrast);
    e.capsuleA = readVec3(node, "capsuleA", e.capsuleA);
    e.capsuleB = readVec3(node, "capsuleB", e.capsuleB);
    getNumber("capsuleRadius", e.capsuleRadius);
    e.torusRadii = readVec2(node, "torusRadii", e.torusRadii);
    e.taperedCylinderRadii = readVec2(node, "taperedCylinderRadii", e.taperedCylinderRadii);
    e.taperedCapsuleRadii = readVec2(node, "taperedCapsuleRadii", e.taperedCapsuleRadii);
    e.prismSides = readInt(node, "prismSides", e.prismSides);
    getNumber("prismRadius", e.prismRadius);
    getNumber("prismHalfDepth", e.prismHalfDepth);
    e.sweepMode = readBool(node, "sweepMode", e.sweepMode);
    e.previousTranslate = readVec3(node, "previousTranslate", e.previousTranslate);
    e.useSecondarySdf = readBool(node, "useSecondarySdf", e.useSecondarySdf);
    e.secondarySdfType = readInt(node, "secondarySdfType", e.secondarySdfType);
    e.secondarySdfOperation = parseSecondaryOp(readString(node, "secondarySdfOperation", "displace"));
    getNumber("secondarySdfDisplacement", e.secondarySdfDisplacement);
    getNumber("secondarySdfRepeat", e.secondarySdfRepeat);
    getNumber("secondarySdfSegmentTime", e.secondarySdfSegmentTime);
    e.secondarySdfVelocity = readVec3(node, "secondarySdfVelocity", e.secondarySdfVelocity);
    getNumber("secondarySdfIntensity", e.secondarySdfIntensity);
    getNumber("secondarySdfRadius", e.secondarySdfRadius);
    getNumber("secondarySdfHeight", e.secondarySdfHeight);
    getNumber("secondarySdfTopRadius", e.secondarySdfTopRadius);
    getNumber("secondarySdfVariation", e.secondarySdfVariation);
    e.secondarySdfAxis = readVec3(node, "secondarySdfAxis", e.secondarySdfAxis);
    e.secondarySdfAxisMode = readInt(node, "secondarySdfAxisMode", e.secondarySdfAxisMode);
    e.secondarySdfCaps = readBool(node, "secondarySdfCaps", e.secondarySdfCaps);
    e.secondarySdfTargetType = readInt(node, "secondarySdfTargetType", e.secondarySdfTargetType);
    getNumber("secondarySdfBlend", e.secondarySdfBlend);
    getNumber("secondarySdfBlendEasing", e.secondarySdfBlendEasing);
    getNumber("secondarySdfBlendRamp", e.secondarySdfBlendRamp);
    getNumber("secondarySdfBlendRampOffset", e.secondarySdfBlendRampOffset);
    getNumber("secondarySdfBlendRampLength", e.secondarySdfBlendRampLength);
    getNumber("secondarySdfTargetRadius", e.secondarySdfTargetRadius);
    getNumber("secondarySdfTargetHeight", e.secondarySdfTargetHeight);
    getNumber("secondarySdfTargetTopRadius", e.secondarySdfTargetTopRadius);
    e.renderEnabled = readBool(node, "renderEnabled", e.renderEnabled);
    getNumber("opacity", e.opacity);
    e.hsv = readVec3(node, "hsv", e.hsv);
    e.svgPath = readString(node, "svgPath", e.svgPath);
    e.svgTintFromFill = readBool(node, "svgTintFromFill", e.svgTintFromFill);
    e.useInterpolation = readBool(node, "useInterpolation", e.useInterpolation);
    getNumber("interpolationFactor", e.interpolationFactor);
    if (const auto* t = animationJsonMember(node, "interpolationTarget"); t && t->isObject())
        e.interpolationTarget = targetFromJson(*t);
    e.useComposite = readBool(node, "useComposite", e.useComposite);
    std::string compositeError;
    if (const auto* c = animationJsonMember(node, "composite"); c && c->isObject())
        e.composite = compositeFromJson(*c, &compositeError);
    if (!compositeError.empty()) return fail(compositeError);
    if (!finiteVec(e.scale) || !finiteVec(e.translate) || !finiteVec(e.hsv))
        return fail("brush entry contains non-finite transform or colour");
    if (e.sdfType < 0 || e.sdfType > 12) return fail("brush sdfType out of range");
    if (e.brushMode < 0 || e.brushMode > 2) return fail("brush brushMode out of range");
    out = std::move(e);
    return true;
}
