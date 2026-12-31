// CPU-only Task G integration tests: shader-visible table contract validation,
// immutable revision/frame binding coherence, progressive parent fallback and
// all consumer shader source bindings.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <bit>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "src/geometry/octree/raymarch/progressive/ProgressiveTableBuilder.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveTableParity.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingCoordinator.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchShaderContract.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchTableValidationResult.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchTableValidator.hpp"
#include "tests/progressive_raymarch_integration_test_support.hpp"

namespace {

using namespace progressive_raymarch_test_support;

int checks = 0;
int failures = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

bool readText(const char* path, std::string& out) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::ostringstream ss;
    ss << file.rdbuf();
    out = ss.str();
    return !out.empty();
}

bool submitAndPublish(ProgressiveGpuStreamingCoordinator& coordinator,
                      const ProgressiveNodeSet& set,
                      const ProgressiveSourceIdentity& source,
                      std::uint64_t bindingToken, bool fresh) {
    if (coordinator.submitNodeSet(set, source, bindingToken, fresh, nullptr) !=
        ProgressiveGpuStreamingStatus::Ok)
        return false;
    for (int guard = 0; guard < 32; ++guard) {
        if (!coordinator.hasPending()) break;
        if (!coordinator.pendingReadyToPublish()) {
            ProgressiveGpuStreamingResult pump;
            if (coordinator.pump(&pump) != ProgressiveGpuStreamingStatus::Ok)
                return false;
            for (std::uint64_t id : pump.submittedBatchIds) {
                if (coordinator.completeUpload(id, true, id + 10u) !=
                    ProgressiveGpuStreamingStatus::Ok)
                    return false;
            }
            continue;
        }
        if (coordinator.publishReady() != ProgressiveGpuStreamingStatus::Ok)
            return false;
        return true;
    }
    return false;
}

void testAbiAndTableValidator() {
    check(sizeof(OctreeRaymarchNode) == 96u,
          "ABI node record remains 96 bytes");
    check(sizeof(OctreeRaymarchRoot) == 48u,
          "ABI root record remains 48 bytes");
    check(ProgressiveGpuAbi::kNodeAlignment == 16u &&
              ProgressiveGpuAbi::kRootAlignment == 16u,
          "GPU node/root ABI alignment remains 16 bytes");
    check(offsetof(OctreeRaymarchNode, sdf0) == 0u &&
              offsetof(OctreeRaymarchNode, sdf1) == 16u &&
              offsetof(OctreeRaymarchNode, cubeMinSize) == 32u &&
              offsetof(OctreeRaymarchNode, meta) == 48u &&
              offsetof(OctreeRaymarchNode, hsv0) == 64u &&
              offsetof(OctreeRaymarchNode, hsv1) == 80u,
          "node record field offsets match 96-byte std430 ABI");
    check(offsetof(OctreeRaymarchRoot, nodeIndex) == 0u &&
              offsetof(OctreeRaymarchRoot, layerId) == 4u &&
              offsetof(OctreeRaymarchRoot, kind) == 8u &&
              offsetof(OctreeRaymarchRoot, surfaceMin) == 16u &&
              offsetof(OctreeRaymarchRoot, surfaceMax) == 32u,
          "root record field offsets match 48-byte std430 ABI");
    check(ProgressiveRaymarchShaderContract::kSetIndex == 2u &&
              ProgressiveRaymarchShaderContract::kNodeBufferBinding == 0u &&
              ProgressiveRaymarchShaderContract::kRootBufferBinding == 1u &&
              ProgressiveRaymarchShaderContract::kMaxRoots == 32u &&
              ProgressiveRaymarchShaderContract::kMaxStackDepth == 24u &&
              ProgressiveRaymarchShaderContract::kPrunedChildShift == 8u &&
              ProgressiveRaymarchShaderContract::kChildTypeShift == 16u,
          "Task G shader contract constants match production bindings/flags");

    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = fixtureSourceIdentity(fixtures);
    ProgressiveNodeSet roots;
    std::vector<ProgressiveLayerRoot> rootEntries;
    std::vector<ProgressiveNode> rootNodes;
    for (const auto& fixture : fixtures) {
        ProgressiveNodeSet layerSet;
        check(ProgressiveOctreeCapture::captureInitialNodeSet(
                  *fixture->tree, fixture->layerId, fixture->rendererKind,
                  fixture->rootIdentity, source, layerSet) ==
                  ProgressiveStatus::Ok,
              "A per-layer root capture for combined set");
        rootEntries.push_back(layerSet.roots().front());
        rootNodes.push_back(layerSet.nodes().front());
    }
    check(ProgressiveNodeSet::create(source, rootEntries, rootNodes, {},
                                     roots) == ProgressiveStatus::Ok,
          "A combined solid+water root set created");

    OctreeRaymarchTable rootsTable;
    check(ProgressiveTableBuilder::build(roots, 64u, 4u, rootsTable) ==
              ProgressiveStatus::Ok,
          "A combined root table built");
    ProgressiveRaymarchTableValidationResult rootValidation =
        ProgressiveRaymarchTableValidator::validate(rootsTable, 32u, 24u);
    check(rootValidation.valid &&
              rootValidation.status ==
                  ProgressiveRaymarchTableValidationStatus::Ok &&
              rootValidation.rootCount == 2u &&
              rootValidation.nodeCount == 2u &&
              rootValidation.reachableNodes == 2u,
          "A valid multi-root table passes complete shader validator");

    ProgressiveNodeSet unavailableSet;
    check(buildIntermediateWithUnavailable(fixtures[0], source,
                                           fixtures[0]->rootIdentity,
                                           childIdentitiesFor(
                                               fixtures[0]->rootIdentity)[4],
                                           unavailableSet),
          "A intermediate set with unavailable surface child built");
    OctreeRaymarchTable unavailableTable;
    check(ProgressiveTableBuilder::build(unavailableSet, 64u, 4u,
                                         unavailableTable) ==
              ProgressiveStatus::Ok,
          "A unavailable-slot table built");
    ProgressiveRaymarchTableValidationResult unavailableValidation =
        ProgressiveRaymarchTableValidator::validate(unavailableTable, 32u,
                                                    24u);
    check(unavailableValidation.valid &&
              unavailableValidation.prunedChildSlots >= 1u &&
              unavailableValidation.surfaceChildLinks >= 1u &&
              unavailableValidation.nonSurfaceChildSlots >= 1u,
          "A pruned/non-surface/surface fallback encoding validates distinctly");

    // Invalid shader-visible table cases must reject instead of publishing.
    OctreeRaymarchTable bad = rootsTable;
    check(ProgressiveRaymarchTableValidator::validate(OctreeRaymarchTable{})
              .status == ProgressiveRaymarchTableValidationStatus::EmptyTable,
          "A empty table rejected");
    bad.layerRoots.resize(33u);
    check(ProgressiveRaymarchTableValidator::validate(bad).status ==
              ProgressiveRaymarchTableValidationStatus::TooManyRoots,
          "A root count above RM_MAX_ROOTS rejected");
    bad = rootsTable;
    bad.layerRoots[0].nodeIndex = 99u;
    check(ProgressiveRaymarchTableValidator::validate(bad).status ==
              ProgressiveRaymarchTableValidationStatus::RootIndexOutOfRange,
          "A root index outside node table rejected");
    bad = rootsTable;
    bad.layerRoots[0].kind = 2u;
    check(ProgressiveRaymarchTableValidator::validate(bad).status ==
              ProgressiveRaymarchTableValidationStatus::InvalidRootKind,
          "A unsupported root renderer kind rejected");
    bad = rootsTable;
    bad.nodes[1].cubeMinSize.w = -1.0f;
    check(ProgressiveRaymarchTableValidator::validate(bad).status ==
              ProgressiveRaymarchTableValidationStatus::NonFiniteNode,
          "A invalid node cube/SDF rejected");

    // Expanded/clone table for deep structural checks.
    OctreeRaymarchTable badChildBase = unavailableTable;
    badChildBase.nodes[0].meta.y = 999;
    check(ProgressiveRaymarchTableValidator::validate(badChildBase).status ==
              ProgressiveRaymarchTableValidationStatus::InvalidChildBase,
          "A child base outside node table rejected");
    OctreeRaymarchTable badMask = unavailableTable;
    badMask.nodes[0].hsv1.w = 0.5f;
    check(ProgressiveRaymarchTableValidator::validate(badMask).status ==
              ProgressiveRaymarchTableValidationStatus::InvalidChildMask,
          "A non-integral child mask rejected");
    OctreeRaymarchTable badPruned = unavailableTable;
    const std::uint32_t mask0 = static_cast<std::uint32_t>(
        badPruned.nodes[0].hsv1.w + 0.5f);
    const int storedSlot = mask0 != 0u ? __builtin_ctz(mask0) : 0;
    badPruned.nodes[0].meta.w |=
        static_cast<std::int32_t>(
            1u << (ProgressiveRaymarchShaderContract::kPrunedChildShift +
                   static_cast<std::uint32_t>(storedSlot)));
    check(ProgressiveRaymarchTableValidator::validate(badPruned).status ==
              ProgressiveRaymarchTableValidationStatus::InvalidPrunedMask,
          "A stored child also flagged pruned rejected");
    OctreeRaymarchTable badType = unavailableTable;
    // Clear a stored child and leave type Surface without pruned bit -> invalid.
    const std::uint32_t originalMask = static_cast<std::uint32_t>(
        badType.nodes[0].hsv1.w + 0.5f);
    const int slotToClear = originalMask != 0u ? __builtin_ctz(originalMask) : 0;
    badType.nodes[0].hsv1.w = static_cast<float>(
        originalMask & ~(1u << slotToClear));
    badType.nodes[0].meta.w &=
        ~static_cast<std::int32_t>(
            1u << (ProgressiveRaymarchShaderContract::kPrunedChildShift +
                   static_cast<std::uint32_t>(slotToClear)));
    badType.nodes[0].meta.w |=
        static_cast<std::int32_t>(
            ProgressiveRaymarchShaderContract::kTypeSurface
            << (ProgressiveRaymarchShaderContract::kChildTypeShift +
                static_cast<std::uint32_t>(slotToClear) * 2u));
    check(ProgressiveRaymarchTableValidator::validate(badType).status ==
              ProgressiveRaymarchTableValidationStatus::InvalidChildType,
          "A absent surface slot without pruned fallback rejected");
    OctreeRaymarchTable badLeaf = rootsTable;
    badLeaf.nodes[0].meta.w |=
        static_cast<std::int32_t>(ProgressiveRaymarchShaderContract::kFlagLeaf);
    badLeaf.nodes[0].hsv1.w = 1.0f;
    check(ProgressiveRaymarchTableValidator::validate(badLeaf).status ==
              ProgressiveRaymarchTableValidationStatus::LeafWithChildren,
          "A leaf node with stored children rejected");
    OctreeRaymarchTable badUnreachable = rootsTable;
    badUnreachable.nodes.push_back(OctreeRaymarchNode{});
    check(ProgressiveRaymarchTableValidator::validate(badUnreachable).status ==
              ProgressiveRaymarchTableValidationStatus::UnreachableNode,
          "A unreachable orphan node rejected");
    OctreeRaymarchTable badCube = unavailableTable;
    // Corrupt a stored child cube size.
    const std::uint32_t nodesMask = static_cast<std::uint32_t>(
        badCube.nodes[0].hsv1.w + 0.5f);
    if (nodesMask != 0u) {
        const std::uint32_t child =
            static_cast<std::uint32_t>(badCube.nodes[0].meta.y) +
            static_cast<std::uint32_t>(std::popcount(
                nodesMask & ((1u << __builtin_ctz(nodesMask)) - 1u)));
        badCube.nodes[child].cubeMinSize.w *= 0.5f;
        check(ProgressiveRaymarchTableValidator::validate(badCube).status ==
                  ProgressiveRaymarchTableValidationStatus::InvalidChildCube,
              "A non-dyadic child cube rejected");
    }
    OctreeRaymarchTable badDepth = unavailableTable;
    check(ProgressiveRaymarchTableValidator::validate(badDepth, 32u, 0u)
              .status ==
              ProgressiveRaymarchTableValidationStatus::DepthExceeded,
          "A depth beyond shader stack depth rejected");
}

void testProgressiveTraversalParentFallback() {
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = fixtureSourceIdentity(fixtures);
    ProgressiveNodeSet roots;
    std::vector<ProgressiveLayerRoot> rootEntries;
    std::vector<ProgressiveNode> rootNodes;
    for (const auto& fixture : fixtures) {
        ProgressiveNodeSet layerSet;
        (void)ProgressiveOctreeCapture::captureInitialNodeSet(
            *fixture->tree, fixture->layerId, fixture->rendererKind,
            fixture->rootIdentity, source, layerSet);
        rootEntries.push_back(layerSet.roots().front());
        rootNodes.push_back(layerSet.nodes().front());
    }
    (void)ProgressiveNodeSet::create(source, rootEntries, rootNodes, {}, roots);
    OctreeRaymarchTable rootTable;
    (void)ProgressiveTableBuilder::build(roots, 64u, 4u, rootTable);
    check(ProgressiveRaymarchTableValidator::validate(rootTable).valid,
          "B coarse root table validates");

    ProgressiveNodeSet unavailableSet;
    check(buildIntermediateWithUnavailable(fixtures[0], source,
                                           fixtures[0]->rootIdentity,
                                           childIdentitiesFor(
                                               fixtures[0]->rootIdentity)[4],
                                           unavailableSet),
          "B unavailable set built");
    OctreeRaymarchTable unavailableTable;
    check(ProgressiveTableBuilder::build(unavailableSet, 64u, 4u,
                                         unavailableTable) ==
              ProgressiveStatus::Ok &&
              ProgressiveRaymarchTableValidator::validate(unavailableTable).valid,
          "B unavailable table validates");

    // Root cube is (0,0,0) size 8; child slots centres at 2/6 per axis.
    auto pointInSlot = [](int slot) {
        return glm::vec3((slot & 4) ? 6.0f : 2.0f,
                         (slot & 2) ? 6.0f : 2.0f,
                         (slot & 1) ? 6.0f : 2.0f);
    };
    // Coarse table has root leaf: all points sample root Surface.
    const CpuTraversalResult coarse =
        traverseTablePoint(rootTable, 0u, pointInSlot(4));
    check(coarse.kind == CpuTraversalResult::Kind::Surface &&
              coarse.node == 0u && !coarse.usedParentFallback,
          "B coarse parent is sampled directly as valid surface");

    // Grandchild slot 4 of child slot 4 was marked KnownUnavailableSurface:
    // sample inside root slot 4 then inside its slot 4. This must use the
    // parent's field (never Empty/Solid) through the pruned fallback bit.
    const CpuTraversalResult prunedSample =
        traverseTablePoint(unavailableTable, 0u, glm::vec3(7.0f, 1.0f, 1.0f));
    check(prunedSample.kind == CpuTraversalResult::Kind::PrunedFallback &&
              prunedSample.usedParentFallback &&
              prunedSample.node < unavailableTable.nodes.size() &&
              prunedSample.node != 0u,
          "B unavailable child uses pruned parent-field fallback not Empty/Solid");
    // Non-surface exact slots preserve Empty/Solid classification.
    {
        const CpuTraversalResult emptySlot =
            traverseTablePoint(unavailableTable, 0u, pointInSlot(3));
        check(emptySlot.kind == CpuTraversalResult::Kind::Empty,
              "B exact Empty child preserved");
        const CpuTraversalResult solidSlot =
            traverseTablePoint(unavailableTable, 0u, pointInSlot(2));
        check(solidSlot.kind == CpuTraversalResult::Kind::Solid,
              "B exact Solid child preserved");
    }
    // Exact surface slots descend to stored child and stay within node table.
    const CpuTraversalResult exactSlot =
        traverseTablePoint(unavailableTable, 0u, pointInSlot(0));
    check(exactSlot.kind == CpuTraversalResult::Kind::Surface &&
              exactSlot.node != 0u &&
              exactSlot.node < unavailableTable.nodes.size() &&
              exactSlot.path.size() == 1u && exactSlot.path[0] == 0u,
          "B exact surface child descends within published table bounds");

    // Compare intermediate vs fully converged Task D fixture representation:
    // converged full table validates and emits no pruned fallback slots for
    // the expanded fixture path.
    ProgressiveNodeSet converged;
    ProgressiveRepresentationController controller;
    check(buildConvergedFixtureNodeSet(fixtures, source, converged, controller),
          "B Task D converged fixture representation built");
    OctreeRaymarchTable convergedTable;
    check(ProgressiveTableBuilder::build(converged, 256u, 4u, convergedTable) ==
              ProgressiveStatus::Ok &&
              ProgressiveRaymarchTableValidator::validate(convergedTable).valid,
          "B converged full table validates");
    const ProgressiveTableParityResult parity =
        ProgressiveTableParity::compare(convergedTable, unavailableTable);
    check(parity.structureValid && !parity.equal,
          "B intermediate progressive table is valid but not falsely converged");
    OctreeRaymarchTable freshFull;
    check(ProgressiveTableBuilder::build(converged, 256u, 4u, freshFull) ==
              ProgressiveStatus::Ok &&
              tableBytesEqual(convergedTable, freshFull),
          "B converged progressive table equals fresh full build bytes");

    // Child-mask 255 (all eight slots stored) must pass both the Task G
    // shader validator and Task F parity normalization (the real Test-scene
    // root reaches this case during its first refinement).
    OctreeRaymarchTable fullMask;
    {
        OctreeRaymarchNode root{};
        root.cubeMinSize = glm::vec4(0.0f, 0.0f, 0.0f, 8.0f);
        root.meta = glm::ivec4(0, 1, 0, 0);
        root.hsv1 = glm::vec4(0.0f, 0.0f, 0.0f, 255.0f);
        fullMask.nodes.push_back(root);
        for (int slot = 0; slot < 8; ++slot) {
            OctreeRaymarchNode child{};
            const float half = 4.0f;
            child.cubeMinSize = glm::vec4(
                (slot & 4) ? half : 0.0f,
                (slot & 2) ? half : 0.0f,
                (slot & 1) ? half : 0.0f,
                half);
            child.meta = glm::ivec4(0, 0, 0,
                                    OctreeRaymarchTable::FLAG_LEAF);
            child.hsv1 = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
            fullMask.nodes.push_back(child);
        }
        fullMask.layerRoots.push_back(
            OctreeRaymarchRoot{0u, 0, 0u, 0u, glm::vec4(0.0f),
                               glm::vec4(8.0f)});
        fullMask.layerProceduralBrushes.emplace_back();
        fullMask.layerBrushIndices.emplace_back();
    }
    check(ProgressiveRaymarchTableValidator::validate(fullMask, 32u, 24u)
              .valid,
          "B validator accepts full eight-slot child mask 255");
    const ProgressiveTableParityResult selfParity =
        ProgressiveTableParity::compare(fullMask, fullMask);
    check(selfParity.structureValid && selfParity.equal &&
              selfParity.mismatchedNodes == 0u,
          "B parity normalization accepts full eight-slot child mask 255");

    // Existing full-table BFS builder (production compatibility baseline) must
    // satisfy the same shader table validator used for progressive publication.
    std::vector<BaselineLayerSpec> baselineLayers;
    for (const auto& fixture : fixtures) {
        baselineLayers.push_back(
            {fixture->layerId, fixture->rendererKind, fixture->tree.get()});
    }
    OctreeRaymarchTable baselineTable;
    check(buildBaselineFullTable(baselineLayers, 256u, baselineTable) &&
              !baselineTable.nodes.empty() &&
              ProgressiveRaymarchTableValidator::validate(
                  baselineTable, 32u, 24u)
                  .valid,
          "B full-table baseline validates under progressive shader contract");
}

void testRevisionBindingAndConsumers() {
    auto fixtures = makeFixtureTrees();
    const ProgressiveSourceIdentity source = fixtureSourceIdentity(fixtures);
    ProgressiveNodeSet roots;
    std::vector<ProgressiveLayerRoot> rootEntries;
    std::vector<ProgressiveNode> rootNodes;
    for (const auto& fixture : fixtures) {
        ProgressiveNodeSet layerSet;
        (void)ProgressiveOctreeCapture::captureInitialNodeSet(
            *fixture->tree, fixture->layerId, fixture->rendererKind,
            fixture->rootIdentity, source, layerSet);
        rootEntries.push_back(layerSet.roots().front());
        rootNodes.push_back(layerSet.nodes().front());
    }
    (void)ProgressiveNodeSet::create(source, rootEntries, rootNodes, {}, roots);
    ProgressiveNodeSet converged;
    ProgressiveRepresentationController controller;
    check(buildConvergedFixtureNodeSet(fixtures, source, converged, controller),
          "C converged fixture built for publication test");
    ProgressiveGpuStreamingConfig config;
    config.maxNodes = 256u;
    config.maxRoots = 8u;
    config.maxUploadBytesPerPump = 1u << 20;
    config.maxStagingBytes = 8u << 20;
    config.maxStagingBlocks = 256u;
    ProgressiveGpuStreamingCoordinator coordinator(config);
    check(!coordinator.hasPublished() && !coordinator.hasPending() &&
              coordinator.publishedTable() == nullptr,
          "C fresh coordinator exposes no unpublished representation");
    check(coordinator.submitNodeSet(roots, source, 1u, true, nullptr) ==
              ProgressiveGpuStreamingStatus::Ok &&
              coordinator.hasPending() && !coordinator.hasPublished() &&
              coordinator.publishedTable() == nullptr,
          "C pending upload remains unpublished until explicit publish");
    for (int guard = 0; guard < 32; ++guard) {
        if (!coordinator.hasPending()) break;
        if (!coordinator.pendingReadyToPublish()) {
            ProgressiveGpuStreamingResult pump;
            check(coordinator.pump(&pump) ==
                  ProgressiveGpuStreamingStatus::Ok,
                  "C pending pump succeeds");
            for (std::uint64_t id : pump.submittedBatchIds) {
                check(coordinator.completeUpload(id, true, id + 10u) ==
                          ProgressiveGpuStreamingStatus::Ok,
                      "C pending upload completes");
            }
            continue;
        }
        check(coordinator.publishReady() ==
                  ProgressiveGpuStreamingStatus::Ok,
              "C explicit publish ready succeeds");
        break;
    }
    check(coordinator.hasPublished() &&
              coordinator.hasPending() == false &&
              coordinator.publishedMetadata().version == roots.version() &&
              coordinator.publishedMetadata().sourceIdentity == source &&
              ProgressiveRaymarchTableValidator::validate(
                  *coordinator.publishedTable(), 32u, 24u)
                  .valid,
          "C initial progressive representation published coherently");
    ProgressiveGpuStreamingResult wrongSource;
    const ProgressiveSourceIdentity otherSource = sourceFor(7u, 1u, 1u, 1u);
    check(coordinator.submitNodeSet(roots, otherSource, 1u, false,
                                    &wrongSource) ==
                  ProgressiveGpuStreamingStatus::InvalidSource &&
              coordinator.hasPublished() &&
              coordinator.publishedMetadata().sourceIdentity == source &&
              coordinator.pendingMetadata() == nullptr,
          "C mismatched authoritative source rejected without unpublishing");
    ProgressiveRaymarchTableValidationResult validation =
        ProgressiveRaymarchTableValidator::validate(
            *coordinator.publishedTable(), 32u, 24u);
    check(validation.valid,
          "C published initial progressive table passes shader validation");
    const ProgressiveGpuRepresentationMetadata initialMeta =
        coordinator.publishedMetadata();
    check(initialMeta.abiVersion == ProgressiveGpuAbi::kAbiVersion &&
              initialMeta.nodeCount ==
                  coordinator.publishedTable()->nodes.size() &&
              initialMeta.rootCount ==
                  coordinator.publishedTable()->layerRoots.size() &&
              initialMeta.tableHash ==
                  octreeRaymarchTableHash(*coordinator.publishedTable()) &&
              initialMeta.sourceIdentity == source &&
              initialMeta.version == roots.version(),
          "C published metadata matches table counts/hash/version/source");
    check(coordinator.bindFrameSlot(0u, 100u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.bindFrameSlot(1u, 101u) ==
                  ProgressiveGpuStreamingStatus::Ok,
          "C multiple frame slots bound to published revision");
    check(submitAndPublish(coordinator, converged, source, 1u, false),
          "C converged progressive publication succeeds");
    check(ProgressiveRaymarchTableValidator::validate(
              *coordinator.publishedTable(), 32u, 24u)
              .valid &&
              coordinator.publishedMetadata().tableHash ==
                  octreeRaymarchTableHash(*coordinator.publishedTable()) &&
              coordinator.retiredRepresentationCount() == 1u,
          "C new published revision valid and prior kept for old slots");
    const ProgressiveGpuRepresentationMetadata retired =
        coordinator.retiredRepresentations().front().metadata;
    check(retired.publicationSequence == initialMeta.publicationSequence &&
              retired.nodeCount == initialMeta.nodeCount &&
              retired.sourceIdentity == source,
          "C retired revision metadata matches old slot lifetime");
    // Metered old slots retain old revision until completion and rebind.
    check(coordinator.completeFrameUse(100u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.bindFrameSlot(0u, 102u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.retiredRepresentationCount() == 1u,
          "C old revision still retained by second frame slot");
    check(coordinator.completeFrameUse(101u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.bindFrameSlot(1u, 103u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.retiredRepresentationCount() == 0u,
          "C old revision released only after all slots migrate");
    check(coordinator.completeFrameUse(102u) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.completeFrameUse(103u) ==
                  ProgressiveGpuStreamingStatus::Ok,
          "C final frame tokens completed");
    // Source invalidation/preserves published, fresh base recovery.
    ProgressiveGpuStreamingResult inv;
    check(coordinator.invalidateSource(2u, 99u, &inv) ==
                  ProgressiveGpuStreamingStatus::Ok &&
              coordinator.hasPublished() &&
              coordinator.freshBaseRequired() &&
              coordinator.submitNodeSet(converged, source, 2u, false) ==
                  ProgressiveGpuStreamingStatus::FreshBaseRequired,
          "C invalidation preserves old table and requires fresh base");
    const ProgressiveSourceIdentity freshSource = sourceFor(99u, 1u, 2u, 2u);
    ProgressiveNodeSet freshRoots;
    {
        std::vector<ProgressiveLayerRoot> entries;
        std::vector<ProgressiveNode> nodes;
        for (const auto& fixture : fixtures) {
            ProgressiveNodeSet layerSet;
            (void)ProgressiveOctreeCapture::captureInitialNodeSet(
                *fixture->tree, fixture->layerId, fixture->rendererKind,
                fixture->rootIdentity, freshSource, layerSet);
            entries.push_back(layerSet.roots().front());
            nodes.push_back(layerSet.nodes().front());
        }
        (void)ProgressiveNodeSet::create(freshSource, entries, nodes, {},
                                         freshRoots);
    }
    check(submitAndPublish(coordinator, freshRoots, freshSource, 2u, true) &&
              coordinator.publishedMetadata().sourceIdentity == freshSource &&
              ProgressiveRaymarchTableValidator::validate(
                  *coordinator.publishedTable(), 32u, 24u)
                  .valid,
          "C fresh-base recovery publishes valid new source representation");
    coordinator.reset();
    check(!coordinator.hasPublished() && !coordinator.hasPending() &&
              coordinator.publishedTable() == nullptr,
          "C reset returns renderer to full-table fallback state");

    // Shader source contract: every production consumer consumes the shared
    // set=2 RaymarchTable bindings and the common shadow/water/secondary
    // modules rather than an independent table revision.
    std::string tableHdr;
    std::string traceShader;
    std::string shadeShader;
    std::string waterShader;
    std::string telemetryShader;
    std::string volumetricShader;
    std::string solidRoots;
    std::string compactTrace;
    std::string shadow;
    check(readText("shaders/includes/octree/RaymarchTable.glsl", tableHdr) &&
              tableHdr.find("layout(std430, set = 2, binding = 0) readonly buffer RaymarchNodes") !=
                  std::string::npos &&
              tableHdr.find("layout(std430, set = 2, binding = 1) readonly buffer RaymarchRoots") !=
                  std::string::npos &&
              tableHdr.find("struct RaymarchRoot") != std::string::npos &&
              tableHdr.find("const uint RM_FLAG_LEAF") == std::string::npos,
          "C RaymarchTable declares shared set2 node/root bindings and ABI");
    check(readText("shaders/renderer/octree/OctreeRaymarchTrace.frag", traceShader) &&
              readText("shaders/renderer/octree/OctreeRaymarchShade.frag", shadeShader) &&
              readText("shaders/renderer/octree/OctreeRaymarchWaterShade.frag", waterShader) &&
              readText("shaders/renderer/octree/OctreeRaymarchTelemetry.frag", telemetryShader) &&
              readText("shaders/renderer/volumetric/VolumetricSunlight.frag", volumetricShader) &&
              traceShader.find("RaymarchPrelude.glsl") != std::string::npos &&
              shadeShader.find("RaymarchShadow.glsl") != std::string::npos &&
              waterShader.find("RaymarchSolidRoots.glsl") != std::string::npos &&
              waterShader.find("RaymarchShadeBody.glsl") != std::string::npos &&
              telemetryShader.find("RaymarchShadow.glsl") != std::string::npos &&
              volumetricShader.find("RaymarchShadow.glsl") != std::string::npos,
          "C primary/shadow/water/telemetry/volumetric consumers share Task G shader modules");
    std::string primary;
    check(readText("shaders/includes/octree/RaymarchPrimary.glsl", primary) &&
              primary.find("uint(child) < pc.nodeCount") != std::string::npos,
          "C primary traversal bounds-checks child index against nodeCount");
    check(readText("shaders/includes/octree/RaymarchHitRing.glsl", solidRoots) &&
              solidRoots.find("rmNodeChildPruned") != std::string::npos &&
              solidRoots.find("nonSurfaceStop") != std::string::npos,
          "C ring/descent distinguishes pruned fallback from non-surface slots");
    check(readText("shaders/includes/octree/RaymarchShadow.glsl", shadow) &&
              shadow.find("rmNodeChildPruned") != std::string::npos &&
              shadow.find("rmShadowDebugMissingLod") != std::string::npos,
          "C shadow traversal keeps pruned parent fallback and missing-LOD diagnosis");
    std::string shadeBody;
    std::string gi;
    std::string ao;
    std::string derive;
    std::string waterReflection;
    std::string waterRefraction;
    std::string rendererSrc;
    std::string rendererHdr;
    std::string appSrc;
    check(readText("shaders/includes/octree/RaymarchShadeBody.glsl", shadeBody) &&
              readText("shaders/includes/octree/RaymarchGI.glsl", gi) &&
              readText("shaders/includes/octree/RaymarchAO.glsl", ao) &&
              readText("shaders/computation/octree/OctreeDerive.comp", derive) &&
              readText("shaders/includes/octree/RaymarchWaterReflection.glsl",
                       waterReflection) &&
              readText("shaders/includes/octree/RaymarchWaterRefraction.glsl",
                       waterRefraction) &&
              shadeBody.find("RaymarchWaterReflection.glsl") != std::string::npos &&
              shadeBody.find("RaymarchWaterRefraction.glsl") != std::string::npos &&
              waterReflection.find("rmWaterReflectionRay") != std::string::npos &&
              waterRefraction.find("rmWaterRefractionRay") != std::string::npos &&
              shadeBody.find("rmMarchSolidRoots") != std::string::npos &&
              shadeBody.find("rmShadeSolidHit") != std::string::npos &&
              gi.find("RaymarchCompactTrace.glsl") != std::string::npos &&
              ao.find("RaymarchHitRing.glsl") != std::string::npos &&
              derive.find("layout(std430, set = 2, binding = 0)") !=
                  std::string::npos &&
              derive.find("RaymarchNodeRecord.glsl") != std::string::npos &&
              derive.find("RaymarchNode nodes[]") != std::string::npos,
          "C reflection/refraction/GI/AO/derive consumers share published table record and bindings");
    check(readText("src/render/passes/octree/OctreeRaymarchRenderer.cpp",
                   rendererSrc) &&
              readText("src/render/passes/octree/OctreeRaymarchRenderer.hpp",
                       rendererHdr) &&
              rendererSrc.find("ProgressiveRaymarchTableValidator::validate") !=
                  std::string::npos &&
              rendererSrc.find("octreeRaymarchTableHash(table)") !=
                  std::string::npos &&
              rendererSrc.find("VULKAN_PROGRESSIVE_GPU_STREAMING") !=
                  std::string::npos &&
              rendererHdr.find("bool progressiveGpuStreamingEnabled_ = false;") !=
                  std::string::npos,
          "C renderer opt-in progressive path validates table/hash and defaults off");
    check(readText("src/app/MyApp.cpp", appSrc) &&
              appSrc.find("pumpProgressiveGpuValidationDriver") !=
                  std::string::npos &&
              appSrc.find("VULKAN_PROGRESSIVE_GPU_STREAMING_TEST_STAGE") !=
                  std::string::npos &&
              appSrc.find("invalidateProgressiveGpuSource") !=
                  std::string::npos,
          "C app production integration drives real Task E/F successive refinements");
}

}  // namespace

int main() {
    testAbiAndTableValidator();
    testProgressiveTraversalParentFallback();
    testRevisionBindingAndConsumers();
    std::printf("progressive_raymarch_integration_test: %d checks, %d failures, %s\n",
                checks, failures, failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
