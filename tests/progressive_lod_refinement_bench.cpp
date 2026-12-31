// CPU-only benchmark for Phase 6B Task D progressive LOD refinement.
// Deterministic model fixtures small/medium/large plus actual octree fixture
// capture, baseline full-table, progressive table, normalized parity and
// repeated refinement chain. No Vulkan/GPU/renderer/window dependencies.
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/progressive/NodeSetDelta.hpp"
#include "src/geometry/octree/raymarch/progressive/ParentFallbackPolicy.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveChildGroup.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNode.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeRecord.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveNodeSet.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveOctreeCapture.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRepresentationController.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveTableBuilder.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveTableParity.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"
#include "tests/progressive_lod_test_support.hpp"

namespace {

using Clock = std::chrono::steady_clock;
volatile std::uint64_t gSink = 0u;

struct TimingStats {
    double medianSec = 0.0;
    double p95Sec = 0.0;
};

template <typename Fn>
TimingStats measureStats(int reps, Fn&& fn) {
    fn();
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(reps));
    for (int rep = 0; rep < reps; ++rep) {
        const auto start = Clock::now();
        fn();
        const auto end = Clock::now();
        samples.push_back(
            std::chrono::duration<double>(end - start).count());
    }
    std::sort(samples.begin(), samples.end());
    TimingStats stats;
    stats.medianSec = samples[samples.size() / 2u];
    const std::size_t index = std::min(
        samples.size() - 1u,
        static_cast<std::size_t>(std::ceil(0.95 * samples.size())) - 1u);
    stats.p95Sec = samples[index];
    return stats;
}

template <typename SetupFn, typename TimedFn>
TimingStats measureWithSetupStats(int reps, SetupFn&& setup,
                                  TimedFn&& timed) {
    {
        auto state = setup();
        timed(state);
    }
    std::vector<double> samples;
    samples.reserve(static_cast<std::size_t>(reps));
    for (int rep = 0; rep < reps; ++rep) {
        auto state = setup();
        const auto start = Clock::now();
        timed(state);
        const auto end = Clock::now();
        samples.push_back(
            std::chrono::duration<double>(end - start).count());
    }
    std::sort(samples.begin(), samples.end());
    TimingStats stats;
    stats.medianSec = samples[samples.size() / 2u];
    const std::size_t index = std::min(
        samples.size() - 1u,
        static_cast<std::size_t>(std::ceil(0.95 * samples.size())) - 1u);
    stats.p95Sec = samples[index];
    return stats;
}

using namespace progressive_test_support;

ProgressiveNodeRecord benchRecord(const WorkIdentity& identity,
                                  const BoundingCube& cube, int salt,
                                  bool sourceLeaf) {
    (void)identity;
    ProgressiveNodeRecord record;
    record.cubeMin = cube.getMin();
    record.cubeSize = cube.getLengthX();
    record.sdf = surfaceSdf(static_cast<float>(salt));
    record.brushIndex = 3 + salt % 19;
    record.textureType = salt % 7;
    record.hsv = glm::vec3(0.05f * static_cast<float>(salt % 9), 0.5f, 0.25f);
    record.uvData = glm::vec2(1.0f + 0.1f * static_cast<float>(salt % 5),
                              2.0f + 0.25f * static_cast<float>(salt % 3));
    record.lod = static_cast<std::uint8_t>(1u + salt % 6);
    record.chunkLod = static_cast<std::uint8_t>(salt % 4);
    record.inverseLipschitz = 0.125f * static_cast<float>(salt % 3);
    record.payloadDerived = false;
    record.sourceChunk = (salt % 4) == 0;
    record.sourceLeaf = sourceLeaf;
    record.sourceType = SpaceType::Surface;
    return record;
}

struct ModelFixture {
    ProgressiveNodeSet base;
    ProgressiveNodeSet candidate;
    NodeSetDelta delta;
    WorkIdentity target;
    ProgressiveChildGroup targetGroup;
    std::vector<ProgressiveNode> targetRecords;
};

ModelFixture makeModelFixture(int depth, const ProgressiveSourceIdentity& source) {
    ModelFixture fixture;
    const WorkIdentity rootId =
        identityForPath({}, 0u);
    const BoundingCube rootCube(glm::vec3(0.0f), 64.0f);
    std::vector<ProgressiveLayerRoot> roots = {
        ProgressiveLayerRoot{rootId, 0, 0u}};
    std::vector<ProgressiveNode> nodes;
    std::vector<ProgressiveChildGroup> groups;

    struct Pending {
        WorkIdentity identity;
        BoundingCube cube;
        int level;
        int salt;
    };
    std::vector<Pending> queue;
    nodes.push_back(ProgressiveNode{
        rootId, benchRecord(rootId, rootCube, 0, false)});
    queue.push_back(Pending{rootId, rootCube, 0, 0});
    for (std::size_t cursor = 0; cursor < queue.size(); ++cursor) {
        const Pending parent = queue[cursor];
        if (parent.level >= depth) continue;
        ProgressiveChildGroup group;
        group.parent = parent.identity;
        group.expanded = true;
        const std::array<WorkIdentity, 8> ids =
            childIdentitiesFor(parent.identity);
        for (int slot = 0; slot < 8; ++slot) {
            const WorkIdentity childId = ids[static_cast<std::size_t>(slot)];
            const BoundingCube childCube = parent.cube.getChild(slot);
            const bool isBottom = parent.level + 1 >= depth;
            const int childSalt = parent.salt * 8 + slot + 1;
            const bool leafFlag = isBottom ? false : false;
            group.slotReadiness[static_cast<std::size_t>(slot)] =
                RefinementReadiness::ExactSurface;
            group.slotChild[static_cast<std::size_t>(slot)] = childId;
            nodes.push_back(ProgressiveNode{
                childId, benchRecord(childId, childCube, childSalt,
                                     leafFlag)});
            queue.push_back(Pending{childId, childCube, parent.level + 1,
                                    childSalt});
        }
        // Only internal nodes get groups; bottom nodes stay unexpanded.
        groups.push_back(group);
    }
    // Remove groups for bottom-level nodes produced? The loop only creates a
    // group when level < depth, so bottom nodes have no group.
    ProgressiveStatus status = ProgressiveNodeSet::create(
        source, roots, nodes, groups, fixture.base);
    if (status != ProgressiveStatus::Ok) {
        std::fprintf(stderr, "model fixture create failed: %s\n",
                     progressiveStatusName(status));
        std::exit(1);
    }
    // Choose the first bottom-level node as expansion target.
    const ProgressiveNode* targetNode = nullptr;
    for (const ProgressiveNode& node : fixture.base.nodes()) {
        if (node.record.sourceLeaf) continue;
        if (fixture.base.findChildGroup(node.identity) == nullptr) {
            targetNode = &node;
            break;
        }
    }
    if (!targetNode) {
        std::fprintf(stderr, "no target parent in model fixture\n");
        std::exit(1);
    }
    fixture.target = targetNode->identity;
    fixture.targetGroup.parent = fixture.target;
    fixture.targetGroup.expanded = true;
    const BoundingCube parentCube(targetNode->record.cubeMin,
                                  targetNode->record.cubeSize);
    const std::array<WorkIdentity, 8> childIds =
        childIdentitiesFor(fixture.target);
    for (int slot = 0; slot < 8; ++slot) {
        const WorkIdentity childId = childIds[static_cast<std::size_t>(slot)];
        const BoundingCube childCube = parentCube.getChild(slot);
        fixture.targetGroup.slotReadiness[static_cast<std::size_t>(slot)] =
            RefinementReadiness::ExactSurface;
        fixture.targetGroup.slotChild[static_cast<std::size_t>(slot)] =
            childId;
        fixture.targetRecords.push_back(ProgressiveNode{
            childId, benchRecord(childId, childCube, 100 + slot, true)});
    }
    status = ProgressiveNodeSet::expandParentChildren(
        fixture.base, fixture.target, fixture.targetGroup,
        fixture.targetRecords, fixture.candidate);
    if (status != ProgressiveStatus::Ok) {
        std::fprintf(stderr, "model fixture expand failed: %s\n",
                     progressiveStatusName(status));
        std::exit(1);
    }
    status = NodeSetDelta::create(fixture.base, fixture.candidate,
                                  fixture.target, fixture.delta);
    if (status != ProgressiveStatus::Ok) {
        std::fprintf(stderr, "model fixture delta failed: %s\n",
                     progressiveStatusName(status));
        std::exit(1);
    }
    return fixture;
}

struct SizeMetrics {
    int depth = 0;
    std::size_t baseNodes = 0;
    std::size_t candidateNodes = 0;
    TimingStats directChildValidation;
    TimingStats deltaConstruction;
    TimingStats deltaValidation;
    TimingStats commitTransition;
    TimingStats progressiveTableBuild;
    TimingStats normalizedParityCompare;
    TimingStats canonicalCreateCopyHash;
    TimingStats verifyVersionHash;
    std::size_t nodeSetStructuralBytes = 0;
    std::size_t nodeSetBytesPerNode = 0;
    std::size_t deltaStructuralBytes = 0;
    std::size_t nodeSizeBytes = 0;
    std::size_t groupSizeBytes = 0;
    std::size_t deltaSizeBytes = 0;
};

SizeMetrics benchmarkModelDepth(int depth, int reps,
                                const ProgressiveSourceIdentity& source) {
    const ModelFixture fixture = makeModelFixture(depth, source);
    SizeMetrics metrics;
    metrics.depth = depth;
    metrics.baseNodes = fixture.base.nodeCount();
    metrics.candidateNodes = fixture.candidate.nodeCount();
    metrics.nodeSizeBytes = sizeof(ProgressiveNode);
    metrics.groupSizeBytes = sizeof(ProgressiveChildGroup);
    metrics.deltaSizeBytes = sizeof(NodeSetDelta);

    metrics.directChildValidation = measureStats(reps, [&]() {
        ProgressiveNodeSet out;
        const ProgressiveStatus status =
            ProgressiveNodeSet::expandParentChildren(
                fixture.base, fixture.target, fixture.targetGroup,
                fixture.targetRecords, out);
        gSink ^= static_cast<std::uint64_t>(status) ^ out.nodeCount();
    });

    metrics.deltaConstruction = measureStats(reps, [&]() {
        NodeSetDelta delta;
        const ProgressiveStatus status = NodeSetDelta::create(
            fixture.base, fixture.candidate, fixture.target, delta);
        gSink ^= static_cast<std::uint64_t>(status) ^
                 delta.changedNodes().size();
    });

    metrics.deltaValidation = measureStats(reps, [&]() {
        const ProgressiveStatus status = fixture.delta.validateAgainst(
            fixture.base, &fixture.candidate);
        gSink ^= static_cast<std::uint64_t>(status);
    });

    metrics.commitTransition = measureWithSetupStats(
        reps,
        [&]() {
            auto controller = std::make_unique<
                ProgressiveRepresentationController>(fixture.base, source);
            const ProgressiveStatus stage = controller->stageRefinement(
                fixture.target, fixture.targetGroup,
                fixture.targetRecords, source);
            const ProgressiveStatus eligible =
                controller->evaluateEligibility(source);
            if (stage != ProgressiveStatus::Ok ||
                eligible != ProgressiveStatus::Ok) {
                std::fprintf(stderr, "commit benchmark setup failed\n");
                std::exit(1);
            }
            return controller;
        },
        [&](auto& controller) {
            const ProgressiveStatus status = controller->commit(source);
            gSink ^= static_cast<std::uint64_t>(status) ^
                     controller->current().nodeCount();
        });

    OctreeRaymarchTable candidateTable;
    if (ProgressiveTableBuilder::build(
            fixture.candidate, fixture.candidate.nodeCount(), 1u,
            candidateTable) != ProgressiveStatus::Ok) {
        std::fprintf(stderr, "candidate table setup failed\n");
        std::exit(1);
    }
    metrics.progressiveTableBuild = measureStats(reps, [&]() {
        OctreeRaymarchTable table;
        const ProgressiveStatus status = ProgressiveTableBuilder::build(
            fixture.candidate, fixture.candidate.nodeCount(), 1u, table);
        gSink ^= static_cast<std::uint64_t>(status) ^ table.nodes.size();
    });
    metrics.normalizedParityCompare = measureStats(reps, [&]() {
        const ProgressiveTableParityResult result =
            ProgressiveTableParity::compare(candidateTable, candidateTable);
        gSink ^= result.equal ? 1u : 0u;
    });
    metrics.canonicalCreateCopyHash = measureStats(reps, [&]() {
        ProgressiveNodeSet out;
        const ProgressiveStatus status = ProgressiveNodeSet::create(
            fixture.candidate.sourceIdentity(), fixture.candidate.roots(),
            fixture.candidate.nodes(), fixture.candidate.childGroups(), out);
        gSink ^= static_cast<std::uint64_t>(status) ^ out.nodeCount();
    });
    metrics.verifyVersionHash = measureStats(reps, [&]() {
        const bool ok = fixture.candidate.verifyVersion();
        gSink ^= ok ? 1u : 0u;
    });

    metrics.nodeSetStructuralBytes =
        sizeof(ProgressiveNodeSet) +
        fixture.candidate.roots().size() * sizeof(ProgressiveLayerRoot) +
        fixture.candidate.nodes().size() * sizeof(ProgressiveNode) +
        fixture.candidate.childGroups().size() * sizeof(ProgressiveChildGroup);
    metrics.nodeSetBytesPerNode =
        metrics.nodeSetStructuralBytes / fixture.candidate.nodeCount();
    metrics.deltaStructuralBytes =
        sizeof(NodeSetDelta) +
        fixture.delta.changedNodes().size() * sizeof(ProgressiveNode) +
        fixture.delta.operations().size() * sizeof(ProgressiveDeltaOperation);
    return metrics;
}

struct FixedMetrics {
    TimingStats sourceCaptureRoot;
    TimingStats sourceCaptureChildren;
    TimingStats baselineFullTableBuild;
    TimingStats progressiveTableBuild;
    TimingStats normalizedParityCompare;
    TimingStats repeatedRefinement;
    TimingStats readinessClassificationGroup;
    TimingStats parentFallbackPolicyGroup;
    std::size_t convergedNodes = 0;
    std::size_t fixtureLayers = 0;
};

FixedMetrics benchmarkFixed(int reps, const ProgressiveSourceIdentity& source) {
    FixedMetrics fixed;
    auto fixtures = makeFixtureTrees();
    fixed.fixtureLayers = fixtures.size();
    const FixtureTree& fixture = *fixtures[0];
    const OctreeNode* rootNode = findFixtureNode(*fixture.tree, {});
    const OctreeNode* child4Node = findFixtureNode(*fixture.tree, {4});
    const std::array<WorkIdentity, 8> rootChildIds =
        childIdentitiesFor(fixture.rootIdentity);
    const WorkIdentity child4Id = rootChildIds[4];
    const std::array<WorkIdentity, 8> grandchildIds =
        childIdentitiesFor(child4Id);
    fixed.sourceCaptureRoot = measureStats(reps, [&]() {
        ProgressiveNodeSet rootSet;
        const ProgressiveStatus status =
            ProgressiveOctreeCapture::captureInitialNodeSet(
                *fixture.tree, fixture.layerId, fixture.rendererKind,
                fixture.rootIdentity, source, rootSet);
        gSink ^= static_cast<std::uint64_t>(status) ^ rootSet.nodeCount();
    });
    fixed.sourceCaptureChildren = measureStats(reps, [&]() {
        ProgressiveChildGroup group;
        std::vector<ProgressiveNode> childNodes;
        const ProgressiveStatus status =
            ProgressiveOctreeCapture::captureDirectChildren(
                *fixture.tree, *rootNode, fixture.rootCube,
                fixture.rootIdentity, rootChildIds, source, group,
                childNodes);
        gSink ^= static_cast<std::uint64_t>(status) ^ childNodes.size();
    });
    ProgressiveNodeSet converged;
    ProgressiveRepresentationController convergedController;
    if (!buildConvergedFixtureNodeSet(fixtures, source, converged,
                                      convergedController)) {
        std::fprintf(stderr, "converged fixture setup failed\n");
        std::exit(1);
    }
    fixed.convergedNodes = converged.nodeCount();
    OctreeRaymarchTable progressiveTable;
    if (ProgressiveTableBuilder::build(converged, 128u, 4u,
                                       progressiveTable) !=
        ProgressiveStatus::Ok) {
        std::fprintf(stderr, "fixed progressive table setup failed\n");
        std::exit(1);
    }
    std::vector<BaselineLayerSpec> baselineLayers;
    for (const auto& f : fixtures) {
        baselineLayers.push_back(BaselineLayerSpec{
            f->layerId, f->rendererKind, f->tree.get()});
    }
    OctreeRaymarchTable baselineTable;
    if (!buildBaselineFullTable(baselineLayers, 128u, baselineTable)) {
        std::fprintf(stderr, "baseline table setup failed\n");
        std::exit(1);
    }
    fixed.baselineFullTableBuild = measureStats(reps, [&]() {
        OctreeRaymarchTable table;
        const bool ok = buildBaselineFullTable(baselineLayers, 128u, table);
        gSink ^= ok ? table.nodes.size() : 0u;
    });
    fixed.progressiveTableBuild = measureStats(reps, [&]() {
        OctreeRaymarchTable table;
        const ProgressiveStatus status = ProgressiveTableBuilder::build(
            converged, 128u, 4u, table);
        gSink ^= static_cast<std::uint64_t>(status) ^ table.nodes.size();
    });
    fixed.normalizedParityCompare = measureStats(reps, [&]() {
        const ProgressiveTableParityResult result =
            ProgressiveTableParity::compare(progressiveTable, baselineTable);
        gSink ^= result.equal ? 1u : 0u;
    });
    fixed.repeatedRefinement = measureStats(reps, [&]() {
        ProgressiveNodeSet localConverged;
        ProgressiveRepresentationController localController;
        const bool ok = buildConvergedFixtureNodeSet(
            fixtures, source, localConverged, localController);
        gSink ^= ok ? localConverged.nodeCount() : 0u;
    });
    constexpr std::uint64_t kPolicyIterations = 20000u;
    std::array<RefinementReadiness, 8> readiness{};
    for (std::size_t i = 0; i < 8; ++i)
        readiness[i] = static_cast<RefinementReadiness>(i);
    fixed.readinessClassificationGroup = measureStats(reps, [&]() {
        std::uint64_t localSink = 0u;
        for (std::uint64_t iter = 0; iter < kPolicyIterations; ++iter) {
            for (std::size_t slot = 0; slot < 8; ++slot) {
                const RefinementReadiness value = readiness[slot];
                localSink += isCompleteChildClassification(value) ? 1u : 0u;
                localSink += isExactChildReadiness(value) ? 2u : 0u;
                localSink += isFallbackReadiness(value) ? 4u : 0u;
                localSink += isDeferredReadiness(value) ? 8u : 0u;
                localSink += isInvalidReadiness(value) ? 16u : 0u;
            }
        }
        gSink ^= localSink;
    });
    fixed.readinessClassificationGroup.medianSec /=
        static_cast<double>(kPolicyIterations);
    fixed.readinessClassificationGroup.p95Sec /=
        static_cast<double>(kPolicyIterations);
    fixed.parentFallbackPolicyGroup = measureStats(reps, [&]() {
        std::uint64_t localSink = 0u;
        for (std::uint64_t iter = 0; iter < kPolicyIterations; ++iter) {
            for (std::size_t slot = 0; slot < 8; ++slot) {
                localSink += static_cast<std::uint64_t>(
                    ParentFallbackPolicy::classify(readiness[slot]));
                localSink += ParentFallbackPolicy::usesParentFieldFallback(
                                 readiness[slot])
                                 ? 1u
                                 : 0u;
            }
            localSink += static_cast<std::uint64_t>(
                ParentFallbackPolicy::nodeCapPruned());
        }
        gSink ^= localSink;
    });
    fixed.parentFallbackPolicyGroup.medianSec /=
        static_cast<double>(kPolicyIterations);
    fixed.parentFallbackPolicyGroup.p95Sec /=
        static_cast<double>(kPolicyIterations);
    (void)child4Node;
    (void)grandchildIds;
    return fixed;
}

void writeJson(const std::string& path,
               const std::vector<SizeMetrics>& sizes,
               const FixedMetrics& fixed) {
    std::ofstream out(path);
    out << std::setprecision(10);
    out << "{\n  \"metadata\": {\"task\": \"phase6b_task_d_progressive_lod\", "
           "\"methodology\": \"median and p95 wall-clock; warm-up before "
           "repetitions; setup untimed except where measured\", "
           "\"model_depths\": \"1/2/3 (9/73/585 base nodes)\", "
           "\"actual_fixture\": \"2 octree layers, root+8 children+child4 8 "
           "grandchildren, converged 14 surface nodes\"},\n";
    out << "  \"fixed\": {\n";
    const auto writeNs = [&](const char* name, const TimingStats& stats,
                             bool comma) {
        out << "    \"" << name << "_median_ns\": "
            << stats.medianSec * 1.0e9 << ",\n";
        out << "    \"" << name << "_p95_ns\": " << stats.p95Sec * 1.0e9
            << (comma ? ",\n" : "\n");
    };
    writeNs("source_capture_root", fixed.sourceCaptureRoot, true);
    writeNs("source_capture_direct_children", fixed.sourceCaptureChildren, true);
    writeNs("baseline_full_table_build", fixed.baselineFullTableBuild, true);
    writeNs("progressive_table_build", fixed.progressiveTableBuild, true);
    writeNs("normalized_parity_compare", fixed.normalizedParityCompare, true);
    writeNs("repeated_refinement_two_layers", fixed.repeatedRefinement, true);
    writeNs("readiness_classification_group_of_8",
            fixed.readinessClassificationGroup, true);
    writeNs("parent_fallback_policy_group_of_8",
            fixed.parentFallbackPolicyGroup, true);
    out << "    \"converged_nodes\": " << fixed.convergedNodes << ",\n";
    out << "    \"fixture_layers\": " << fixed.fixtureLayers << "\n";
    out << "  },\n";
    out << "  \"sizes\": [\n";
    for (std::size_t i = 0; i < sizes.size(); ++i) {
        const SizeMetrics& m = sizes[i];
        out << "    {\n";
        out << "      \"depth\": " << m.depth << ",\n";
        out << "      \"base_nodes\": " << m.baseNodes << ",\n";
        out << "      \"candidate_nodes\": " << m.candidateNodes << ",\n";
        const auto sizeNs = [&](const char* name, const TimingStats& stats,
                                bool comma) {
            out << "      \"" << name << "_median_ns\": "
                << stats.medianSec * 1.0e9 << ",\n";
            out << "      \"" << name << "_p95_ns\": "
                << stats.p95Sec * 1.0e9 << (comma ? ",\n" : "\n");
        };
        sizeNs("direct_child_validation", m.directChildValidation, true);
        sizeNs("delta_construction", m.deltaConstruction, true);
        sizeNs("delta_validation", m.deltaValidation, true);
        sizeNs("commit_transition", m.commitTransition, true);
        sizeNs("progressive_table_build", m.progressiveTableBuild, true);
        sizeNs("normalized_parity_compare", m.normalizedParityCompare, true);
        sizeNs("canonical_create_copy_hash", m.canonicalCreateCopyHash, true);
        sizeNs("verify_version_hash", m.verifyVersionHash, true);
        out << "      \"node_set_structural_bytes\": "
            << m.nodeSetStructuralBytes << ",\n";
        out << "      \"node_set_bytes_per_node\": "
            << m.nodeSetBytesPerNode << ",\n";
        out << "      \"delta_structural_bytes\": "
            << m.deltaStructuralBytes << ",\n";
        out << "      \"sizeof_progressive_node\": " << m.nodeSizeBytes
            << ",\n";
        out << "      \"sizeof_child_group\": " << m.groupSizeBytes << ",\n";
        out << "      \"sizeof_node_set_delta\": " << m.deltaSizeBytes
            << "\n";
        out << "    }" << (i + 1u < sizes.size() ? "," : "") << "\n";
    }
    out << "  ]\n}\n";
}

void printTable(const std::vector<SizeMetrics>& sizes,
                const FixedMetrics& fixed) {
    std::printf("\nModel fixture metrics (median / p95, ns per operation):\n");
    std::printf("%6s %8s %8s %12s %12s %12s %12s %12s %12s %12s %12s\n",
                "depth", "baseN", "candN", "validate", "deltaCtor",
                "deltaVal", "commit", "table", "parity", "copyHash",
                "verifyHash");
    for (const SizeMetrics& m : sizes) {
        std::printf(
            "%6d %8zu %8zu %12.1f %12.1f %12.1f %12.1f %12.1f %12.1f "
            "%12.1f %12.1f\n",
            m.depth, m.baseNodes, m.candidateNodes,
            m.directChildValidation.medianSec * 1e9,
            m.deltaConstruction.medianSec * 1e9,
            m.deltaValidation.medianSec * 1e9,
            m.commitTransition.medianSec * 1e9,
            m.progressiveTableBuild.medianSec * 1e9,
            m.normalizedParityCompare.medianSec * 1e9,
            m.canonicalCreateCopyHash.medianSec * 1e9,
            m.verifyVersionHash.medianSec * 1e9);
    }
    std::printf("\nFixed actual-fixture metrics (median / p95, ns or ms):\n");
    const auto print = [](const char* name, const TimingStats& s) {
        std::printf("  %-36s median=%.1f ns  p95=%.1f ns\n", name,
                    s.medianSec * 1e9, s.p95Sec * 1e9);
    };
    print("source_capture_root", fixed.sourceCaptureRoot);
    print("source_capture_direct_children", fixed.sourceCaptureChildren);
    print("baseline_full_table_build", fixed.baselineFullTableBuild);
    print("progressive_table_build", fixed.progressiveTableBuild);
    print("normalized_parity_compare", fixed.normalizedParityCompare);
    print("repeated_refinement_two_layers", fixed.repeatedRefinement);
    print("readiness_classification_group_of_8",
          fixed.readinessClassificationGroup);
    print("parent_fallback_policy_group_of_8",
          fixed.parentFallbackPolicyGroup);
    std::printf("\nStructural memory:\n");
    std::printf("  sizeof ProgressiveNode=%zu ChildGroup=%zu NodeSetDelta=%zu\n",
                sizeof(ProgressiveNode), sizeof(ProgressiveChildGroup),
                sizeof(NodeSetDelta));
    for (const SizeMetrics& m : sizes) {
        std::printf(
            "  depth=%d baseN=%zu nodeSetBytes=%zu (%.1f B/node) "
            "deltaBytes=%zu\n",
            m.depth, m.baseNodes, m.nodeSetStructuralBytes,
            static_cast<double>(m.nodeSetBytesPerNode),
            m.deltaStructuralBytes);
    }
}

}  // namespace

int main(int argc, char** argv) {
    std::string logDir = "logs/camera-prioritized-morton/task-d";
    if (argc > 1) logDir = argv[1];
    const ProgressiveSourceIdentity source{7u, 1u, 3u, 11u};
    const std::vector<int> depths = {1, 2, 3};
    std::vector<SizeMetrics> sizes;
    for (int depth : depths) {
        const int reps = depth == 1 ? 9 : (depth == 2 ? 7 : 5);
        std::printf("benchmarking model depth=%d...\n", depth);
        std::fflush(stdout);
        sizes.push_back(benchmarkModelDepth(depth, reps, source));
    }
    std::printf("benchmarking actual octree fixture...\n");
    std::fflush(stdout);
    const FixedMetrics fixed = benchmarkFixed(9, source);
    printTable(sizes, fixed);
    const std::string jsonPath =
        logDir + "/progressive_lod_refinement_benchmark.json";
    writeJson(jsonPath, sizes, fixed);
    std::printf("\njson=%s\n", jsonPath.c_str());
    return 0;
}
