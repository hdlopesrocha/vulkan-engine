// CPU unit tests for the unified procedural surface runtime support:
// Graph compiler optimization/validation, storage planning, mapping-space
// serialization and reference queries. Vulkan-free.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>

#include "src/geometry/materials/SurfaceEffectGpuPack.hpp"
#include "src/geometry/materials/SurfaceEffectLayer.hpp"
#include "src/geometry/materials/SurfaceEffectStoragePlan.hpp"
#include "src/geometry/materials/SurfaceEffectStore.hpp"
#include "src/geometry/procedural/ProceduralSdfGraph.hpp"
#include "src/geometry/procedural/ProceduralSdfGraphCompiler.hpp"
#include "src/geometry/procedural/ProceduralSdfGraphValidation.hpp"
#include "src/geometry/procedural/gpu_types/ProceduralSdfGraphGpu.hpp"

namespace {
int g_checks = 0;
int g_failures = 0;
void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_failures; std::fprintf(stderr, "FAIL: %s\n", what); }
}
}

int main() {
    using Op = ProceduralSdfNodeOp;
    ProceduralSdfGraph graph;
    const uint32_t prim = addProceduralSdfGraphNode(graph, Op::RoundBox, 0u);
    const uint32_t noise = addProceduralSdfGraphNode(graph, Op::NoiseFbm, 0u, prim);
    addProceduralSdfGraphNode(graph, Op::Pebble, 1u);
    const uint32_t csg = addProceduralSdfGraphNode(
        graph, Op::CsgMaterialUnion, 0u, noise, prim);
    graph.outputNode = csg;
    ProceduralSdfGraphValidation v;
    check(validateProceduralSdfGraph(graph, &v), "source graph validates");
    ProceduralSdfGraphGpu compiled;
    ProceduralSdfGraphCompileStats stats;
    std::string error;
    check(compileProceduralSdfGraphProgram(graph, 7u, compiled, &stats, &error),
          "compiler accepts valid graph");
    check(stats.valid && stats.inputNodes == 4u && stats.removedNodes == 1u &&
          stats.compiledNodes == 3u && compiled.header.x == 3u,
          "compiler removes dead node and compacts program");
    check(compiled.header.y == 7u && compiled.header.w == 2u &&
          compiled.nodes[2].code.x == static_cast<uint32_t>(Op::CsgMaterialUnion) &&
          compiled.nodes[2].code.z == 1u && compiled.nodes[2].code.w == 0u,
          "compiler remaps operands and output deterministically");

    ProceduralSdfGraphGpu compiled2;
    check(compileProceduralSdfGraphProgram(graph, 7u, compiled2, nullptr, &error) &&
          std::memcmp(&compiled, &compiled2, sizeof(compiled)) == 0,
          "compiler is deterministic");

    ProceduralSdfGraph disabled = graph;
    disabled.nodes[noise].enabled = false;
    check(!compileProceduralSdfGraphProgram(disabled, 7u, compiled, &stats, &error),
          "compiler rejects disabled dependency feeding output");
    ProceduralSdfGraph bad = graph;
    bad.outputNode = 99u;
    check(!compileProceduralSdfGraphProgram(bad, 7u, compiled, &stats, &error),
          "compiler rejects invalid output index");

    // Mapping spaces serialize and pack into the two-bit space field.
    SurfaceEffectLayer layer;
    layer.type = SurfaceEffectType::Cracks;
    layer.mode = SurfaceEffectMode::Geometric;
    layer.maskType = SurfaceEffectMaskType::Fracture;
    layer.space = SurfaceEffectSpace::Object;
    layer.clamp();
    check(layer.validate(&error), "object-space geometric layer validates");
    SurfaceEffectLayerGpu gpuLayer;
    check(SurfaceEffectGpuPack::packLayer(layer, gpuLayer, &error) &&
          (((gpuLayer.info.w >> 16u) & 3u) == static_cast<uint32_t>(SurfaceEffectSpace::Object)),
          "object space packs into two-bit layer field");
    check(std::string(surfaceEffectSpaceName(SurfaceEffectSpace::Object)) == "object" &&
          surfaceEffectSpaceFromName("local") == SurfaceEffectSpace::Object &&
          surfaceEffectSpaceFromName("triplanar") == SurfaceEffectSpace::Triplanar,
          "mapping space name parsing covers object/triplanar aliases");

    // Graph masks and geometric Graph layers validate; smooth CSG accepts them.
    SurfaceEffectLayer graphGeo;
    graphGeo.type = SurfaceEffectType::Graph;
    graphGeo.mode = SurfaceEffectMode::Geometric;
    graphGeo.graphIndex = 3;
    graphGeo.maskType = SurfaceEffectMaskType::Graph;
    graphGeo.maskGraphIndex = 2;
    graphGeo.geometryOperation = SurfaceEffectGeometryOperation::SmoothUnion;
    graphGeo.depth = 0.02f;
    graphGeo.maxBound = 0.03f;
    graphGeo.clamp();
    check(graphGeo.validate(&error), "Graph-driven geometric layer validates");
    SurfaceEffectStack stack;
    stack.addLayer(SurfaceEffectType::Graph).mode = SurfaceEffectMode::Visual;
    SurfaceEffectStore store;
    store.resize(2);
    store.stack(0) = stack;
    check(store.hasGraphLayer(), "store detects active Graph layer");
    check(SurfaceEffectStoragePlan::kLayerPageSize == 1024u &&
          SurfaceEffectStoragePlan::kStackPageSize == 256u,
          "storage page sizes are explicit");

    std::printf("surface_runtime_test: %d checks, %d failures\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
