#include "src/geometry/sdf/composition/CompositeBrushSerializer.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <string>

namespace {

constexpr std::array<char, 8> kMagic{'C', 'M', 'P', 'S', 'D', 'F', 'B', '2'};
constexpr uint32_t kVersion = 2;
constexpr uint32_t kMaxString = 4096;
constexpr uint32_t kMaxPrimitives = 65536;
constexpr uint32_t kMaxOperations = 65536;
constexpr uint32_t kMaxOperands = 256;

struct Writer {
    std::vector<uint8_t> bytes;

    void put(const void* data, size_t size) {
        const uint8_t* p = static_cast<const uint8_t*>(data);
        bytes.insert(bytes.end(), p, p + size);
    }
    template <typename T> void value(const T& v) { put(&v, sizeof(T)); }
    void string(const std::string& s) {
        const uint32_t size = static_cast<uint32_t>(std::min<size_t>(s.size(), kMaxString));
        value(size);
        put(s.data(), size);
    }
};

struct Reader {
    std::span<const uint8_t> bytes;
    size_t offset = 0;

    bool get(void* data, size_t size) {
        if (size > bytes.size() - offset) return false;
        std::memcpy(data, bytes.data() + offset, size);
        offset += size;
        return true;
    }
    template <typename T> bool value(T& v) { return get(&v, sizeof(T)); }
    bool string(std::string& s) {
        uint32_t size = 0;
        if (!value(size) || size > kMaxString || size > bytes.size() - offset) return false;
        s.assign(reinterpret_cast<const char*>(bytes.data() + offset), size);
        offset += size;
        return true;
    }
};

uint8_t parameterKind(const OperationNode& node) {
    if (std::holds_alternative<BlendParameters>(node.parameters)) return 4;
    if (std::holds_alternative<SmoothOperationParameters>(node.parameters)) return 3;
    if (std::holds_alternative<SubtractionParameters>(node.parameters)) return 2;
    if (std::holds_alternative<IntersectionParameters>(node.parameters)) return 1;
    return 0;
}

} // namespace

std::vector<uint8_t> serializeCompositeBrush(const CompositeBrush& brush) {
    Writer w;
    w.put(kMagic.data(), kMagic.size());
    w.value(kVersion);
    const uint32_t primitiveCount = static_cast<uint32_t>(brush.primitiveCount());
    const uint32_t operationCount = static_cast<uint32_t>(brush.operationCount());
    w.value(primitiveCount);
    w.value(operationCount);
    const BrushOperand root = brush.root();
    w.value(static_cast<uint8_t>(brush.hasRoot() ? 1 : 0));
    w.value(static_cast<uint8_t>(root.isOperation ? 1 : 0));
    w.value(root.index);

    for (const CompositePrimitive& p : brush.primitives()) {
        w.value(p.sdfType);
        w.value(p.materialIndex);
        w.value(p.scale);
        w.value(p.translate);
        w.value(p.rot);
        w.value(p.minSize);
        w.value(static_cast<uint8_t>(p.useEffect ? 1 : 0));
        w.value(p.effectType);
        w.value(p.effectAmplitude);
        w.value(p.effectFrequency);
        w.value(p.effectThreshold);
        w.value(p.effectCellSize);
        w.value(p.effectBrightness);
        w.value(p.effectContrast);
        w.value(p.capsuleA);
        w.value(p.capsuleB);
        w.value(p.capsuleRadius);
        w.value(p.torusRadii);
        w.value(p.taperedCylinderRadii);
        w.value(p.taperedCapsuleRadii);
        w.value(static_cast<uint8_t>(p.sweepMode ? 1 : 0));
        w.value(p.previousTranslate);
        w.value(p.hsv);
        w.string(p.svgPath);
        w.value(static_cast<uint8_t>(p.svgTintFromFill ? 1 : 0));
        w.value(p.prismSides);
        w.value(p.prismRadius);
        w.value(p.prismHalfDepth);
    }

    for (const OperationNode& node : brush.operations()) {
        w.value(static_cast<uint32_t>(node.type));
        w.value(parameterKind(node));
        float k = 0.0f;
        if (const auto* smooth = std::get_if<SmoothOperationParameters>(&node.parameters))
            k = smooth->k;
        if (const auto* blend = std::get_if<BlendParameters>(&node.parameters))
            k = blend->factor;
        w.value(k);
        w.value(static_cast<uint32_t>(node.operands.size()));
        for (const BrushOperand& operand : node.operands) {
            w.value(static_cast<uint8_t>(operand.isOperation ? 1 : 0));
            w.value(operand.index);
        }
    }
    return w.bytes;
}

bool deserializeCompositeBrush(std::span<const uint8_t> data, CompositeBrush& out) {
    Reader r{data, 0};
    std::array<char, 8> magic{};
    uint32_t version = 0, primitiveCount = 0, operationCount = 0;
    uint8_t hasRoot = 0, rootIsOperation = 0;
    uint32_t rootIndex = 0;
    if (!r.get(magic.data(), magic.size()) || magic != kMagic) return false;
    if (!r.value(version) || version != kVersion) return false;
    if (!r.value(primitiveCount) || !r.value(operationCount)) return false;
    if (!r.value(hasRoot) || !r.value(rootIsOperation) || !r.value(rootIndex)) return false;
    if (primitiveCount > kMaxPrimitives || operationCount > kMaxOperations) return false;

    CompositeBrush result;
    std::vector<CompositePrimitive> primitives;
    primitives.reserve(primitiveCount);
    for (uint32_t i = 0; i < primitiveCount; ++i) {
        CompositePrimitive p;
        uint8_t boolValue = 0;
        if (!r.value(p.sdfType) || !r.value(p.materialIndex) ||
            !r.value(p.scale) || !r.value(p.translate) || !r.value(p.rot) ||
            !r.value(p.minSize) || !r.value(boolValue))
            return false;
        p.useEffect = boolValue != 0;
        if (!r.value(p.effectType) || !r.value(p.effectAmplitude) ||
            !r.value(p.effectFrequency) || !r.value(p.effectThreshold) ||
            !r.value(p.effectCellSize) || !r.value(p.effectBrightness) ||
            !r.value(p.effectContrast) || !r.value(p.capsuleA) ||
            !r.value(p.capsuleB) || !r.value(p.capsuleRadius) ||
            !r.value(p.torusRadii) || !r.value(p.taperedCylinderRadii) ||
            !r.value(p.taperedCapsuleRadii) || !r.value(boolValue))
            return false;
        p.sweepMode = boolValue != 0;
        if (!r.value(p.previousTranslate) || !r.value(p.hsv) ||
            !r.string(p.svgPath) || !r.value(boolValue))
            return false;
        p.svgTintFromFill = boolValue != 0;
        if (!r.value(p.prismSides) || !r.value(p.prismRadius) ||
            !r.value(p.prismHalfDepth))
            return false;
        primitives.push_back(std::move(p));
    }

    struct SerializedNode {
        uint32_t type = 0;
        uint8_t parameterKind = 0;
        float k = 0.0f;
        std::vector<BrushOperand> operands;
    };
    std::vector<SerializedNode> nodes;
    nodes.reserve(operationCount);
    for (uint32_t i = 0; i < operationCount; ++i) {
        SerializedNode node;
        uint32_t operandCount = 0;
        if (!r.value(node.type) || !r.value(node.parameterKind) || !r.value(node.k) ||
            !r.value(operandCount) || operandCount > kMaxOperands)
            return false;
        node.operands.reserve(operandCount);
        for (uint32_t j = 0; j < operandCount; ++j) {
            uint8_t isOperation = 0;
            uint32_t index = 0;
            if (!r.value(isOperation) || !r.value(index)) return false;
            node.operands.push_back({index, isOperation != 0});
        }
        nodes.push_back(std::move(node));
    }
    if (r.offset != data.size()) return false; // trailing data: reject malformed input

    for (const CompositePrimitive& p : primitives) result.addPrimitive(p);
    for (const SerializedNode& node : nodes) {
        if (node.type > static_cast<uint32_t>(CompositeOperationType::Blend))
            return false;
        OperationNode::Parameters parameters;
        switch (node.parameterKind) {
            case 0: parameters = UnionParameters{}; break;
            case 1: parameters = IntersectionParameters{}; break;
            case 2: parameters = SubtractionParameters{}; break;
            case 3: parameters = SmoothOperationParameters{node.k}; break;
            case 4: parameters = BlendParameters{node.k}; break;
            default: return false;
        }
        result.addOperation(static_cast<CompositeOperationType>(node.type),
                            node.operands, parameters);
    }
    if (hasRoot != 0) {
        const BrushOperand root{rootIndex, rootIsOperation != 0};
        if (!root.isOperation ? rootIndex >= primitiveCount : rootIndex >= operationCount)
            return false;
        result.setRoot(root);
    }
    out = std::move(result);
    return true;
}
