// CPU validation + measured benchmark for persistent octree shared-payload
// deduplication (OctreeNodePayloadPool) and the separate lattice/material
// sharing analysis (OctreeNodePayloadAnalysis).
//
// Build/run: scripts/test_octree_payload_pool.sh
#include <cmath>
#include <cstdio>
#include <cstring>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/Vertex.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/OctreeNodePayload.hpp"
#include "src/geometry/octree/OctreeNodePayloadAnalysis.hpp"
#include "src/geometry/octree/OctreeNodePayloadPool.hpp"
#include "src/geometry/octree/Simplifier.hpp"

namespace {
int checks = 0;
int failures = 0;
void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}
} // namespace

int main() {
    // Direct pool semantics: interning, CoW isolation, canonical keys and
    // release-driven entry reclamation.
    {
        OctreeNodePayloadPool pool;
        OctreeNodePayload a;
        a.brushIndex = 2;
        a.textureType = 1;
        a.data = glm::vec2(0.25f, 0.5f);
        a.hsv = glm::vec3(0.1f, 0.2f, 0.3f);
        for (int i = 0; i < 8; ++i) a.sdf[i] = -0.4f + 0.1f * i;
        const OctreeNodePayload* first = pool.intern(a);
        OctreeNodePayload b = a;
        const OctreeNodePayload* second = pool.intern(b);
        check(first == second, "equal payloads share one pooled entry");
        OctreeNodePayloadPoolStats stats = pool.stats();
        check(stats.internCalls == 2u && stats.uniquePayloads == 1u &&
                  stats.reusableHits == 1u && stats.liveReferences == 2u,
              "pool statistics report reuse and live references");
        pool.release(first);
        stats = pool.stats();
        check(stats.uniquePayloads == 1u && stats.liveReferences == 1u,
              "release keeps entry while another reference lives");
        pool.release(second);
        stats = pool.stats();
        check(stats.uniquePayloads == 0u && stats.liveReferences == 0u,
              "last release reclaims pooled entry");
        OctreeNodePayload p0, m0, n0, nanA, nanB, infP, infN;
        for (int i = 0; i < 8; ++i) {
            p0.sdf[i] = 0.0f; m0.sdf[i] = -0.0f;
            n0.sdf[i] = 0.125f * static_cast<float>(i);
            const uint32_t na = 0x7FC00001u, nb = 0x7F800001u;
            std::memcpy(&nanA.sdf[i], &na, sizeof(uint32_t));
            std::memcpy(&nanB.sdf[i], &nb, sizeof(uint32_t));
            infP.sdf[i] = INFINITY; infN.sdf[i] = -INFINITY;
        }
        check(OctreeNodePayloadPool::payloadEqual(p0, m0),
              "pool hashes/canonicalizes signed zero");
        check(OctreeNodePayloadPool::payloadEqual(nanA, nanB),
              "pool canonicalizes NaN payload patterns");
        check(!OctreeNodePayloadPool::payloadEqual(infP, infN) &&
                  !OctreeNodePayloadPool::payloadEqual(infP, n0) &&
                  OctreeNodePayloadPool::payloadEqual(infP, infP),
              "pool distinguishes infinities and finite values");
    }

    // Realistic repeated geometry: several identical boxes stamped into one
    // octree with the regular shape/material path (same path as editing).
    Octree tree(BoundingCube(glm::vec3(-4.0f), 8.0f), 2.0f);
    const Simplifier simplifier(0.0f);
    const TriplanarMappingPainter painter;
    Octree::OctreeNodeDataHandler update = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler remove = [](const OctreeNodeData&) {};
    for (int i = -1; i <= 1; ++i) {
        const glm::vec3 center(static_cast<float>(i) * 2.0f, 0.0f, 0.0f);
        const glm::vec3 half(0.55f);
        const Transformation model(
            BoundingBox(center - half, center + half), 0.0f, 0.0f, 0.0f);
        const BoxDistanceFunction function(model, 0.0f);
        tree.apply(AddSignedDistanceOperation(), function, SimpleBrush(i + 1),
                   painter, 0.25f, simplifier, update, remove);
    }
    const OctreeNodePayloadPoolStats stats = tree.payloadPoolStats();
    const OctreeNodePayloadAnalysisResult analysis =
        OctreeNodePayloadAnalysis::analyze(tree);
    std::printf("octree payload pool: nodes=%llu uniqueFull=%llu "
                "uniqueSdf=%llu uniqueMaterial=%llu internCalls=%llu hits=%llu "
                "inlineBytes=%llu dedupBytes=%llu poolEntryBytes=%llu "
                "fullSavedBytes=%llu separateSavedBytes=%llu ratio=%.2fx\n",
                static_cast<unsigned long long>(analysis.nodes),
                static_cast<unsigned long long>(analysis.uniqueFullPayloads),
                static_cast<unsigned long long>(analysis.uniqueSdfLattices),
                static_cast<unsigned long long>(analysis.uniqueMaterialStates),
                static_cast<unsigned long long>(stats.internCalls),
                static_cast<unsigned long long>(stats.reusableHits),
                static_cast<unsigned long long>(analysis.inlineNodeBytes),
                static_cast<unsigned long long>(analysis.dedupNodeBytes),
                static_cast<unsigned long long>(analysis.poolEntryBytes),
                static_cast<unsigned long long>(analysis.fullDedupSavedBytes),
                static_cast<unsigned long long>(analysis.separateDedupSavedBytes),
                analysis.fullDedupRatio());
    check(analysis.nodes > 20u, "repeated-shape octree built a nontrivial tree");
    check(stats.reusableHits > 0u &&
              analysis.uniqueFullPayloads < analysis.nodes,
          "repeated octree nodes reuse shared payloads");
    check(analysis.dedupNodeBytes < analysis.inlineNodeBytes &&
              analysis.fullDedupSavedBytes > 0u &&
              analysis.fullDedupRatio() > 1.0,
          "shared payloads reduce octree node memory versus inline baseline");
    check(analysis.uniqueSdfLattices <= analysis.nodes &&
              analysis.uniqueMaterialStates <= analysis.nodes,
          "separate lattice/material analysis reports bounded unique counts");
    check(sizeof(OctreeNode) < 72u,
          "OctreeNode control block is smaller than the inline baseline");
    std::printf("octree_payload_pool_test: %d checks, %d failures\n", checks,
                failures);
    return failures == 0 ? 0 : 1;
}
