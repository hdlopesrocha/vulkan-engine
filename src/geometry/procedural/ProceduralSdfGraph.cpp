#include "src/geometry/procedural/ProceduralSdfGraph.hpp"

#include <algorithm>
#include <cstring>

#include "src/geometry/procedural/ProceduralSdfGraphValidation.hpp"

namespace {

void setDefaults(ProceduralSdfGraphNode& n, ProceduralSdfNodeOp op) {
    n.op = op;
    n.paramsA[0] = n.paramsA[1] = n.paramsA[2] = n.paramsA[3] = 0.0f;
    n.paramsB[0] = n.paramsB[1] = n.paramsB[2] = n.paramsB[3] = 0.0f;
    n.inputA = kProceduralSdfNoInput;
    n.inputB = kProceduralSdfNoInput;
    n.material = 0u;
    n.scaleLevel = 1u;
    n.seed = 0u;
    n.enabled = true;
    switch (op) {
        case ProceduralSdfNodeOp::Transform:
            n.paramsA[3] = 1.0f;
            break;
        case ProceduralSdfNodeOp::Repeat:
        case ProceduralSdfNodeOp::Instance:
            n.paramsA[0] = 4.0f;
            n.paramsA[1] = 4.0f;
            n.paramsA[2] = 4.0f;
            n.paramsA[3] = 0.35f;
            n.paramsB[1] = 0.0f;
            break;
        case ProceduralSdfNodeOp::Sphere:
            n.paramsA[0] = 0.32f;
            break;
        case ProceduralSdfNodeOp::RoundBox:
        case ProceduralSdfNodeOp::Box:
        case ProceduralSdfNodeOp::Brick:
        case ProceduralSdfNodeOp::Plank:
            n.paramsA[0] = 0.40f;
            n.paramsA[1] = 0.30f;
            n.paramsA[2] = 0.40f;
            n.paramsA[3] = op == ProceduralSdfNodeOp::Plank ? 0.04f : 0.06f;
            break;
        case ProceduralSdfNodeOp::Ellipsoid:
        case ProceduralSdfNodeOp::Pebble:
        case ProceduralSdfNodeOp::Leaf:
            n.paramsA[0] = 0.36f;
            n.paramsA[1] = 0.26f;
            n.paramsA[2] = 0.36f;
            n.paramsA[3] = op == ProceduralSdfNodeOp::Pebble ? 0.45f : 0.0f;
            break;
        case ProceduralSdfNodeOp::Capsule:
            n.paramsA[0] = 0.08f;
            n.paramsA[1] = 0.36f;
            n.paramsA[2] = 0.08f;
            n.paramsA[3] = 0.08f;
            break;
        case ProceduralSdfNodeOp::Cylinder:
            n.paramsA[0] = 0.28f;
            n.paramsA[1] = 0.34f;
            n.paramsA[2] = 0.0f;
            n.paramsA[3] = 0.0f;
            break;
        case ProceduralSdfNodeOp::Cone:
            n.paramsA[0] = 0.26f;
            n.paramsA[1] = 0.34f;
            n.paramsA[2] = 0.12f;
            n.paramsA[3] = 0.0f;
            break;
        case ProceduralSdfNodeOp::Torus:
            n.paramsA[0] = 0.30f;
            n.paramsA[1] = 0.10f;
            n.paramsA[2] = 0.0f;
            n.paramsA[3] = 0.0f;
            break;
        case ProceduralSdfNodeOp::HexPrism:
            n.paramsA[0] = 0.32f;
            n.paramsA[1] = 0.28f;
            n.paramsA[2] = 0.0f;
            n.paramsA[3] = 0.0f;
            break;
        case ProceduralSdfNodeOp::Crystal:
            n.paramsA[0] = 0.24f;
            n.paramsA[1] = 0.42f;
            n.paramsA[2] = 6.0f;
            n.paramsA[3] = 0.22f;
            break;
        case ProceduralSdfNodeOp::Blade:
            n.paramsA[0] = 0.06f;
            n.paramsA[1] = 0.46f;
            n.paramsA[2] = 0.05f;
            n.paramsA[3] = 0.30f;
            n.paramsB[0] = 0.25f;
            n.paramsB[1] = 0.10f;
            break;
        case ProceduralSdfNodeOp::FracturedSolid:
            n.paramsA[0] = 0.42f;
            n.paramsA[1] = 0.36f;
            n.paramsA[2] = 0.42f;
            n.paramsA[3] = 0.22f;
            break;
        case ProceduralSdfNodeOp::NoisePerlin:
        case ProceduralSdfNodeOp::NoiseFbm:
        case ProceduralSdfNodeOp::NoiseRidged:
        case ProceduralSdfNodeOp::NoiseTurbulence:
        case ProceduralSdfNodeOp::NoiseWorley:
        case ProceduralSdfNodeOp::NoiseVoronoi:
        case ProceduralSdfNodeOp::NoiseDirectional:
        case ProceduralSdfNodeOp::NoiseAnisotropic:
        case ProceduralSdfNodeOp::NoiseWave:
            n.paramsA[0] = 4.0f;
            n.paramsA[1] = 4.0f;
            n.paramsA[2] = 4.0f;
            n.paramsA[3] = 0.10f;
            n.paramsB[0] = 3.0f;
            n.paramsB[1] = 0.55f;
            n.paramsB[2] = 0.0f;
            break;
        case ProceduralSdfNodeOp::CsgUnion:
        case ProceduralSdfNodeOp::CsgSmoothUnion:
        case ProceduralSdfNodeOp::CsgIntersection:
        case ProceduralSdfNodeOp::CsgSmoothIntersection:
        case ProceduralSdfNodeOp::CsgSubtraction:
        case ProceduralSdfNodeOp::CsgSmoothSubtraction:
        case ProceduralSdfNodeOp::CsgMaterialUnion:
            n.paramsA[0] = 0.04f;
            break;
        default:
            // Displacement, realism and material ops share the same
            // strength/scale/width/seed parameter convention.
            n.paramsA[0] = 0.35f;
            n.paramsA[1] = 5.0f;
            n.paramsA[2] = 0.25f;
            n.paramsA[3] = 0.0f;
            n.paramsB[0] = 0.0f;
            n.paramsB[1] = 0.55f;
            n.paramsB[2] = 0.0f;
            n.paramsB[3] = 0.5f;
            break;
    }
}

void remapAfterErase(std::vector<ProceduralSdfGraphNode>& nodes,
                     uint32_t removed, uint32_t newCount) {
    for (uint32_t i = 0; i < newCount; ++i) {
        for (uint32_t* in : {&nodes[i].inputA, &nodes[i].inputB}) {
            if (*in == removed) *in = kProceduralSdfNoInput;
            else if (*in != kProceduralSdfNoInput && *in > removed) --(*in);
        }
    }
}

}  // namespace

ProceduralSdfGraphNode makeProceduralSdfGraphNode(ProceduralSdfNodeOp op,
                                                  uint32_t material) {
    ProceduralSdfGraphNode n;
    setDefaults(n, op);
    n.material = std::min(material, kProceduralSdfGraphMaxMaterials - 1u);
    return n;
}

uint32_t addProceduralSdfGraphNode(ProceduralSdfGraph& graph,
                                   ProceduralSdfNodeOp op,
                                   uint32_t material, uint32_t inputA,
                                   uint32_t inputB) {
    if (graph.nodes.size() >= kProceduralSdfGraphMaxNodes)
        return kProceduralSdfNoInput;
    ProceduralSdfGraphNode n = makeProceduralSdfGraphNode(op, material);
    n.inputA = inputA;
    n.inputB = inputB;
    n.seed = static_cast<uint32_t>(graph.nodes.size() * 131u + 17u);
    graph.nodes.push_back(n);
    const uint32_t index = static_cast<uint32_t>(graph.nodes.size() - 1u);
    if (graph.outputNode == kProceduralSdfNoInput) graph.outputNode = index;
    return index;
}

bool removeProceduralSdfGraphNode(ProceduralSdfGraph& graph, uint32_t index) {
    if (index >= graph.nodes.size() || graph.nodes.size() <= 1u) return false;
    graph.nodes.erase(graph.nodes.begin() + static_cast<std::ptrdiff_t>(index));
    const uint32_t count = static_cast<uint32_t>(graph.nodes.size());
    remapAfterErase(graph.nodes, index, count);
    if (graph.outputNode == index || graph.outputNode >= count ||
        graph.outputNode == kProceduralSdfNoInput) {
        graph.outputNode = count > 0 ? count - 1u : kProceduralSdfNoInput;
    } else if (graph.outputNode > index) {
        --graph.outputNode;
    }
    return true;
}

bool moveProceduralSdfGraphNode(ProceduralSdfGraph& graph, uint32_t index,
                                int delta) {
    if (index >= graph.nodes.size()) return false;
    const int target = static_cast<int>(index) + delta;
    if (target < 0 || target >= static_cast<int>(graph.nodes.size())) return false;
    const uint32_t to = static_cast<uint32_t>(target);
    if (to == index) return false;
    // Remap references so moving a node keeps its semantic links, but enforce
    // the acyclic earlier-input invariant by refusing moves across inputs.
    auto mapIndex = [&](uint32_t v) -> uint32_t {
        if (v == kProceduralSdfNoInput) return v;
        if (v == index) return to;
        if (delta > 0) {
            if (v > index && v <= to) return v - 1u;
        } else {
            if (v >= to && v < index) return v + 1u;
        }
        return v;
    };
    // Moving earlier/later can make an input reference point forward; reject
    // that move instead of silently changing evaluation order semantics.
    for (uint32_t i = 0; i < graph.nodes.size(); ++i) {
        if (i == index) continue;
        const uint32_t moved = mapIndex(i);
        for (uint32_t in : {graph.nodes[i].inputA, graph.nodes[i].inputB}) {
            if (in == kProceduralSdfNoInput) continue;
            const uint32_t movedIn = mapIndex(in);
            if (movedIn >= moved) return false;
        }
    }
    for (uint32_t in : {graph.nodes[index].inputA, graph.nodes[index].inputB}) {
        if (in == kProceduralSdfNoInput) continue;
        const uint32_t movedIn = mapIndex(in);
        if (movedIn >= to) return false;
    }
    ProceduralSdfGraphNode moved = graph.nodes[index];
    graph.nodes.erase(graph.nodes.begin() + static_cast<std::ptrdiff_t>(index));
    graph.nodes.insert(graph.nodes.begin() + static_cast<std::ptrdiff_t>(to),
                       moved);
    for (ProceduralSdfGraphNode& n : graph.nodes) {
        n.inputA = mapIndex(n.inputA);
        n.inputB = mapIndex(n.inputB);
    }
    graph.outputNode = mapIndex(graph.outputNode);
    return true;
}

void resetProceduralSdfGraph(ProceduralSdfGraph& graph) {
    graph = ProceduralSdfGraph{};
}

uint64_t proceduralSdfGraphHash(const ProceduralSdfGraph& graph) {
    // FNV-1a over canonical textual values (not raw padding bytes) so hashes
    // are stable across compilers and endian-independent.
    uint64_t h = 1469598103934665603ull;
    auto mixByte = [&h](uint8_t b) {
        h ^= b;
        h *= 1099511628211ull;
    };
    auto mixU32 = [&mixByte](uint32_t v) {
        for (int i = 0; i < 4; ++i) mixByte(static_cast<uint8_t>(v >> (8 * i)));
    };
    auto mixFloat = [&mixU32](float f) {
        uint32_t bits = 0u;
        std::memcpy(&bits, &f, sizeof(bits));
        mixU32(bits);
    };
    mixU32(graph.version);
    mixU32(graph.flags);
    mixU32(graph.outputNode);
    mixFloat(graph.macroScale);
    mixFloat(graph.mediumScale);
    mixFloat(graph.microScale);
    for (const ProceduralSdfGraphMaterial& m : graph.materials) {
        mixFloat(m.albedo.x); mixFloat(m.albedo.y); mixFloat(m.albedo.z);
        mixFloat(m.roughness); mixFloat(m.metallic); mixFloat(m.wetness);
        mixFloat(m.reliefScale); mixFloat(m.aoStrength); mixU32(m.role);
    }
    mixU32(static_cast<uint32_t>(graph.nodes.size()));
    for (const ProceduralSdfGraphNode& n : graph.nodes) {
        mixU32(static_cast<uint32_t>(n.op));
        mixU32(n.inputA);
        mixU32(n.inputB);
        mixU32(n.material);
        mixU32(n.scaleLevel);
        mixU32(n.seed);
        mixU32(n.enabled ? 1u : 0u);
        for (float f : n.paramsA) mixFloat(f);
        for (float f : n.paramsB) mixFloat(f);
    }
    return h;
}
