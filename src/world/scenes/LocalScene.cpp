#include "src/core/math/geometry/Vertex.hpp"
#include "src/world/scenes/LocalScene.hpp"
#include "src/core/types/BrushIndex.hpp"

#include "src/world/plants/PlantFamily.hpp"
#include "src/world/scenes/BiomeForestBuilder.hpp"
#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/OctreeFile.hpp"
#include "src/geometry/octree/compression/SdfCompressedSerializer.hpp"
#include "src/geometry/octree/compression/SdfCompressionEngine.hpp"
#include "src/geometry/octree/OctreeSerialized.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/topology/OctreeTopologyTypes.hpp"
#include "src/geometry/octree/topology/OctreeTopologyCapacity.hpp"
#include "src/geometry/octree/IteratorHandler.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/core/math/Math.hpp"
#include <iostream>
#include <chrono>
#include <exception>
#include <fstream>
#include <future>
#include <iterator>
#include <sstream>
#include <string>
#include <thread>
#include <cstring>
#include <shared_mutex>
#include <optional>
#include <functional>
#include <algorithm>
#include <array>
#include <cmath>
#include <cfloat>
#include <cstdlib>
#include <deque>
#include <unordered_map>
#include <utility>
#include <vector>
#include <glm/glm.hpp>
#include <filesystem>

namespace {
// Set while this thread holds a shared Octree::treeMutex through
// LocalScene::withLayerTreeReadLock; lets nested debug/reemit walks reuse the
// same coherent read scope instead of recursively taking a shared lock.
thread_local const Octree* gThreadLockedTree = nullptr;

struct SceneBundleHeader {
    char magic[8];
    uint32_t version;
    uint32_t hasSettings;
};

constexpr const char kSceneBundleMagic[8] = {'S', 'C', 'N', 'B', 'N', 'D', 'L', '1'};
constexpr uint32_t kSceneBundleVersionV1 = 1;
constexpr uint32_t kSceneBundleVersionV2 = 2;
// V3: the nine procedural tree layers are app-global and are no longer written
// into the bundle. Legacy V2 bundles still carry them at positions 3..11 and
// are skipped on load.
constexpr uint32_t kSceneBundleVersionV3 = 3;
// V4: adds the scene-owned light collection after the layer list. Older
// bundles remain readable; their scenes get the type/neutral preset instead.
constexpr uint32_t kSceneBundleVersionV4 = 4;
// V5: adds the complete scene weather/environment document (sky, clouds,
// atmosphere, per-layer water, wind and the scene's WeatherSystem state).
constexpr uint32_t kSceneBundleVersionV5 = 5;
// V6: appends ProceduralSdfSettings at the end of the raw Settings blob (all
// earlier Settings fields keep their byte offsets). Older bundles remain
// readable; their shorter Settings tail is zero/default-initialized.
constexpr uint32_t kSceneBundleVersionV6 = 6;
// V7: appends the per-scene SDF compression config block and, when enabled,
// one serialized SdfCompressedOctree per non-global layer after the raw
// Settings blob. The original octree streams remain the exact fallback and
// older V1..V6 bundles stay readable.
constexpr uint32_t kSceneBundleVersionV7 = 7;
// V8: appends the SurfaceEffectStore JSON document (length-prefixed UTF-8)
// after the V7 compression block. Older bundles without it resolve to empty
// surface-effect stacks; the 320-byte Material layout is untouched.
constexpr uint32_t kSceneBundleVersionV8 = 8;
// V9: appends the climate-profile reference, scene simulation clock/day
// duration and deterministic weather/aurora state inside the V5 environment
// document (environment format 9, nested WeatherSystem format 6). V1..V8
// bundles remain readable through prefix-compatible legacy decoding.
constexpr uint32_t kSceneBundleVersionV9 = 9;
constexpr uint32_t kSceneBundleVersion = kSceneBundleVersionV9;

bool cubeIntersectsCube(const glm::vec3& aMin, const glm::vec3& aMax, const glm::vec3& bMin, const glm::vec3& bMax) {
    for (int i = 0; i < 3; ++i) {
        if (aMax[i] < bMin[i] || aMin[i] > bMax[i]) return false;
    }
    return true;
}

// Surface-cell discovery/compaction: a scan cell can emit a segment only when
// at least one of its 12 cube edges has corners on both sides of the surface.
// The cube edge graph is connected, so that is exactly "at least one negative
// corner and at least one non-negative corner". INFINITY is a non-negative
// sentinel: SDF::eval skips it when classifying the node, so the stored type
// alone is not a safe filter (a negative+INFINITY node is typed Solid yet the
// shader still emits its crossing edges). Dropping the other cells from the
// scan list is therefore exact and shrinks the walk dispatch.
//
// The same pass counts the crossing edges because that count, not the cell
// count, is what bounds the GPU index stream: every crossing edge produces at
// most one segment per dyadic interval (see OctreeTopologyCapacity.hpp).
static uint32_t countCrossEdges(const OctreeNode* n) {
    uint32_t count = 0;
    for (const glm::ivec2& edge : SDF_EDGES) {
        if ((n->sdfData()[edge.x] < 0.0f) != (n->sdfData()[edge.y] < 0.0f)) ++count;
    }
    return count;
}

// Flattens the octree neighborhood the GPU topology walker needs for one
// chunk: the anchor's ancestor path (root-consistent cubes), the node table
// reachable by the neighbour descent (nodes coarser than targetLod inside the
// chunk + one cell, plus their children, which are the descent's stopping
// cells) and the scan cells at targetLod (walkLadder order).
struct GpuTopologyBuilder {
    const Octree& tree;
    OctreeTopologyInput& out;
    int targetLod;
    glm::vec3 domainMin;
    glm::vec3 domainMax;
    // Largest cell at targetLod in the subtree, INCLUDING cells filtered out
    // of the scan list. The search-domain margin must cover the largest
    // possible neighbour cell (collectBreaks samples a non-surface neighbour's
    // cube faces too), so deriving it from the compacted list would be wrong.
    float maxScanCellSize = 0.0f;
    // Cross-edge counts aligned with out.cells. Kept here (not in the input)
    // because they are only needed until the capacity hint is computed.
    std::vector<uint32_t> cellCrossEdges;
    uint32_t crossEdgeCount = 0;
    std::unordered_map<OctreeNode*, uint32_t> ids;

    GpuTopologyBuilder(const Octree& t, OctreeTopologyInput& o, int lod)
        : tree(t), out(o), targetLod(lod) {}

    uint32_t addNode(OctreeNode* n, const BoundingCube& cube) {
        auto it = ids.find(n);
        if (it != ids.end()) return it->second;
        OctreeGpuNode rec{};
        for (int i = 0; i < 8; ++i) rec.sdf[i] = n->sdfData()[i];
        rec.cubeMin = cube.getMin();
        rec.cubeSize = cube.getLengthX();
        rec.lod = static_cast<int32_t>(n->getLod());
        rec.type = static_cast<int32_t>(n->getType());
        rec.brushIndex = n->getBrush();
        rec.textureType = n->getTextureType();
        rec.data = n->getData();
        rec.flags = n->isLeaf() ? 1 : 0;
        rec.hsv = n->getHSV();
        for (int i = 0; i < 8; ++i) rec.children[i] = -1;
        const uint32_t id = static_cast<uint32_t>(out.nodes.size());
        out.nodes.push_back(rec);
        ids[n] = id;
        return id;
    }

    // Mirrors the findCellAt descent: descend while the node is coarser than
    // targetLod and keep every child whose cube can be sampled.
    void descend(uint32_t id, OctreeNode* n, const BoundingCube& cube) {
        if (n->isLeaf() || static_cast<int>(n->getLod()) <= targetLod) return;
        OctreeNode* children[8] = {};
        n->getChildren(*tree.allocator, children);
        for (int i = 0; i < 8; ++i) {
            if (children[i] == nullptr) continue;
            BoundingCube childCube = cube.getChild(i);
            if (!cubeIntersectsCube(childCube.getMin(), childCube.getMax(), domainMin, domainMax)) continue;
            const uint32_t childId = addNode(children[i], childCube);
            out.nodes[id].children[i] = static_cast<int32_t>(childId);
            descend(childId, children[i], childCube);
        }
    }

    // Mirrors walkLadder: cells exactly at targetLod, depth-first in child order.
    void collectCells(OctreeNode* n, const BoundingCube& cube) {
        if (n == nullptr) return;
        const int lod = static_cast<int>(n->getLod());
        if (lod == targetLod) {
            // Discovery/compaction: only cells with a zero crossing can emit.
            maxScanCellSize = std::max(maxScanCellSize, cube.getLengthX());
            // A discard-brush cell was never painted; it must not be scanned
            // (tessellated), matching the CPU walker's EdgeCell gate and the
            // shader's isSurfaceCell. It stays in the node table when a
            // neighbour samples it, but it can never start a segment.
            if (!isValidBrush(n->getBrush())) return;
            const uint32_t crossings = countCrossEdges(n);
            if (crossings != 0) {
                out.cells.push_back(addNode(n, cube));
                cellCrossEdges.push_back(crossings);
                crossEdgeCount += crossings;
            }
        } else if (lod > targetLod) {
            OctreeNode* children[8] = {};
            n->getChildren(*tree.allocator, children);
            for (int i = 0; i < 8; ++i) {
                if (children[i] != nullptr) collectCells(children[i], cube.getChild(i));
            }
        }
    }
};

// Builds the flattening for one chunk. Returns false when the chunk node
// cannot be reached from the world root (stale parameters) so the caller can
// fall back to the CPU walker.
bool buildGpuTopologyInput(const Octree& tree, OctreeNode* chunk, const BoundingCube& chunkCubeHint,
                           int targetLod, OctreeTopologyInput& out) {
    if (tree.root == nullptr || chunk == nullptr) return false;

    // Root-consistent ancestor chain: replay the child indices from the world
    // root so every cube matches the shader's own descent (BoundingCube drift
    // from cached traversal cubes could otherwise flip getChildIndex).
    std::vector<std::pair<OctreeNode*, BoundingCube>> chain;
    OctreeNode* node = tree.root;
    BoundingCube cube = static_cast<const BoundingCube&>(tree);
    chain.push_back({node, cube});
    const glm::vec3 center = chunkCubeHint.getCenter();
    while (node != nullptr && node != chunk) {
        if (node->isLeaf() || chain.size() > 200) return false;
        OctreeNode* children[8] = {};
        node->getChildren(*tree.allocator, children);
        const int childIndex = cube.getChildIndex(center);
        if (children[childIndex] == nullptr) return false;
        cube = cube.getChild(childIndex);
        node = children[childIndex];
        chain.push_back({node, cube});
    }
    if (node != chunk) return false;
    const BoundingCube chunkCube = chain.back().second;

    GpuTopologyBuilder builder(tree, out, targetLod);

    // Table entry 0 MUST be the world root: the shader's findCellAt starts its
    // descent there (mirroring the CPU walker). Claim it before any other node.
    const uint32_t rootId = builder.addNode(chain[0].first, chain[0].second);
    builder.collectCells(chunk, chunkCube);

    out.targetLod = targetLod;
    // Descent anchor: the root descent stops at the first node on this path
    // whose stored lod <= targetLod. Starting there is bit-identical for every
    // sample inside its cube; if no ancestor stops earlier, the chunk itself is
    // the safe start (all its ancestors are strictly above the stop level).
    // Starting below that node would skip the stop and return a finer cell.
    OctreeNode* startNode = chunk;
    BoundingCube startCube = chunkCube;
    for (const auto& link : chain) {
        if (link.first->getLod() <= targetLod) {
            startNode = link.first;
            startCube = link.second;
            break;
        }
    }
    out.fromId = builder.addNode(startNode, startCube);
    out.fromBrush = chunk->getBrush();
    out.rootMin = tree.getMin();
    out.rootSize = tree.getLengthX();
    out.crossEdgeCount = builder.crossEdgeCount;

    // No surface cell at this rung: this is a valid empty chunk, not a
    // flattening failure. computeResident() reports ok with zero geometry and
    // the caller settles the revision as empty.
    if (out.cells.empty()) return true;

    // Sample points are cell corners nudged outward by one ulp, so one cell of
    // margin covers everything collectBreaks can query. Use the largest cell at
    // targetLod, including the non-surface cells compacted out of `cells`: they
    // are still sampled as neighbours and their cube faces add breaks.
    const float cellSize = builder.maxScanCellSize;
    const glm::vec3 chunkMin = chunkCube.getMin();
    const float chunkLength = chunkCube.getLengthX();
    builder.domainMin = chunkMin - glm::vec3(cellSize);
    builder.domainMax = chunkMin + glm::vec3(chunkLength + cellSize);

    // Start the table's descent at the world root, exactly like the CPU walker:
    // sample points nudged across the chunk boundary follow the sibling's path,
    // so the table must contain the root-to-cell path for the whole search
    // domain. (The shader anchors individual lookups at the chunk node when the
    // sample is inside it and falls back to this root otherwise.)
    builder.descend(rootId, chain[0].first, chain[0].second);

    // Cross-edge-derived index capacity. `descend` has now added every node
    // the shader's findCellAt can return, so the smallest cube in the table is
    // the lattice on which collectBreaks() can place a break. Per scan cell,
    // an edge of size S contributes at most S/smallest intervals; summing that
    // over the cell's crossing edges (instead of using the chunk's largest
    // scan cell for all of them) keeps the bound tight without under-sizing.
    float smallestCellSize = chunkLength;
    for (const OctreeGpuNode& n : out.nodes) {
        if (n.cubeSize > 0.0f) smallestCellSize = std::min(smallestCellSize, n.cubeSize);
    }
    uint64_t segmentCount = 0;
    uint32_t maxSegments = 1;
    for (size_t i = 0; i < out.cells.size(); ++i) {
        const OctreeGpuNode& cell = out.nodes[out.cells[i]];
        const uint32_t segments =
            octree_topology::segmentsForCellSize(cell.cubeSize, smallestCellSize);
        maxSegments = std::max(maxSegments, segments);
        segmentCount += static_cast<uint64_t>(segments) * builder.cellCrossEdges[i];
    }
    out.maxSegmentsPerCrossEdge = maxSegments;
    out.indexCapacityHint = octree_topology::indexCapacityFromSegments(segmentCount);

    // Vertex generation: assign one dense slot to every surface node in the
    // flattened table (the only nodes that can become triangle corners). The
    // slot is packed into flags bits 1..31 (bit 0 stays the leaf flag) and
    // decoded by the shader as (flags >> 1) - 1. Table order makes the pool's
    // vertex order deterministic; the count is the dense slot address space.
    // The shader writes only the slots a triangle actually references, so the
    // published extent (highest referenced slot + 1) can be smaller.
    uint32_t vertexSlot = 0;
    for (OctreeGpuNode& n : out.nodes) {
        // Discard-brush nodes never produce geometry (the shader's
        // isSurfaceCell excludes them), so they need no dense vertex slot.
        if (n.type == static_cast<int32_t>(SpaceType::Surface) &&
            isValidBrush(n.brushIndex)) {
            n.flags |= static_cast<int32_t>((vertexSlot + 1u) << 1);
            ++vertexSlot;
        }
    }
    out.activeVertexCount = vertexSlot;
    return true;
}

// ── SDF raymarch table: per-layer slice builder ─────────────────────────────
// Diagnostic counters for one layer slice. The full pass aggregates them into
// its summary; the incremental path only rebuilds one slice, so it keeps the
// dirty slice's counters for its own log line.
//
// Active procedural brush bases are collected while the slice is walked (one
// branch per stored node) so the CPU variant gate never rescans the node table.
using ProceduralBrushMask = std::array<uint64_t, 8>;  // bases 0..511

void noteBrushIndices(ProceduralBrushMask& proceduralMask,
                      ProceduralBrushMask& loadedMask, int brush) {
    if (!isValidBrush(brush)) return;
    const uint32_t base = static_cast<uint32_t>(brushBaseIndex(brush));
    if (base >= 512u) return;
    ProceduralBrushMask& target =
        isProceduralBrush(brush) ? proceduralMask : loadedMask;
    target[base >> 6] |= uint64_t(1) << (base & 63u);
}

std::vector<uint32_t> proceduralBrushBases(const ProceduralBrushMask& mask) {
    std::vector<uint32_t> out;
    for (uint32_t word = 0; word < mask.size(); ++word) {
        uint64_t bits = mask[word];
        while (bits != 0) {
            const uint32_t bit = static_cast<uint32_t>(std::countr_zero(bits));
            out.push_back(word * 64u + bit);
            bits &= bits - 1;
        }
    }
    return out;
}

std::vector<int32_t> referencedBrushIndices(
    const ProceduralBrushMask& proceduralMask,
    const ProceduralBrushMask& loadedMask) {
    std::vector<int32_t> out;
    for (uint32_t word = 0; word < proceduralMask.size(); ++word) {
        uint64_t bits = proceduralMask[word] | loadedMask[word];
        while (bits != 0) {
            const uint32_t bit = static_cast<uint32_t>(std::countr_zero(bits));
            const uint32_t base = word * 64u + bit;
            const uint64_t bitMask = uint64_t(1) << bit;
            if ((loadedMask[word] & bitMask) != 0)
                out.push_back(static_cast<int32_t>(base));
            if ((proceduralMask[word] & bitMask) != 0)
                out.push_back(makeProceduralBrush(static_cast<int>(base)));
            bits &= bits - 1;
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

struct LayerSliceStats {
    OctreeRaymarchRoot root;
    size_t nodesAdded = 0;
    size_t surfaceSeen = 0;
    size_t prunedChildren = 0;
    size_t solidChildren = 0;
    size_t emptyChildren = 0;
    size_t storedInfNodes = 0;
    size_t typeSdfMismatches = 0;
    size_t missingSurfaceChildren = 0;
    uint32_t maxDepth = 0;
    ProceduralBrushMask proceduralBrushMask{};
    ProceduralBrushMask loadedBrushMask{};
};

OctreeRaymarchNode makeRaymarchRecord(OctreeNode* node, const BoundingCube& cube) {
    OctreeRaymarchNode rec{};
    for (int i = 0; i < 4; ++i) rec.sdf0[i] = node->sdfData()[i];
    for (int i = 0; i < 4; ++i) rec.sdf1[i] = node->sdfData()[i + 4];
    rec.cubeMinSize = glm::vec4(cube.getMin(), cube.getLengthX());
    // meta.y is the child base, not a SpaceType: every stored node is
    // Surface and setChild() fills in the contiguous child range. hsv1.w
    // starts at 0 (child mask = no stored children).
    rec.meta = glm::ivec4(
        static_cast<int32_t>(node->getLod()),
        0,
        node->getBrush(),
        node->isLeaf() ? static_cast<int32_t>(OctreeRaymarchTable::FLAG_LEAF) : 0);
    rec.hsv0 = glm::vec4(node->getHSV(), static_cast<float>(node->getTextureType()));
    rec.hsv1 = glm::vec4(node->getData(), 0.0f, 0.0f);
    return rec;
}

// Builds one layer's contiguous BFS slice into `nodes`, starting at the
// absolute index `layerStart`. Child bases are written as absolute indices, so
// the same function produces the full pass's nodes directly in the table and
// the incremental path's slice in a scratch vector. `layerBudget` is the
// global-cap remainder the full pass would have given this layer; the
// incremental caller validates that the rebuilt slice still fits.
//
// A full-pass caller that builds layers in parallel hands in layerStart == 0
// and a private `nodes` vector (the slice becomes independent of the table
// position), then rebases the child links/root entry while merging in layer
// order. `logText` captures the per-layer geometry diagnostics into a string
// instead of std::cout so the merge can emit them in canonical layer order; a
// null sink prints directly, which is what the incremental path wants.
//
// Returns false when the layer has no surface root (the full pass skips such a
// layer entirely, so it contributes no root entry and no nodes).
bool buildRaymarchLayerSlice(std::vector<OctreeRaymarchNode>& nodes,
                             size_t layerStart, size_t layerBudget,
                             const Layer& layer, bool logGeometry,
                             LayerSliceStats& stats,
                             std::string* logText = nullptr) {
    stats = LayerSliceStats{};
    // Diagnostics are buffered per unit: worker threads must not interleave
    // partial lines on the shared build log.
    auto emitLog = [logGeometry, logText](const std::string& line) {
        if (!logGeometry) return;
        if (logText != nullptr) {
            logText->append(line);
            logText->push_back('\n');
        } else {
            std::cout << line << std::endl;
        }
    };
    std::shared_ptr<Octree> tree = layer.octreeRef();
    if (!tree || tree->root == nullptr || !tree->allocator) return false;

    std::shared_lock<std::shared_mutex> treeLock(tree->treeMutex);
    OctreeNode* root = tree->root;
    if (root->getType() != SpaceType::Surface) return false; // no isosurface in this layer

    // Entry 0 of each layer's slice is its root. The shader ray-boxes the
    // root cube and descends from there; non-surface roots would have no
    // surface to shade, so they are skipped.
    const BoundingCube rootCube = static_cast<const BoundingCube&>(*tree);
    if (logGeometry) {
        std::ostringstream line;
        line << "[LocalScene] SDF raymarch root cube (layer " << layer.id()
             << " '" << layer.name() << "'): min=(" << rootCube.getMin().x << ", "
             << rootCube.getMin().y << ", " << rootCube.getMin().z << ") size="
             << rootCube.getLengthX();
        emitLog(line.str());
    }
    // The slice is assembled in a scratch vector: `vectorIndex` is the
    // record's position in `nodes`, `absoluteIndex` is the index the final
    // table will use (child bases are absolute). Full and incremental callers
    // both hand in an empty scratch vector, so the splice/copy afterwards is
    // the only place the table layout is touched.
    const uint32_t rootIndex = static_cast<uint32_t>(layerStart);
    nodes.push_back(makeRaymarchRecord(root, rootCube));
    noteBrushIndices(stats.proceduralBrushMask, stats.loadedBrushMask,
                     root->getBrush());
    // kind: 0 = Solid (material shading), 1 = Water (water surface
    // shading). The march treats both roots identically; only the hit
    // shading differs.
    const uint32_t rootKind =
        (layer.renderer() == LayerRendererType::Water) ? 1u : 0u;
    stats.root.nodeIndex = rootIndex;
    stats.root.layerId = static_cast<int32_t>(layer.id());
    stats.root.kind = rootKind;

    struct PendingNode {
        OctreeNode* node;
        BoundingCube cube;
        uint32_t vectorIndex;
        uint32_t absoluteIndex;
        uint32_t depth;
    };
    std::deque<PendingNode> queue;
    queue.push_back(PendingNode{root, rootCube, 0, rootIndex, 0});
    {
        bool anyInf = false;
        for (int c = 0; c < 8; ++c)
            anyInf = anyInf || !std::isfinite(root->sdfData()[c]);
        stats.storedInfNodes += anyInf ? 1u : 0u;
    }

    // Conservative surface AABB for this layer: the union of every stored
    // Surface cell cube. The layer root cube is deliberately excluded
    // because it spans the whole domain and would make the AABB test
    // useless; it is only the fallback when the root has no stored surface
    // child (root-only/empty layer). A pruned Surface child is added too:
    // the shader samples the parent's field over that child cell, so its
    // cube is still reachable geometry even though it has no table entry.
    glm::vec3 surfaceMin(0.0f);
    glm::vec3 surfaceMax(0.0f);
    bool haveSurfaceCube = false;
    auto addSurfaceCube = [&](const BoundingCube& cube) {
        if (!haveSurfaceCube) {
            surfaceMin = cube.getMin();
            surfaceMax = cube.getMax();
            haveSurfaceCube = true;
        } else {
            surfaceMin = glm::min(surfaceMin, cube.getMin());
            surfaceMax = glm::max(surfaceMax, cube.getMax());
        }
    };

    // Breadth-first: the node cap truncates the deepest level uniformly
    // across the whole tree. Surface children that do not fit are marked on
    // their parent (pruned mask) so the shader samples the parent's
    // trilinear field instead of treating the region as empty.
    while (!queue.empty()) {
        const PendingNode cur = queue.front();
        queue.pop_front();

        OctreeNode* children[8] = {};
        const bool nodeIsLeaf = cur.node->isLeaf();
        if (!nodeIsLeaf)
            cur.node->getChildren(*tree->allocator, children);

        for (int i = 0; i < 8; ++i) {
            OctreeNode* child = children[i];
            if (child == nullptr) {
                // An absent slot is normally Empty/Solid by construction.
                // If the parent's interpolated field still crosses zero in
                // that child, the shape pass failed to materialize a real
                // surface node: report it instead of silently leaving a
                // hole the raymarch can never fill. Leaf nodes are not
                // subdivided in the table; the shader samples their own
                // field and ignores the child slots entirely.
                if (!nodeIsLeaf) {
                    float childSDF[8];
                    SDF::getChildSDF(cur.node->sdfData(), static_cast<unsigned>(i), childSDF);
                    if (SDF::eval(childSDF) == SpaceType::Surface) {
                        ++stats.missingSurfaceChildren;
                    }
                }
                continue;
            }

            const SpaceType childType = child->getType();
            if (childType != SpaceType::Surface) {
                // Non-surface leaves cannot contain a crossing. A node
                // whose stored corners cross but whose type says Empty or
                // Solid is a shape-pass classification bug; the raymarch
                // table has to skip the whole subtree, so surface it here
                // for the build log.
                if (SDF::eval(child->sdfData()) == SpaceType::Surface) {
                    ++stats.typeSdfMismatches;
                }
                // Leaf that cannot contain the isosurface: the shader
                // treats Empty children as skipped regions and Solid
                // children as skipped too (both are crossing-free).
                octree_raymarch::setChildType(nodes, cur.vectorIndex, i,
                                              static_cast<uint32_t>(childType));
                if (childType == SpaceType::Solid) ++stats.solidChildren;
                else if (childType == SpaceType::Empty) ++stats.emptyChildren;
                continue;
            }
            ++stats.surfaceSeen;
            if (nodes.size() >= layerBudget) {
                octree_raymarch::setPrunedChild(nodes, cur.vectorIndex, i);
                addSurfaceCube(cur.cube.getChild(i));
                ++stats.prunedChildren;
                continue;
            }

            const BoundingCube childCube = cur.cube.getChild(i);
            const uint32_t childVectorIndex = static_cast<uint32_t>(nodes.size());
            const uint32_t childAbsoluteIndex =
                static_cast<uint32_t>(layerStart + childVectorIndex);
            nodes.push_back(makeRaymarchRecord(child, childCube));
            noteBrushIndices(stats.proceduralBrushMask, stats.loadedBrushMask,
                             child->getBrush());
            octree_raymarch::setChild(nodes, cur.vectorIndex, i,
                                      static_cast<int32_t>(childAbsoluteIndex));
            addSurfaceCube(childCube);
            const uint32_t depth = cur.depth + 1u;
            stats.maxDepth = std::max(stats.maxDepth, depth);
            {
                bool anyInf = false;
                for (int c = 0; c < 8; ++c)
                    anyInf = anyInf || !std::isfinite(child->sdfData()[c]);
                stats.storedInfNodes += anyInf ? 1u : 0u;
            }
            queue.push_back(PendingNode{child, childCube, childVectorIndex,
                                        childAbsoluteIndex, depth});
        }
    }

    if (!haveSurfaceCube) {
        // Root-only / empty surface layer: the root's own field is sampled
        // over the whole cube, so the root cube is the tight bound we have.
        surfaceMin = rootCube.getMin();
        surfaceMax = rootCube.getMax();
    }
    stats.root.surfaceMin = glm::vec4(surfaceMin, 0.0f);
    stats.root.surfaceMax = glm::vec4(surfaceMax, 0.0f);
    stats.nodesAdded = nodes.size();
    if (logGeometry) {
        std::ostringstream line;
        line << "[LocalScene] SDF raymarch surface AABB (layer " << layer.id()
             << " '" << layer.name() << "'): min=(" << surfaceMin.x << ", "
             << surfaceMin.y << ", " << surfaceMin.z << ") max=("
             << surfaceMax.x << ", " << surfaceMax.y << ", " << surfaceMax.z << ")";
        emitLog(line.str());
    }
    return true;
}

// FNV-1a of the rendered layer list. Includes everything the raymarch table's
// layer eligibility depends on, so an incremental build can prove the stored
// slices still describe the same ordered layer set.
uint64_t raymarchLayerListSignature(const std::vector<std::shared_ptr<Layer>>& layers) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    mix(layers.size());
    for (const auto& layer : layers) {
        mix(static_cast<uint64_t>(static_cast<uint32_t>(layer->id())));
        mix(static_cast<uint64_t>(layer->renderer()));
        mix(reinterpret_cast<uintptr_t>(layer->octree()));
        mix(layer->enabled() ? 1u : 0u);
        mix(layer->impostor() ? 1u : 0u);
    }
    return h;
}

// ── Parallel per-layer slice units ──────────────────────────────────────────
// The full pass builds one unit per eligible layer. A unit owns its own node
// vector and diagnostics, reads only its layer's octree (shared lock, exactly
// like the serial walk) and touches no other shared state, so units are
// independent and can run concurrently. Because a unit is built with base 0,
// its record bytes do not depend on the final table position; the merge below
// adds the canonical base to every child block and the root entry.
struct LayerSliceUnit {
    std::shared_ptr<Layer> layer;
    std::vector<OctreeRaymarchNode> nodes;
    LayerSliceStats stats;
    // Buffered per-layer geometry log; emitted by the merge in layer order so
    // the build log stays byte-identical to the serial walk.
    std::string log;
    // The layer had an octree at unit start. The serial walk runs its global
    // cap check for such a layer even when the root is not a surface, so the
    // merge needs the same distinction.
    bool hasTree = false;
    bool built = false;
    // A unit failure is stored, not thrown across the pool: the pass must
    // join every worker before it is safe to unwind (the worker references
    // this vector), and only then rethrows, publishing nothing.
    std::exception_ptr error;
};

// Runs one unit. Every failure mode (bad_alloc, a stopped pool, a bug in the
// walk) lands in `unit.error`; no partial slice can escape.
void buildSliceUnit(LayerSliceUnit& unit, size_t layerBudget, bool logGeometry) {
    std::shared_ptr<Octree> tree = unit.layer->octreeRef();
    unit.hasTree = tree && tree->root != nullptr && tree->allocator;
    if (!unit.hasTree) return; // same skip as the serial walk
    try {
        unit.built = buildRaymarchLayerSlice(unit.nodes, 0, layerBudget,
                                             *unit.layer, logGeometry,
                                             unit.stats, &unit.log);
    } catch (...) {
        unit.error = std::current_exception();
        unit.built = false;
        std::vector<OctreeRaymarchNode>().swap(unit.nodes);
        unit.log.clear();
    }
}

// Appends one finished unit to the table in canonical layer order. Child bases
// are absolute table indices, so they are rebased from the unit's local 0.
// Nodes without a stored child block keep meta.y == 0 by contract and must not
// be shifted (same rule as the incremental splice).
void appendSliceUnit(OctreeRaymarchTable& out, LayerSliceUnit& unit) {
    const size_t base = out.nodes.size();
    unit.stats.root.nodeIndex = static_cast<uint32_t>(base);
    if (base != 0) {
        const int32_t shift = static_cast<int32_t>(base);
        for (OctreeRaymarchNode& node : unit.nodes) {
            const uint32_t mask = static_cast<uint32_t>(node.hsv1.w + 0.5f);
            if (mask != 0) node.meta.y += shift;
        }
    }
    out.nodes.insert(out.nodes.end(),
                     std::make_move_iterator(unit.nodes.begin()),
                     std::make_move_iterator(unit.nodes.end()));
    out.layerRoots.push_back(unit.stats.root);
    out.layerProceduralBrushes.push_back(
        proceduralBrushBases(unit.stats.proceduralBrushMask));
    out.layerBrushIndices.push_back(
        referencedBrushIndices(unit.stats.proceduralBrushMask,
                               unit.stats.loadedBrushMask));
    // Release the slice now: the merge thread then only ever holds the
    // growing table plus the units of the current batch.
    std::vector<OctreeRaymarchNode>().swap(unit.nodes);
}

// Concurrency cap for the per-layer slice build. VULKAN_TABLE_BUILD_UNITS
// overrides the default (min(layers, hardware threads), i.e. the size of the
// scene's ThreadPool); the value is clamped to [1, layers] so a typo can never
// suppress a layer or schedule more tasks than there is work for. 1 keeps the
// serial walk for A/B timing.
size_t raymarchTableBuildUnits(size_t layerCount, bool& fromEnv) {
    fromEnv = false;
    const size_t clamped = std::max<size_t>(1, layerCount);
    const char* text = std::getenv("VULKAN_TABLE_BUILD_UNITS");
    if (text != nullptr && *text != '\0') {
        char* end = nullptr;
        const unsigned long long parsed = std::strtoull(text, &end, 10);
        const bool valid = end != text && *end == '\0' && text[0] != '-' &&
                           parsed > 0;
        if (valid) {
            fromEnv = true;
            return std::min<size_t>(clamped, static_cast<size_t>(parsed));
        }
        std::cerr << "[LocalScene] VULKAN_TABLE_BUILD_UNITS='" << text
                  << "' is not a positive integer; using the default" << std::endl;
    }
    size_t hardware = static_cast<size_t>(std::thread::hardware_concurrency());
    if (hardware == 0) hardware = 1;
    return std::min(clamped, hardware);
}
} // namespace

LocalScene::LocalScene(MemoryBudgetController* memoryBudget)
    : threadPool(std::thread::hardware_concurrency()),
      memoryBudgetController_(memoryBudget) {
    // Only per-scene layers are created here. MyApp adopts the nine global
    // tree layers (ids 3..11) into every scene through addGlobalLayers().
    layers_.reserve(4 + kTreeFamilyCount * kTreeGenerations);
    addLayer("Opaque", LayerRendererType::Solid);
    addLayer("Transparent", LayerRendererType::Water);
    addLayer("Video", LayerRendererType::Video);
}

void LocalScene::setMemoryBudgetController(
    MemoryBudgetController* controller) {
    std::vector<std::shared_ptr<Layer>> layers;
    {
        std::lock_guard<std::mutex> lock(layersMutex_);
        memoryBudgetController_ = controller;
        layers = layers_;
    }
    for (const auto& layer : layers) {
        if (!layer) continue;
        if (auto tree = layer->octreeRef())
            tree->setMemoryBudgetController(controller);
    }
}

LocalScene::~LocalScene() {
    // Join pager workers and clear residency callbacks before the layers/
    // octrees they reference are destroyed.
    shutdownChunkResidency();
    // Join the scene-forest drain and its builder before the layers/octrees
    // they stamp are destroyed.
    stopSceneForestDrain();
}

void LocalScene::shutdownChunkResidency() {
    if (!chunkResidency_) return;
    chunkResidency_->shutdown();
    chunkResidency_.reset();
    bumpChunkContentEpoch();
}

ChunkResult LocalScene::enableChunkResidency(
    const ChunkResidencyConfig& config, MemoryBudgetController* controller) {
    if (!config.enabled || !config.store) {
        return ChunkResult::fail(
            ChunkErrorCode::UnsupportedOperation,
            "chunk residency requires an enabled config with a stable store");
    }
    shutdownChunkResidency();
    auto manager = std::make_unique<ChunkResidencyManager>(
        config.store, controller, config);
    ChunkResult result = manager->init();
    if (!result.success) return result;
    chunkResidency_ = std::move(manager);
    return ChunkResult::ok();
}

ChunkResult LocalScene::registerChunkInLayer(Layer& layer,
                                             const ChunkKey& key) {
    if (!chunkResidency_) {
        return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                 "chunk residency is disabled for this scene",
                                 key);
    }
    if (layer.isGlobal()) {
        return ChunkResult::fail(
            ChunkErrorCode::UnsupportedOperation,
            "global layers cannot be paged out by a scene-local manager", key);
    }
    if (layer.renderer() == LayerRendererType::Video) {
        return ChunkResult::fail(
            ChunkErrorCode::UnsupportedOperation,
            "Video layers are not supported by exact octree chunk residency",
            key);
    }
    auto tree = layer.octreeRef();
    if (!tree) {
        return ChunkResult::fail(ChunkErrorCode::ChunkNotFound,
                                 "layer has no octree", key);
    }
    return chunkResidency_->registerChunk(key, tree);
}

ChunkResult LocalScene::pollChunkResidency() {
    if (!chunkResidency_) {
        return ChunkResult::fail(ChunkErrorCode::UnsupportedOperation,
                                 "chunk residency is disabled for this scene");
    }
    return chunkResidency_->maintenance();
}

void LocalScene::stopPools() {
    shutdownChunkResidency();
    // The forest worker writes to the layer octrees, so it has to be gone
    // before their pools are stopped and before the renderer's handlers die.
    stopSceneForestDrain();
    threadPool.stop();
    std::vector<std::shared_ptr<Layer>> layers;
    {
        std::lock_guard<std::mutex> lock(layersMutex_);
        layers = layers_;
    }
    for (auto& l : layers) {
        if (!l || l->isGlobal()) continue; // global pools are stopped by GlobalTrees
        if (auto tree = l->octreeRef()) tree->threadPool.stop();
    }
}

size_t LocalScene::layerCount() const {
    std::lock_guard<std::mutex> lock(layersMutex_);
    return layers_.size();
}

size_t LocalScene::globalLayerCount() const {
    std::lock_guard<std::mutex> lock(layersMutex_);
    return globalLayers_.size();
}

Layer* LocalScene::globalLayerAt(size_t index) {
    std::lock_guard<std::mutex> lock(layersMutex_);
    if (index >= globalLayers_.size()) return nullptr;
    return globalLayers_[index].get();
}

const Layer* LocalScene::globalLayerAt(size_t index) const {
    std::lock_guard<std::mutex> lock(layersMutex_);
    if (index >= globalLayers_.size()) return nullptr;
    return globalLayers_[index].get();
}

Layer* LocalScene::layerAt(size_t index) {
    std::lock_guard<std::mutex> lock(layersMutex_);
    if (index >= layers_.size()) return nullptr;
    return layers_[index].get();
}

const Layer* LocalScene::layerAt(size_t index) const {
    std::lock_guard<std::mutex> lock(layersMutex_);
    if (index >= layers_.size()) return nullptr;
    return layers_[index].get();
}

Layer* LocalScene::findLayer(Layer::Id id) {
    std::lock_guard<std::mutex> lock(layersMutex_);
    for (auto& l : layers_) {
        if (l->id() == id) return l.get();
    }
    return nullptr;
}

const Layer* LocalScene::findLayer(Layer::Id id) const {
    std::lock_guard<std::mutex> lock(layersMutex_);
    for (auto& l : layers_) {
        if (l->id() == id) return l.get();
    }
    return nullptr;
}

Layer* LocalScene::addLayer(const std::string& name, LayerRendererType renderer) {
    std::lock_guard<std::mutex> lock(layersMutex_);
    return addLayerLocked(nextLayerId_++, name, renderer);
}

Layer* LocalScene::addLayerWithId(Layer::Id id, const std::string& name,
                                  LayerRendererType renderer) {
    std::lock_guard<std::mutex> lock(layersMutex_);
    return addLayerLocked(id, name, renderer);
}

Layer* LocalScene::addLayerLocked(Layer::Id id, const std::string& name,
                                  LayerRendererType renderer) {
    for (const auto& existing : layers_) {
        if (existing && existing->id() == id) return nullptr;
    }
    // New layers share the reference root lattice so the GPU rung gate stays
    // aligned across layers.
    glm::vec3 rootMin(0.0f);
    float rootLen = 30.0f;
    float chunkSize = glm::pow(2, 9);
    if (!layers_.empty() && layers_[0]->octree()) {
        rootMin = layers_[0]->octree()->getMin();
        rootLen = layers_[0]->octree()->getLengthX();
        chunkSize = layers_[0]->octree()->chunkSize;
    }
    auto layer = std::make_shared<Layer>(
        id, name.empty() ? ("Layer " + std::to_string(id)) : name, renderer,
        std::make_shared<Octree>(BoundingCube(rootMin, rootLen), chunkSize,
                                 memoryBudgetController_));
    layers_.push_back(layer);
    nextLayerId_ = std::max(nextLayerId_, id + 1);
    return layer.get();
}

void LocalScene::addGlobalLayers(
        const std::vector<std::shared_ptr<Layer>>& layers) {
    std::lock_guard<std::mutex> lock(layersMutex_);
    for (const auto& layer : layers) {
        if (!layer) continue;
        if (layer->id() < LAYER_TREES || layer->id() > LAYER_TREES_LAST) continue;
        if (std::find(globalLayers_.begin(), globalLayers_.end(), layer) !=
            globalLayers_.end()) {
            continue;
        }
        bool idExists = false;
        for (const auto& existing : layers_) {
            if (existing && existing->id() == layer->id()) {
                idExists = true;
                break;
            }
        }
        if (idExists) continue;
        layer->setGlobal(true);
        // Do not touch enabled(): the shared layer may already have been
        // toggled in another tab, and the flag is app-global.
        layers_.push_back(layer);
        globalLayers_.push_back(layer);
    }
    nextLayerId_ = std::max(nextLayerId_, LAYER_TREES_LAST + 1);
}

void LocalScene::removeGlobalLayers() {
    std::lock_guard<std::mutex> lock(layersMutex_);
    for (const auto& global : globalLayers_) {
        layers_.erase(std::remove(layers_.begin(), layers_.end(), global),
                      layers_.end());
    }
    globalLayers_.clear();
    // Keep ids monotonic: a scene may carry its own forest layers at 3..11
    // (Lisbon/Madeira), so resetting to LAYER_TREES unconditionally would make
    // the next addLayer reuse an existing id.
    Layer::Id next = LAYER_TREES;
    for (const auto& layer : layers_) {
        if (layer) next = std::max(next, layer->id() + 1);
    }
    nextLayerId_ = next;
}

bool LocalScene::removeLayer(Layer& layer) {
    std::shared_ptr<Octree> removedTree;
    {
        std::lock_guard<std::mutex> lock(layersMutex_);
        if (layers_.size() <= 1) return false; // keep at least one layer
        if (layer.isGlobal()) return false;    // owned by MyApp/GlobalTrees
        bool found = false;
        for (auto it = layers_.begin(); it != layers_.end(); ++it) {
            if (it->get() == &layer) {
                removedTree = (*it)->octreeRef();
                // Retire rather than destroy: a worker may still hold this
                // Layer* for an in-flight chunk build, and findLayer(id)
                // already stops resolving it, so publishes are dropped by id.
                retiredLayers_.push_back(std::move(*it));
                layers_.erase(it);
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    // Cancel residency work and clear callbacks outside layersMutex so
    // lifecycle listeners can safely re-enter scene queries.
    if (removedTree && chunkResidency_) {
        chunkResidency_->unregisterTree(*removedTree);
    }
    bumpChunkContentEpoch();
    return true;
}

void LocalScene::resetAllLayers() {
    bumpChunkContentEpoch();
    // Stop pager workers and clear callbacks before resetting trees.
    shutdownChunkResidency();
    // A running scene forest would stamp into the octrees this reset clears.
    stopSceneForestDrain();
    clearPendingEnvironment();
    std::vector<std::shared_ptr<Layer>> layers;
    {
        std::lock_guard<std::mutex> lock(layersMutex_);
        layers = layers_;
    }
    for (auto& l : layers) {
        if (!l || l->isGlobal()) continue; // global tree content persists
        if (auto tree = l->octreeRef()) tree->reset();
    }
    {
        // Safe here: callers join their tessellation threads first (see the
        // header contract). Drops the retired layers kept alive for in-flight
        // worker builds.
        std::lock_guard<std::mutex> lock(layersMutex_);
        retiredLayers_.clear();
    }
    std::lock_guard<std::mutex> elock(emittedMutex_);
    emittedVersion_.clear();
}


// ── GPU-resident chunk topology ─────────────────────────────────────────────
// Flattens this chunk's SDF neighborhood for the compute pass. Returns
// UpToDate when the node's current revision is already live on the GPU (the
// walk would produce the same mesh), Unavailable when the chunk cannot be
// flattened (no octree/stale parameters) so the caller falls back to the CPU
// walker.
Scene::ChunkTopologyStatus LocalScene::buildChunkTopology(Layer& layer, OctreeNodeData& data,
                                                          uint8_t chunkLod, uint32_t version,
                                                          OctreeTopologyInput& out) {
    std::shared_ptr<Octree> tree = layer.octreeRef();
    if (!tree || data.node == nullptr || chunkLod < 1) return ChunkTopologyStatus::Unavailable;

    {
        std::lock_guard<std::mutex> lock(emittedMutex_);
        auto it = emittedVersion_.find(reinterpret_cast<uintptr_t>(data.node));
        if (it != emittedVersion_.end() && it->second == version) return ChunkTopologyStatus::UpToDate;
    }

    // Root-consistent flattening reads the tree structure (ancestor chain,
    // children blocks), so it runs under the shared lock; the GPU pass itself
    // only touches the flattened copy.
    std::shared_lock<std::shared_mutex> treeLock(tree->treeMutex);
    if (!buildGpuTopologyInput(*tree, data.node, data.cube, static_cast<int>(chunkLod), out))
        return ChunkTopologyStatus::Unavailable;
    return ChunkTopologyStatus::Ready;
}

float LocalScene::lodRootSize(const Layer& layer) const {
    const Octree* tree = layer.octree();
    if (!tree) return 0.0f;
    return tree->getLengthX();
}

void LocalScene::commitChunkTopology(Layer& layer, uintptr_t emittingNodeId, uint32_t version) {
    (void)layer;
    std::lock_guard<std::mutex> lock(emittedMutex_);
    emittedVersion_[emittingNodeId] = version;
}

// World-SDF query table for the GPU droplet/physics path. Walks the subtree(s)
// intersecting the region with the same root-consistent cube replay the
// topology flattening uses (cube.getChild(i) from the tree root), so a query
// interpolates the identical corner values the mesh walker triangulates.
bool LocalScene::buildSdfRegionTable(Layer& layer, const glm::vec3& min, const glm::vec3& max,
                                     std::vector<OctreeGpuNode>& out, size_t maxNodes) {
    std::shared_ptr<Octree> tree = layer.octreeRef();
    if (!tree || tree->root == nullptr || !tree->allocator) return false;

    out.clear();
    out.reserve(8192);

    std::shared_lock<std::shared_mutex> treeLock(tree->treeMutex);

    bool truncated = false;
    // Entry 0 is the world root (the shader's descent anchor); a child's index
    // is patched into its parent record after the child has been appended
    // (out may reallocate during the recursion, so the parent is re-indexed by
    // id instead of holding a reference).
    std::function<int32_t(OctreeNode*, const BoundingCube&)> addNode =
        [&](OctreeNode* node, const BoundingCube& cube) -> int32_t {
        if (node == nullptr) return -1;
        const glm::vec3 cMin = cube.getMin();
        const glm::vec3 cMax = cube.getMax();
        if (!cubeIntersectsCube(cMin, cMax, min, max)) return -1;
        if (out.size() >= maxNodes) {
            truncated = true;
            return -1;
        }

        const int32_t id = static_cast<int32_t>(out.size());
        OctreeGpuNode rec{};
        for (int i = 0; i < 8; ++i) rec.sdf[i] = node->sdfData()[i];
        rec.cubeMin = cMin;
        rec.cubeSize = cube.getLengthX();
        rec.lod = static_cast<int32_t>(node->getLod());
        rec.type = static_cast<int32_t>(node->getType());
        rec.brushIndex = node->getBrush();
        rec.flags = node->isLeaf() ? 1 : 0;
        rec.hsv = node->getHSV();
        for (int i = 0; i < 8; ++i) rec.children[i] = -1;
        out.push_back(rec);

        OctreeNode* children[8] = {};
        node->getChildren(*tree->allocator, children);
        for (int i = 0; i < 8; ++i) {
            if (children[i] == nullptr) continue;
            const int32_t childId = addNode(children[i], cube.getChild(i));
            out[static_cast<size_t>(id)].children[i] = childId;
        }
        return id;
    };

    addNode(tree->root, static_cast<const BoundingCube&>(*tree));

    if (truncated) {
        std::cerr << "[LocalScene] SDF region table truncated (maxNodes=" << maxNodes
                  << ", region " << min.x << "," << min.y << "," << min.z << " .. "
                  << max.x << "," << max.y << "," << max.z << ")\n";
        out.clear();
        return false;
    }
    if (out.empty()) return false;
    std::cout << "[LocalScene] SDF region table: " << out.size() << " nodes (region "
              << (max.x - min.x) << " x " << (max.y - min.y) << " x " << (max.z - min.z) << " m)\n";
    return true;
}

bool LocalScene::buildRaymarchTable(OctreeRaymarchTable& out, size_t maxNodes) {
    // First pass: the established global-cap walk. If it has to prune a
    // layer, retry once with an equal per-layer budget so every layer
    // degrades uniformly instead of later layers disappearing wholesale.
    bool overflow = false;
    size_t eligibleLayers = 0;
    if (!buildRaymarchTablePass(out, maxNodes, 0, false, overflow,
                                eligibleLayers)) {
        return false;
    }
    if (!overflow) {
        if (std::getenv("VULKAN_RAYMARCH_VERIFY") != nullptr) {
            std::cout << "[LocalScene] SDF raymarch table hash "
                      << octreeRaymarchTableHash(out) << std::endl;
        }
        return true;
    }

    out.clear();
    const size_t perLayerBudget = std::max<size_t>(
        1, maxNodes / std::max<size_t>(1, eligibleLayers));
    std::cout << "[LocalScene] SDF raymarch table hit the global cap; rebuilding "
              << "with per-layer budget " << perLayerBudget << " for "
              << eligibleLayers << " layers" << std::endl;
    bool stillOverflow = false;
    size_t secondEligible = 0;
    if (!buildRaymarchTablePass(out, maxNodes, perLayerBudget, true,
                                stillOverflow, secondEligible)) {
        return false;
    }
    // A capped/uniform table is not a valid incremental base: its slices
    // depend on the global budget, so a splice could change another layer.
    out.incrementalSafe = false;
    if (stillOverflow || out.nodes.size() > maxNodes) {
        std::cerr << "[LocalScene] SDF raymarch table: capacity '" << maxNodes
                  << "' cannot hold every layer evenly; some tail layers are "
                  << "omitted. Raise the cap or reduce scene content."
                  << std::endl;
    }
    if (std::getenv("VULKAN_RAYMARCH_VERIFY") != nullptr) {
        std::cout << "[LocalScene] SDF raymarch table hash "
                  << octreeRaymarchTableHash(out) << std::endl;
    }
    return true;
}

bool LocalScene::buildRaymarchTablePass(OctreeRaymarchTable& out,
                                        size_t maxNodes,
                                        size_t perLayerBudget,
                                        bool uniform,
                                        bool& overflow,
                                        size_t& eligibleLayerCount) {
    const auto passStart = std::chrono::steady_clock::now();
    out.clear();
    overflow = false;
    if (maxNodes == 0) return false;

    // Snapshot every enabled SDF terrain layer (Solid + Water): the raymarch
    // table is the ONE geometry path for all of them, so a water layer is
    // marched exactly like a solid layer and shaded by its own branch. Video
    // layers keep their dedicated textured renderer and are excluded (the
    // raymarch shades materials, not video layers). Each octree is
    // reference-counted, so a layer removed concurrently cannot destroy the
    // tree under the walk.
    std::vector<std::shared_ptr<Layer>> layers;
    {
        std::lock_guard<std::mutex> lock(layersMutex_);
        layers.reserve(layers_.size());
        for (const auto& layer : layers_) {
            if (!layer) continue;
            const LayerRendererType rt = layer->renderer();
            if (rt != LayerRendererType::Solid && rt != LayerRendererType::Water) continue;
            if (!layer->hasOctree()) continue;
            // A layer with a baked impostor stays resident in the table even
            // while hidden: its octree is static (populated once) and the
            // real/impostor switch only hides the root for that frame
            // (OctreeRaymarchRenderer::setHiddenRootMask). Dropping it here
            // would force a full table rebuild + vegetation regeneration
            // every time the camera crosses the hand-off distance.
            if (!layer->enabled() && !layer->impostor()) continue;
            layers.push_back(layer);
        }
    }
    if (layers.empty()) return false;
    eligibleLayerCount = layers.size();
    out.layerSignature = raymarchLayerListSignature(layers);

    // Reuse the vector capacity left by the previous table (the owner now
    // ping-pongs two tables). The first build starts at 32k; later builds do
    // not copy a growing prefix unless the scene genuinely grew.
    const size_t reserveNodes = out.nodes.capacity() > 0
        ? std::min(maxNodes, out.nodes.capacity())
        : std::min<size_t>(maxNodes, 1u << 15);
    out.nodes.reserve(reserveNodes);

    // Diagnostic counters: how much of the surface tree actually made it into
    // the capped table. A high prune count means deep detail falls back to the
    // parent's trilinear field.
    size_t surfaceSeen = 0;
    size_t prunedChildren = 0;
    size_t solidChildren = 0;
    size_t emptyChildren = 0;
    size_t storedInfNodes = 0;
    size_t typeSdfMismatches = 0;
    size_t missingSurfaceChildren = 0;
    uint32_t maxDepth = 0;

    // ── Parallel per-layer slice build ──────────────────────────────────────
    // One unit per eligible layer, built on the scene's ThreadPool. A unit
    // writes only its own vector and reads only its own octree under that
    // tree's shared lock, so the walks are independent; serialising them buys
    // nothing but a longer wall time. Units are built with base 0 and merged
    // in this snapshot's order, which reproduces the serial record bytes
    // exactly (see appendSliceUnit()).
    //
    // `sliceBudget` preserves the serial pruning decision. Uniform passes give
    // every layer the same quota. The plain pass gives every layer the whole
    // cap: a layer can only prune on that if it alone fills the table, and the
    // remaining-budget shortfall of a later layer is detected by the merge
    // (which never publishes an over-cap table).
    const size_t sliceBudget = uniform ? perLayerBudget : maxNodes;
    bool unitsFromEnv = false;
    const size_t unitCount = raymarchTableBuildUnits(layers.size(), unitsFromEnv);
    std::vector<LayerSliceUnit> units(layers.size());
    for (size_t i = 0; i < layers.size(); ++i) units[i].layer = layers[i];

    std::exception_ptr firstError;
    size_t nextUnit = 0;
    bool stopped = false;
    while (nextUnit < units.size() && !stopped && !firstError) {
        // Bounded window: at most `unitCount` slices are alive at once, and a
        // value of 1 runs the exact serial walk (no pool round-trip).
        const size_t batchEnd = std::min(units.size(), nextUnit + unitCount);
        std::vector<std::future<void>> futures;
        futures.reserve(batchEnd - nextUnit);
        size_t submitted = nextUnit;
        if (unitCount > 1) {
            while (submitted < batchEnd) {
                try {
                    futures.push_back(threadPool.enqueue(
                        [&units, submitted, sliceBudget] {
                            buildSliceUnit(units[submitted], sliceBudget, true);
                        }));
                    ++submitted;
                } catch (...) {
                    // Pool stopped (shutdown) or refused the task: run the
                    // rest of this batch, and every later unit, inline on the
                    // build thread. Same bytes, only the wall time changes.
                    break;
                }
            }
        }
        for (size_t i = nextUnit; i < submitted; ++i) {
            try {
                threadPool.getCooperative(futures[i - nextUnit]);
            } catch (...) {
                if (!firstError) firstError = std::current_exception();
            }
        }
        // Every submitted unit is joined here, so `units` is safe to unwind
        // from and a rejected task just runs on this thread.
        for (size_t i = submitted; i < batchEnd; ++i)
            buildSliceUnit(units[i], sliceBudget, true);
        if (firstError) break;

        for (size_t i = nextUnit; i < batchEnd; ++i) {
            LayerSliceUnit& unit = units[i];
            if (unit.error) {
                if (!firstError) firstError = unit.error;
                stopped = true;
                break;
            }
            if (!unit.hasTree) continue;
            // The root belongs to this layer's slice. Non-uniform uses
            // whatever is left globally; uniform gives every layer the
            // same node quota so a cap hit degrades detail uniformly
            // instead of deleting a tail layer.
            if (out.nodes.size() >= maxNodes) {
                overflow = true;
                if (uniform) {
                    std::cerr << "[LocalScene] SDF raymarch table: cap exhausted "
                              << "before layer " << unit.layer->id() << " '"
                              << unit.layer->name() << "'; layer omitted" << std::endl;
                }
                stopped = true;
                break;
            }
            // No isosurface in this layer: it contributes no root and no
            // nodes, exactly like the serial loop's `continue`.
            if (!unit.built) continue;
            if (!uniform && out.nodes.size() + unit.nodes.size() > maxNodes) {
                // The serial walk would have pruned this slice against the
                // remaining global budget. Always uniform, so the whole
                // pass is discarded and retried with the per-layer quota;
                // these bytes never reach a published revision.
                overflow = true;
                stopped = true;
                break;
            }
            // Canonical layer order: log lines and records land exactly
            // where the serial loop would have emitted them.
            if (!unit.log.empty()) std::cout << unit.log << std::flush;
            std::cout << "[LocalScene] SDF raymarch layer "
                      << unit.layer->id() << " '" << unit.layer->name()
                      << "': " << unit.nodes.size() << " nodes (slice)"
                      << std::endl;
            appendSliceUnit(out, unit);
            const LayerSliceStats& stats = unit.stats;
            surfaceSeen += stats.surfaceSeen;
            prunedChildren += stats.prunedChildren;
            solidChildren += stats.solidChildren;
            emptyChildren += stats.emptyChildren;
            storedInfNodes += stats.storedInfNodes;
            typeSdfMismatches += stats.typeSdfMismatches;
            missingSurfaceChildren += stats.missingSurfaceChildren;
            maxDepth = std::max(maxDepth, stats.maxDepth);
            if (stats.prunedChildren > 0 && !uniform) overflow = true;
        }
        nextUnit = batchEnd;
    }
    // A failed unit publishes nothing: every worker is joined by now, and the
    // caller's build target is discarded when the exception leaves this pass.
    if (firstError) std::rethrow_exception(firstError);

    // Only a plain, unpruned, non-uniform pass leaves every layer slice
    // independent of the global cap. That is the precondition for the
    // incremental splice in buildRaymarchTableIncremental().
    out.incrementalSafe = !uniform && !overflow && prunedChildren == 0;
    out.rebuildActiveProceduralBrushes();

    if (out.nodes.empty()) return false;
    const double buildMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - passStart).count();
    std::cout << "[LocalScene] SDF raymarch table: " << out.nodes.size() << " nodes across "
              << out.layerRoots.size() << " terrain layer(s); units=" << unitCount
              << " (VULKAN_TABLE_BUILD_UNITS " << (unitsFromEnv ? "set" : "unset") << ")"
              << " build=" << buildMs << " ms; surfaceSeen=" << surfaceSeen
              << " pruned=" << prunedChildren << " solidChildren=" << solidChildren
              << " emptyChildren=" << emptyChildren << " maxDepth=" << maxDepth
              << " infCornerNodes=" << storedInfNodes << std::endl;
    if (typeSdfMismatches > 0 || missingSurfaceChildren > 0) {
        std::cerr << "[LocalScene] SDF raymarch table: WARNING "
                  << typeSdfMismatches << " non-surface node(s) have a crossing SDF and "
                  << missingSurfaceChildren << " absent child slot(s) interpolate to a "
                     "surface; those regions are skipped by the raymarch (Octree::shape "
                     "classification bug)" << std::endl;
    }
    return true;
}

RaymarchBuildMode LocalScene::buildRaymarchTableIncremental(
        OctreeRaymarchTable& out, size_t maxNodes,
        const RaymarchDirtyRegion& dirty) {
    const auto started = std::chrono::steady_clock::now();
    auto fullFallback = [&](const char* reason) {
        std::cout << "[LocalScene] SDF raymarch incremental unavailable (" << reason
                  << "); full rebuild" << std::endl;
        buildRaymarchTable(out, maxNodes);
        return RaymarchBuildMode::Full;
    };

    if (!dirty.valid) return fullFallback("no dirty region");
    if (maxNodes == 0) return fullFallback("zero node cap");
    if (!out.incrementalSafe)
        return fullFallback("previous table used the capped/uniform path");

    // The exact same ordered layer snapshot the full pass uses. A mismatch
    // with the table's stored signature is a scene/layer-list change.
    std::vector<std::shared_ptr<Layer>> layers;
    {
        std::lock_guard<std::mutex> lock(layersMutex_);
        layers.reserve(layers_.size());
        for (const auto& layer : layers_) {
            if (!layer) continue;
            const LayerRendererType rt = layer->renderer();
            if (rt != LayerRendererType::Solid && rt != LayerRendererType::Water) continue;
            if (!layer->hasOctree()) continue;
            if (!layer->enabled() && !layer->impostor()) continue;
            layers.push_back(layer);
        }
    }
    if (layers.empty()) return fullFallback("no eligible layers");
    if (raymarchLayerListSignature(layers) != out.layerSignature)
        return fullFallback("layer list changed");
    if (out.layerRoots.empty() || out.nodes.empty())
        return fullFallback("empty previous table");

    // The full pass omits a layer whose root is not a Surface (nothing to
    // march), so the table roots are the ordered subset of eligible layers
    // with a surface root. Probe each root type now; the slice builder locks
    // the tree again and falls back if the type changed in between.
    std::vector<std::shared_ptr<Layer>> surfaceLayers;
    surfaceLayers.reserve(layers.size());
    for (const auto& layer : layers) {
        std::shared_ptr<Octree> tree = layer->octreeRef();
        if (!tree || tree->root == nullptr || !tree->allocator) continue;
        std::shared_lock<std::shared_mutex> treeLock(tree->treeMutex);
        if (tree->root->getType() == SpaceType::Surface) {
            surfaceLayers.push_back(layer);
        }
    }
    if (out.layerRoots.size() != surfaceLayers.size())
        return fullFallback("layer roots diverged from the layer list");

    // Validate the slice boundaries and the stored root order.
    if (out.layerRoots[0].nodeIndex != 0) return fullFallback("first root not at zero");
    for (size_t r = 0; r < out.layerRoots.size(); ++r) {
        if (out.layerRoots[r].layerId != surfaceLayers[r]->id())
            return fullFallback("root order diverged from the layer list");
        if (r > 0 && out.layerRoots[r].nodeIndex <= out.layerRoots[r - 1].nodeIndex)
            return fullFallback("non-monotonic layer slice boundary");
        if (out.layerRoots[r].nodeIndex >= out.nodes.size())
            return fullFallback("layer root past the node vector");
    }

    size_t dirtyRoot = out.layerRoots.size();
    for (size_t r = 0; r < out.layerRoots.size(); ++r) {
        if (out.layerRoots[r].layerId == dirty.layer) {
            dirtyRoot = r;
            break;
        }
    }
    if (dirtyRoot == out.layerRoots.size())
        return fullFallback("dirty layer is not in the table");
    const size_t layerStart = out.layerRoots[dirtyRoot].nodeIndex;
    const size_t layerEnd = (dirtyRoot + 1 < out.layerRoots.size())
        ? out.layerRoots[dirtyRoot + 1].nodeIndex
        : out.nodes.size();
    const size_t oldSliceNodes = layerEnd - layerStart;
    if (layerStart >= maxNodes) return fullFallback("node cap already reached");
    const size_t layerBudget = maxNodes - layerStart;

    // Build the new slice away from the table first: a slice that exceeds the
    // global cap or prunes must fall back, and building in place would already
    // have destroyed the reusable base.
    std::vector<OctreeRaymarchNode> slice;
    slice.reserve(std::max<size_t>(oldSliceNodes, 1024));
    LayerSliceStats stats;
    const auto sliceBuildStart = std::chrono::steady_clock::now();
    if (!buildRaymarchLayerSlice(slice, layerStart, layerBudget, *surfaceLayers[dirtyRoot],
                                 false, stats)) {
        return fullFallback("dirty layer has no surface root");
    }
    if (stats.prunedChildren != 0)
        return fullFallback("dirty slice hit the layer budget");
    if (stats.nodesAdded > layerBudget)
        return fullFallback("dirty slice exceeds the node cap");
    const size_t newTotal = out.nodes.size() - oldSliceNodes + stats.nodesAdded;
    if (newTotal > maxNodes) return fullFallback("spliced table exceeds the node cap");
    const double sliceBuildMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - sliceBuildStart).count();

    const auto spliceStart = std::chrono::steady_clock::now();

    const int32_t delta = static_cast<int32_t>(stats.nodesAdded) -
                          static_cast<int32_t>(oldSliceNodes);
    if (delta == 0) {
        std::copy(slice.begin(), slice.end(), out.nodes.begin() +
                  static_cast<std::ptrdiff_t>(layerStart));
    } else {
        out.nodes.erase(out.nodes.begin() + static_cast<std::ptrdiff_t>(layerStart),
                        out.nodes.begin() + static_cast<std::ptrdiff_t>(layerEnd));
        out.nodes.insert(out.nodes.begin() + static_cast<std::ptrdiff_t>(layerStart),
                         slice.begin(), slice.end());
        // Every stored node after the slice moved by `delta`. Child bases are
        // absolute indices (meta.y); a node with an empty child mask keeps
        // meta.y = 0 by contract and must NOT be shifted.
        for (size_t i = layerStart + stats.nodesAdded; i < out.nodes.size(); ++i) {
            const uint32_t mask =
                static_cast<uint32_t>(out.nodes[i].hsv1.w + 0.5f);
            if (mask != 0) out.nodes[i].meta.y += delta;
        }
        // The following layer roots address their slices by absolute index.
        for (size_t r = dirtyRoot + 1; r < out.layerRoots.size(); ++r) {
            out.layerRoots[r].nodeIndex = static_cast<uint32_t>(
                static_cast<int32_t>(out.layerRoots[r].nodeIndex) + delta);
        }
    }
    out.layerRoots[dirtyRoot] = stats.root;
    if (out.layerProceduralBrushes.size() == out.layerRoots.size())
        out.layerProceduralBrushes[dirtyRoot] =
            proceduralBrushBases(stats.proceduralBrushMask);
    if (out.layerBrushIndices.size() == out.layerRoots.size())
        out.layerBrushIndices[dirtyRoot] =
            referencedBrushIndices(stats.proceduralBrushMask,
                                   stats.loadedBrushMask);
    out.rebuildActiveProceduralBrushes();

    const double spliceMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - spliceStart).count();
    const double sliceMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - started).count();

    // Correctness harness: rebuild the whole table from scratch and compare
    // the exact uploaded bytes. Off by default (it costs a second full walk).
    const bool verify = std::getenv("VULKAN_RAYMARCH_VERIFY") != nullptr;
    if (verify) {
        OctreeRaymarchTable reference;
        reference.clear();
        reference.incrementalSafe = false;
        const bool fullOk = buildRaymarchTable(reference, maxNodes);
        bool same = fullOk && reference.nodes.size() == out.nodes.size() &&
                    reference.layerRoots.size() == out.layerRoots.size();
        size_t firstDiff = 0;
        if (same && !out.nodes.empty()) {
            same = std::memcmp(reference.nodes.data(), out.nodes.data(),
                               out.nodes.size() * sizeof(OctreeRaymarchNode)) == 0;
            if (!same) {
                while (firstDiff < out.nodes.size() &&
                       std::memcmp(&reference.nodes[firstDiff], &out.nodes[firstDiff],
                                   sizeof(OctreeRaymarchNode)) == 0) {
                    ++firstDiff;
                }
            }
        }
        if (same && !out.layerRoots.empty()) {
            same = std::memcmp(reference.layerRoots.data(), out.layerRoots.data(),
                               out.layerRoots.size() * sizeof(OctreeRaymarchRoot)) == 0;
        }
        if (!same) {
            std::cerr << "[LocalScene] SDF raymarch incremental VERIFY FAILED"
                      << " (layer " << dirty.layer << ", first differing node "
                      << firstDiff << "); publishing the full rebuild" << std::endl;
            out = std::move(reference);
            return RaymarchBuildMode::Full;
        }
        std::cout << "[LocalScene] SDF raymarch incremental VERIFY MATCH hash "
                  << octreeRaymarchTableHash(out) << std::endl;
    }

    std::cout << "[LocalScene] SDF raymarch incremental: layer " << dirty.layer
              << " '" << surfaceLayers[dirtyRoot]->name() << "' slice " << oldSliceNodes
              << " -> " << stats.nodesAdded << " nodes (base " << layerStart
              << ", total " << out.nodes.size() << ", build "
              << sliceBuildMs << " ms, splice " << spliceMs << " ms, total "
              << sliceMs << " ms";
    if (std::getenv("VULKAN_RAYMARCH_VERIFY") != nullptr) {
        std::cout << " hash " << octreeRaymarchTableHash(out);
    }
    std::cout << std::endl;
    return RaymarchBuildMode::Incremental;
}

void LocalScene::requestSDFCubes(Layer& layer, OctreeNodeData &data, const SdfCubeCallback& callback, ThreadPool* poolOverride) {
    std::shared_ptr<Octree> tree = layer.octreeRef();
    if (!tree) return;

    // Walk starts AT the chunk node (not the whole tree): only this chunk's
    // subtree is visited, so the whole-tree inSubtree filter is no longer needed.
    {
        std::optional<std::shared_lock<std::shared_mutex>> lock;
        if (gThreadLockedTree != tree.get())
            lock.emplace(tree->treeMutex);
        IteratorHandler handler;
        ThreadPool& pool = (poolOverride != nullptr) ? *poolOverride : tree->threadPool;
        handler.iterateMultiThreaded(*tree, data, pool,
        [&data, &callback](const Octree &treeRef, OctreeNodeData &params) {
            if (params.node->getType() != SpaceType::Surface) {
                return true;  // descend through non-surface cells toward the chunk
            }

            // SDF debug cubes live at lod==1 (the same rung the solid ladder uses).
            // Emit every lod==1 surface node; the lod==1 filter above selects exactly
            // the right cells within this chunk's subtree.
            if (params.node->getLod() == 1u) {
                std::array<float, 8> sdf;
                for (size_t i = 0; i < 8; ++i) sdf[i] = params.node->sdfData()[i];
                callback(params.cube, sdf, 1u, params.node->version,
                         reinterpret_cast<uintptr_t>(params.node),
                         static_cast<uint32_t>(params.node->getBrush()));
            }
            // Keep descending so finer SDF nodes (also at lod==1 in deeper chunks)
            // are visited; the lod==1 filter above selects exactly the right cells.
            return params.node->getLod() > 1u;
        },
        [](const Octree &treeRef, OctreeNodeData &params, uint8_t order[8]) {
            for (int i = 0; i < 8; ++i) order[i] = i;
        },
        [](const Octree &treeRef, OctreeNodeData &params) {
            return params.node ? params.node->chunkLod > 0 : false;
        }
        );
    }
}

void LocalScene::requestBoundingBoxes(Layer& layer, OctreeNodeData &data, const BBoxCallback& callback, ThreadPool* poolOverride) {
    std::shared_ptr<Octree> tree = layer.octreeRef();
    if (!tree) return;

    // Walk starts AT the chunk node (not the whole tree): only this chunk's
    // subtree is visited, so the whole-tree inSubtree filter is no longer needed.
    {
        std::optional<std::shared_lock<std::shared_mutex>> lock;
        if (gThreadLockedTree != tree.get())
            lock.emplace(tree->treeMutex);
        IteratorHandler handler;
        ThreadPool& pool = (poolOverride != nullptr) ? *poolOverride : tree->threadPool;
        handler.iterateMultiThreaded(*tree, data, pool,
        [&data, &callback](const Octree &treeRef, OctreeNodeData &params) {
            if (params.node->getType() != SpaceType::Surface) {
                return true;  // descend through non-surface cells toward the chunk
            }

            // Emit every surface node whose ladder level matches the CHUNK's LoD
            // (node.lod == chunk.chunkLod), so the overlay shows all node boxes at
            // the chunk's current resolution instead of a single chunk-sized box.
            if (params.node->getLod() == data.node->getChunkLod()) {
                callback(params.cube);
            }
            // Keep descending so finer nodes (also at lod==chunkLod deeper in) are
            // visited; the equality filter above selects exactly the right cells.
            return true;
        },
        [](const Octree &treeRef, OctreeNodeData &params, uint8_t order[8]) {
            for (int i = 0; i < 8; ++i) order[i] = i;
        },
        [](const Octree &treeRef, OctreeNodeData &params) {
            return params.node ? params.node->chunkLod > 0 : false;
        }
        );
    }
}

bool LocalScene::isNodeUpToDate(Layer& layer, OctreeNodeData &data, uint version) {
    (void)layer;
    return data.node->version >= version;
}

void LocalScene::noteDeletedNode(uintptr_t nodeId) {
    std::lock_guard<std::mutex> lock(emittedMutex_);
    emittedVersion_.erase(nodeId);
}

int LocalScene::maxChunkLod(const Layer& layer, float minSize) const {    // The number of LoD levels a chunk can hold above its tessellation
    // frontier before reaching the chunk-size boundary, clamped to the
    // ladder the tree actually provides: the root carries the highest
    // chunkLod, and its mesh is the far-distance fallback, so levels beyond
    // it are never drawn. The root's chunkLod is stored +1 shifted (uint8,
    // 0 = unset), so decode it back to the 0-based level count here.
    const Octree* tree = layer.octree();
    if (!tree) return 0;
    int rootChunkLod = -1;
    if (tree->root) {
        const int stored = tree->root->getChunkLod();
        rootChunkLod = stored > 0 ? stored - 1 : -1;
    }
    return std::max(0, std::min(tree->heightRootToChunk(0, minSize), rootChunkLod));
}

glm::vec3 LocalScene::lodRootMin(const Layer& layer) const {
    const Octree* tree = layer.octree();
    if (!tree) return glm::vec3(0.0f);
    return tree->getMin();
}

void LocalScene::loadScene(SceneContentBuilder& callback, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers) {
    bumpChunkContentEpoch();
    shutdownChunkResidency();
    std::cout << "LocalScene::loadScene() layers=" << layerCount() << std::endl;
    // A forest build from a previous load must not stamp into octrees this load
    // (or its loader) is about to reset.
    stopSceneForestDrain();
    clearPendingEnvironment();
    auto startTime = std::chrono::steady_clock::now();
    std::vector<Octree*> octrees;
    std::vector<SceneContentBuilder::SceneLayerInfo> layerInfos;
    {
        std::lock_guard<std::mutex> lock(layersMutex_);
        octrees.reserve(layers_.size());
        layerInfos.reserve(layers_.size());
        for (auto& l : layers_) {
            octrees.push_back(l->octree());
            layerInfos.push_back({l->id(), l->name()});
        }
    }
    // Pad handler vectors to the layer count so the loader can index freely.
    if (updateHandlers.size() < octrees.size()) updateHandlers.resize(octrees.size());
    if (deleteHandlers.size() < octrees.size()) deleteHandlers.resize(octrees.size());
    callback.setSceneLayers(layerInfos);
    callback.loadScene(octrees, updateHandlers, deleteHandlers);
    // Attach the loader-baked impostor assets once the layer list is final.
    // The layer's octree is already built; the asset only feeds the far LOD
    // billboards and the nearest-instance distance used to reveal real trees.
    for (const auto& binding : callback.layerImpostors()) {
        if (!binding.impostor) continue;
        std::shared_ptr<Layer> layer;
        {
            std::lock_guard<std::mutex> lock(layersMutex_);
            if (binding.layerIndex < layers_.size())
                layer = layers_[binding.layerIndex];
        }
        if (layer) layer->setImpostor(binding.impostor);
    }
    // Attach the loader-baked instanced foliage after the layer list is final.
    for (const auto& binding : callback.layerFoliage()) {
        if (!binding.foliage) continue;
        std::shared_ptr<Layer> layer;
        {
            std::lock_guard<std::mutex> lock(layersMutex_);
            if (binding.layerIndex < layers_.size())
                layer = layers_[binding.layerIndex];
        }
        if (layer) layer->setFoliage(binding.foliage);
    }
    // Scene-local forest (Lisbon/Madeira): the loader returns while the far
    // families still stamp. Take its build and drain the finished units on a
    // scene-owned thread, attaching them to the layers by octree identity. This
    // is the host-side late binding: no loader local, no detached `this`, and
    // the loader stays free of Layer access.
    bool forestDraining = false;
    if (auto* late = dynamic_cast<sceneforest::SceneForestLateBinding*>(&callback)) {
        std::shared_ptr<sceneforest::SceneForestBuild> build =
            late->takePendingSceneForest();
        forestDraining = build != nullptr;
        startSceneForestDrain(std::move(build));
    }
    verifySceneRootBudget();
    auto endTime = std::chrono::steady_clock::now();
    double elapsed = std::chrono::duration<double>(endTime - startTime).count();
    if (forestDraining) {
        std::cout << "LocalScene::loadScene: scene forest still building; the "
                     "far units attach as they finish"
                  << std::endl;
    }
    std::cout << "LocalScene::loadScene Ok! " << std::to_string(elapsed) << "s"  << std::endl;
}

void LocalScene::startSceneForestDrain(
    std::shared_ptr<sceneforest::SceneForestBuild> build) {
    if (!build) return;
    std::lock_guard<std::mutex> joinLock(sceneForestJoinMutex_);
    {
        std::lock_guard<std::mutex> lock(sceneForestMutex_);
        sceneForest_ = build;
    }
    // A previous drain must be gone before a new thread starts (loadScene
    // already called stopSceneForestDrain, this keeps the invariant local).
    if (sceneForestThread_.joinable()) sceneForestThread_.join();
    sceneForestThread_ = std::thread(
        [this, build]() { drainSceneForest(build); });
    std::cout << "[LocalScene] scene forest late binding: "
              << build->logName()
              << " drain started; near unit attaches as soon as it finishes"
              << std::endl;
}

bool LocalScene::attachSceneForestUnit(
    const std::shared_ptr<sceneforest::SceneForestBuild>& build, size_t slot,
    const std::shared_ptr<const LayerImpostor>& impostor,
    const std::shared_ptr<const LayerFoliage>& foliage) {
    if (!build || slot >= sceneforest::kLayerCount) return false;
    if (!impostor && !foliage) return false;
    Octree* target = build->targets()[slot];
    if (target == nullptr) return false;
    // Resolve by octree identity, not by position or id: a layer removed or a
    // scene reloaded after loadScene() must not receive a late unit. Removed
    // layers are retired (the octree stays alive), so the comparison is safe.
    std::shared_ptr<Layer> layer;
    {
        std::lock_guard<std::mutex> lock(layersMutex_);
        for (const auto& candidate : layers_) {
            if (candidate && candidate->octree() == target) {
                layer = candidate;
                break;
            }
        }
    }
    if (!layer) {
        std::cerr << "[LocalScene] scene forest unit " << slot
                  << " dropped: its layer is no longer in the scene" << std::endl;
        return false;
    }
    // Same attach order as the synchronous path (and as GlobalTrees): the
    // Layer setters are mutex-protected, so the render thread's per-frame asset
    // sync sees either the old or the new asset. Enabled() is left untouched:
    // scene-local forest layers are created enabled and the historical path
    // never toggled them.
    if (impostor) layer->setImpostor(impostor);
    if (foliage) layer->setFoliage(foliage);
    const double elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - build->startedAt()).count();
    std::cout << "[LocalScene] " << build->logName() << " unit " << slot
              << " ('" << layer->name() << "') attached at " << elapsedMs
              << " ms after build start" << std::endl;
    return true;
}

void LocalScene::drainSceneForest(
    std::shared_ptr<sceneforest::SceneForestBuild> build) {
    if (!build) return;
    std::vector<sceneforest::SceneForestBuild::CompletedUnit> held;
    // One early unit, then one batch: every attach flips the layer's impostor
    // bit in the raymarch layer signature and costs a full table revision plus
    // a leaf-card buffer rebuild, so the far content is one revision, not one
    // per family.
    std::array<bool, sceneforest::kLayerCount> attached{};
    auto attach = [this, &build, &attached](
                      size_t slot,
                      const std::shared_ptr<const LayerImpostor>& impostor,
                      const std::shared_ptr<const LayerFoliage>& foliage) {
        if (slot >= attached.size() || attached[slot]) return;
        if (!impostor && !foliage) return;
        if (attachSceneForestUnit(build, slot, impostor, foliage))
            attached[slot] = true;
    };
    bool nearAttached = false;
    for (;;) {
        build->waitForUnit();
        for (auto& unit : build->takeCompleted())
            held.push_back(std::move(unit));
        if (build->complete()) break;
        // Publish the first finished (nearest, thanks to the near-first order)
        // unit immediately, then hold the rest for the batch below.
        if (!nearAttached && !held.empty()) {
            attach(held.front().index, held.front().impostor,
                   held.front().foliage);
            held.erase(held.begin());
            nearAttached = true;
        }
    }
    for (const auto& unit : held)
        attach(unit.index, unit.impostor, unit.foliage);
    // Reconcile with the final snapshot: a unit whose completion callback never
    // ran (cancelled, or finished after the last queue drain) still gets
    // attached, so the settled state matches the synchronous path exactly.
    const sceneforest::Assets assets = build->finish();
    for (size_t slot = 0; slot < assets.impostors.size(); ++slot) {
        attach(slot, assets.impostors[slot], assets.foliage[slot]);
    }
    // One table revision for the whole late forest. The near unit already has
    // its cards/impostors; the SDF table waits for the batch so the rebuild
    // does not compete with the still-running stamp. Without this bump the
    // layer-list signature never changes and the table stays terrain-only.
    sceneForestRevision_.fetch_add(1, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(sceneForestMutex_);
        if (sceneForest_ == build) sceneForest_ = nullptr;
    }
    size_t attachedCount = 0;
    for (bool value : attached) attachedCount += value ? 1u : 0u;
    const double elapsedMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - build->startedAt()).count();
    std::cout << "[LocalScene] scene forest late binding complete at "
              << elapsedMs << " ms after build start (" << attachedCount
              << "/" << sceneforest::kLayerCount << " units attached)"
              << std::endl;
}

void LocalScene::stopSceneForestDrain() {
    std::lock_guard<std::mutex> joinLock(sceneForestJoinMutex_);
    std::shared_ptr<sceneforest::SceneForestBuild> build;
    {
        std::lock_guard<std::mutex> lock(sceneForestMutex_);
        build = std::move(sceneForest_);
        sceneForest_ = nullptr;
    }
    // Cancel first: the drain wakes on completion and returns, then the join
    // below cannot block on a unit that is still stamping.
    if (build) build->stop();
    if (sceneForestThread_.joinable()) sceneForestThread_.join();
}

void LocalScene::verifySceneRootBudget() const {
    // The raymarch table is built from the layers the full pass accepts: a
    // Solid/Water layer with an octree that is enabled or carries an impostor.
    // The check runs after loadScene() attached everything it could, so a
    // scene cannot add a root invisibly later (the late forest units only set
    // the already-eligible layers' impostors).
    size_t roots = 0;
    {
        std::lock_guard<std::mutex> lock(layersMutex_);
        for (const auto& layer : layers_) {
            if (!layer) continue;
            const LayerRendererType renderer = layer->renderer();
            if (renderer != LayerRendererType::Solid &&
                renderer != LayerRendererType::Water) {
                continue;
            }
            if (!layer->hasOctree()) continue;
            if (!layer->enabled() && !layer->impostor()) continue;
            ++roots;
        }
    }
    std::cout << "[LocalScene] raymarch root budget: " << roots << "/"
              << kSceneRootBudget << " eligible layer(s)" << std::endl;
    if (roots > kSceneRootBudget || roots > kRendererRootLimit) {
        std::cerr << "[LocalScene] ERROR: " << roots
                  << " layers would become raymarch roots, over the "
                  << kSceneRootBudget << "-root scene budget (renderer limit "
                  << kRendererRootLimit
                  << "); the root table is sized at compile time, so this scene "
                     "cannot render its tail. Remove or merge a layer, or raise "
                     "the loader budget and the renderer's SHADER_MAX_ROOTS "
                     "together."
                  << std::endl;
    } else if (roots * 100u >= kSceneRootBudget * 80u) {
        // T7: the root table has no headroom left. The next landmark would
        // exceed the compile-time array, so say it now instead of failing the
        // table publish later.
        std::cerr << "[LocalScene] WARNING: " << roots << "/"
                  << kSceneRootBudget
                  << " raymarch roots (>= 80% of the budget, renderer limit "
                  << kRendererRootLimit
                  << "); there is no headroom for another root layer. Raise "
                     "SHADER_MAX_ROOTS and kSceneRootBudget together before "
                     "adding a landmark."
                  << std::endl;
    }
}

void LocalScene::save(const std::string& filePath, const Settings* settings) {
    struct WholeTreeGuard {
        LocalScene* scene = nullptr;
        explicit WholeTreeGuard(LocalScene* s) : scene(s) {
            scene->beginWholeTreeOperation();
            scene->bumpChunkContentEpoch();
        }
        ~WholeTreeGuard() { scene->endWholeTreeOperation(); }
    } wholeTreeGuard(this);
    std::filesystem::path outPath(filePath);
    if (outPath.has_parent_path()) {
        std::filesystem::create_directories(outPath.parent_path());
    }

    std::ofstream file(filePath, std::ios::binary);
    if (!file) {
        std::cerr << "LocalScene::save() Error opening file: " << filePath << std::endl;
        return;
    }

    std::ostringstream raw;
    SceneBundleHeader header = {};
    std::memcpy(header.magic, kSceneBundleMagic, sizeof(header.magic));
    header.version = kSceneBundleVersion;
    header.hasSettings = settings ? 1u : 0u;
    raw.write(reinterpret_cast<const char*>(&header), sizeof(header));

    uint32_t layerCount = 0;
    std::vector<std::string> names;
    std::vector<uint8_t> renderers;
    std::vector<uint8_t> enabled;
    std::vector<Octree*> trees;
    std::vector<std::shared_ptr<Octree>> treeOwners;
    std::vector<Layer::Id> savedLayerIds;
    {
        std::lock_guard<std::mutex> lock(layersMutex_);
        for (auto& l : layers_) {
            if (!l || l->isGlobal()) continue; // rebuilt at startup
            names.push_back(l->name());
            savedLayerIds.push_back(l->id());
            renderers.push_back(static_cast<uint8_t>(l->renderer()));
            // Impostor atlases are CPU/GPU assets and are not serialized. Save
            // a layer that had one as enabled so a reloaded file shows its real
            // SDF instead of an invisible disabled layer.
            enabled.push_back((l->impostor() || l->enabled()) ? 1u : 0u);
            treeOwners.push_back(l->octreeRef());
            trees.push_back(l->octree());
        }
        layerCount = static_cast<uint32_t>(names.size());
    }
    // Hold every saved tree's shared lock for the complete serialization and
    // optional SDF compression walk. The gate provider also observes
    // wholeTreeOperationActive() and keeps page-out pending for this duration,
    // so no subtree can detach between layers or between snapshots/compression.
    std::vector<std::shared_lock<std::shared_mutex>> treeLocks;
    treeLocks.reserve(trees.size());
    for (Octree* tree : trees) {
        if (tree != nullptr) treeLocks.emplace_back(tree->treeMutex);
    }
    raw.write(reinterpret_cast<const char*>(&layerCount), sizeof(layerCount));
    for (uint32_t i = 0; i < layerCount; ++i) {
        uint32_t nlen = static_cast<uint32_t>(names[i].size());
        raw.write(reinterpret_cast<const char*>(&nlen), sizeof(nlen));
        if (nlen > 0) raw.write(names[i].data(), nlen);
        raw.write(reinterpret_cast<const char*>(&renderers[i]), sizeof(uint8_t));
        raw.write(reinterpret_cast<const char*>(&enabled[i]), sizeof(uint8_t));
        OctreeFile saver(trees[i], names[i].empty() ? ("layer" + std::to_string(i)) : names[i]);
        saver.writeToStream(raw);
    }

    // V4: scene-owned lights. V5 appends the complete weather/environment
    // document after the lights. Both are written before the raw Settings blob;
    // a V4 reader stops before the weather block, a V5 reader parses them in
    // this order.
    lights_.save(raw);
    environment_.save(raw);

    if (settings) {
        raw.write(reinterpret_cast<const char*>(settings), sizeof(Settings));
    }

    // V7 per-scene compression configuration and optional compressed layer
    // documents. Compression is opt-in per scene; when off only the config
    // block (with zero compressed layers) is appended.
    SdfCompressionConfig compression = sdfCompression();
    compression.sanitize();
    compression.write(raw);
    SdfCompressionStats compressionSummary;
    compressionSummary.sourceNodes = 0;
    compressionSummary.originalBytes = 0;
    compressionSummary.compressedBytes = 0;
    compressionSummary.compressionRatio = 1.0;
    std::vector<std::vector<uint8_t>> compressedLayerBytes;
    std::vector<Layer::Id> compressedDocumentIds;
    std::vector<SdfCompressedOctree> compressedDocuments;
    if (compression.enabled) {
        compressedLayerBytes.resize(layerCount);
        for (uint32_t i = 0; i < layerCount; ++i) {
            if (!trees[i] || !trees[i]->root) continue;
            SdfCompressedOctree doc = SdfCompressionEngine::compress(*trees[i], compression);
            std::string serializeError;
            if (!SdfCompressedSerializer::serialize(doc, compressedLayerBytes[i],
                                                    &serializeError)) {
                std::cerr << "[LocalScene::save] compression serialize warning for layer "
                          << i << ": " << serializeError << std::endl;
                compressedLayerBytes[i].clear();
                continue;
            }
            // Keep the same order as the non-empty serialized layer blocks
            // written below so the live document keeps its Layer::Id.
            compressedDocumentIds.push_back(savedLayerIds[i]);
            compressedDocuments.push_back(doc);
            compressionSummary.sourceNodes += doc.stats.sourceNodes;
            compressionSummary.surfaceSourceNodes += doc.stats.surfaceSourceNodes;
            compressionSummary.originalBytes += doc.stats.originalBytes;
            compressionSummary.compressedBytes += doc.stats.compressedBytes;
            compressionSummary.uniqueTemplates += doc.stats.uniqueTemplates;
            compressionSummary.compressedInstances += doc.stats.compressedInstances;
            compressionSummary.maxSdfError = std::max(compressionSummary.maxSdfError,
                                                      doc.stats.maxSdfError);
            compressionSummary.rmsSdfError = std::max(compressionSummary.rmsSdfError,
                                                      doc.stats.rmsSdfError);
            compressionSummary.maxSurfaceDisplacement = std::max(
                compressionSummary.maxSurfaceDisplacement, doc.stats.maxSurfaceDisplacement);
            compressionSummary.maxNormalDeviationDegrees = std::max(
                compressionSummary.maxNormalDeviationDegrees, doc.stats.maxNormalDeviationDegrees);
        }
        if (compressionSummary.compressedBytes > 0u) {
            compressionSummary.compressionRatio =
                static_cast<double>(compressionSummary.originalBytes) /
                static_cast<double>(compressionSummary.compressedBytes);
        }
    }
    setSdfCompressionStats(compressionSummary);
    uint32_t compressedLayerCount = 0;
    for (const auto& bytes : compressedLayerBytes)
        if (!bytes.empty()) ++compressedLayerCount;
    raw.write(reinterpret_cast<const char*>(&compressedLayerCount),
              sizeof(compressedLayerCount));
    for (uint32_t i = 0; i < compressedLayerBytes.size(); ++i) {
        if (compressedLayerBytes[i].empty()) continue;
        const uint64_t byteCount = compressedLayerBytes[i].size();
        raw.write(reinterpret_cast<const char*>(&i), sizeof(i));
        raw.write(reinterpret_cast<const char*>(&byteCount), sizeof(byteCount));
        raw.write(reinterpret_cast<const char*>(compressedLayerBytes[i].data()),
                  static_cast<std::streamsize>(byteCount));
    }
    if (compression.enabled && !compressedDocuments.empty()) {
        setCompressedLayerDocuments(std::move(compressedDocumentIds),
                                    std::move(compressedDocuments));
    } else {
        clearCompressedLayerDocuments();
    }

    // V8: surface-effect store document (always written; empty means no
    // effects). The JSON is already validated by SurfaceEffectStore before
    // reaching here, so the bundle just stores the exact bytes.
    const uint64_t surfaceEffectBytes =
        static_cast<uint64_t>(surfaceEffectDocument_.size());
    raw.write(reinterpret_cast<const char*>(&surfaceEffectBytes),
              sizeof(surfaceEffectBytes));
    if (surfaceEffectBytes > 0u)
        raw.write(surfaceEffectDocument_.data(),
                  static_cast<std::streamsize>(surfaceEffectBytes));

    std::istringstream input(raw.str());
    gzipCompressToOfstream(input, file);
    file.close();

    std::cout << "LocalScene::save('" << filePath << "') Ok! layers=" << layerCount
              << " lights=" << lights_.size()
              << " weather=" << (environment_.initialized ? 1 : 0)
              << std::endl;
}

void LocalScene::load(const std::string& filePath, Settings* settings) {
    bumpChunkContentEpoch();
    // A bundle load replaces the scene layers; stop residency pager workers
    // and clear callbacks before old octrees/layers are replaced.
    shutdownChunkResidency();
    // A bundle load replaces the scene layers; a running scene forest would
    // stamp octrees that are no longer in the scene.
    stopSceneForestDrain();
    clearPendingEnvironment();
    clearCompressedLayerDocuments();
    {
        std::lock_guard<std::mutex> lock(pendingEnvironmentMutex_);
        pendingLoadedSurfaceEffectDocument_.clear();
        hasPendingLoadedSurfaceEffectDocument_ = false;
    }
    std::ifstream file(filePath, std::ios::binary);
    if (!file) {
        std::cerr << "LocalScene::load() Error opening file: " << filePath << std::endl;
        return;
    }

    std::stringstream raw = gzipDecompressFromIfstream(file);

    SceneBundleHeader header = {};
    raw.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!raw || std::memcmp(header.magic, kSceneBundleMagic, sizeof(header.magic)) != 0) {
        std::cerr << "LocalScene::load() Invalid scene bundle: " << filePath << std::endl;
        return;
    }
    if (header.version != kSceneBundleVersionV1 &&
        header.version != kSceneBundleVersionV2 &&
        header.version != kSceneBundleVersionV3 &&
        header.version != kSceneBundleVersionV4 &&
        header.version != kSceneBundleVersionV5 &&
        header.version != kSceneBundleVersionV6 &&
        header.version != kSceneBundleVersionV7 &&
        header.version != kSceneBundleVersionV8 &&
        header.version != kSceneBundleVersionV9) {
        std::cerr << "LocalScene::load() Unsupported bundle version " << header.version << " in " << filePath << std::endl;
        return;
    }

    if (header.version < kSceneBundleVersionV7) {
        // Older bundles carry no compression selection: restore defaults so a
        // per-scene compression policy never leaks across scene loads.
        setSdfCompression(SdfCompressionConfig{});
        setSdfCompressionStats(SdfCompressionStats{});
    }

    if (header.version == kSceneBundleVersionV1) {
        // Legacy two-layer bundle: opaque + transparent, no layer metadata.
        std::lock_guard<std::mutex> lock(layersMutex_);
        while (layers_.size() < 2) {
            const Layer::Id id = nextLayerId_++;
            layers_.push_back(std::make_shared<Layer>(
                id, "Layer " + std::to_string(id), LayerRendererType::Solid,
                std::make_shared<Octree>(BoundingCube(glm::vec3(0.0f), 30.0f),
                                         glm::pow(2, 9),
                                         memoryBudgetController_)));
        }
        OctreeFile opaqueLoader(layers_[0]->octree(), "opaque");
        OctreeFile transparentLoader(layers_[1]->octree(), "transparent");
        opaqueLoader.readFromStream(raw);
        transparentLoader.readFromStream(raw);
    } else {
        uint32_t layerCount = 0;
        raw.read(reinterpret_cast<char*>(&layerCount), sizeof(layerCount));
        if (!raw || layerCount == 0 || layerCount > 64) {
            std::cerr << "LocalScene::load() Bad layer count " << layerCount << std::endl;
            return;
        }
        std::lock_guard<std::mutex> lock(layersMutex_);
        for (auto& l : layers_) {
            if (l && !l->isGlobal()) retiredLayers_.push_back(std::move(l));
        }
        // Keep the MyApp-owned globals; the saved file contains only per-scene
        // layers. Base ids 0..2 stay the default opaque/transparent/video
        // layers; saved extras are installed after the global tree range.
        std::vector<std::shared_ptr<Layer>> base;
        std::vector<std::shared_ptr<Layer>> extras;
        base.reserve(3);
        // A scene without the app-global forest (headless server) numbers saved
        // extras densely after the three default layers; a tab with globals
        // keeps 3..11 reserved for the shared trees.
        const Layer::Id firstExtraId = globalLayers_.empty()
            ? static_cast<Layer::Id>(3) : LAYER_TREES_LAST + 1;
        nextLayerId_ = firstExtraId;
        for (uint32_t i = 0; i < layerCount; ++i) {
            uint32_t nlen = 0;
            raw.read(reinterpret_cast<char*>(&nlen), sizeof(nlen));
            std::string name;
            if (nlen > 0 && nlen < 256) {
                name.resize(nlen);
                raw.read(name.data(), nlen);
            }
            uint8_t rend = 0, en = 1;
            raw.read(reinterpret_cast<char*>(&rend), sizeof(uint8_t));
            raw.read(reinterpret_cast<char*>(&en), sizeof(uint8_t));
            const std::string layerName =
                name.empty() ? ("Layer " + std::to_string(i)) : name;

            // Legacy (V2) bundles stored the nine Main tree layers at positions
            // 3..11. They are global now and rebuilt at startup; consume their
            // streams without installing scene-local duplicates. V3 bundles
            // never contain globals, so every file position is a real layer.
            if (header.version < kSceneBundleVersionV3 &&
                i >= static_cast<uint32_t>(LAYER_TREES) &&
                i <= static_cast<uint32_t>(LAYER_TREES_LAST)) {
                // Discard the stream without building an Octree (and its
                // thread pool): the forest is regenerated at startup.
                OctreeSerialized legacyHeader = {};
                size_t legacyNodes = 0;
                raw.read(reinterpret_cast<char*>(&legacyHeader),
                         sizeof(legacyHeader));
                raw.read(reinterpret_cast<char*>(&legacyNodes),
                         sizeof(legacyNodes));
                if (!raw) {
                    std::cerr << "LocalScene::load() truncated legacy tree layer"
                              << std::endl;
                    return;
                }
                raw.seekg(static_cast<std::streamoff>(
                              legacyNodes * sizeof(OctreeNodeSerialized)),
                          std::ios::cur);
                continue;
            }

            const int plantIndex = i < 3u ? -1
                : plantbiome::plantLayerIndexForName(layerName.c_str());
            const Layer::Id id = i < 3u
                ? static_cast<Layer::Id>(i)
                : (plantIndex >= 0
                       ? LAYER_PLANTS + static_cast<Layer::Id>(plantIndex)
                       : nextLayerId_++);
            // Keep the reserved plant range from colliding with later extras.
            if (plantIndex >= 0) {
                nextLayerId_ = std::max(nextLayerId_, id + 1);
            }
            const LayerRendererType rendererType =
                rend == 1 ? LayerRendererType::Water
                          : (rend == 2 ? LayerRendererType::Video
                                       : LayerRendererType::Solid);
            auto layer = std::make_shared<Layer>(
                id, layerName, rendererType,
                std::make_shared<Octree>(BoundingCube(glm::vec3(0.0f), 1.0f),
                                         1.0f, memoryBudgetController_));
            layer->setEnabled(en != 0);
            OctreeFile loader(layer->octree(), layerName);
            loader.readFromStream(raw);
            if (i < 3u) base.push_back(std::move(layer));
            else extras.push_back(std::move(layer));
        }

        layers_.clear();
        // A missing default layer (legacy/hand-written bundle) is recreated so
        // opaque/transparent/video lookups stay valid.
        for (size_t i = base.size(); i < 3u; ++i) {
            const Layer::Id id = static_cast<Layer::Id>(i);
            base.push_back(std::make_shared<Layer>(
                id, id == 0 ? "Opaque" : (id == 1 ? "Transparent" : "Video"),
                id == 1 ? LayerRendererType::Water
                        : (id == 2 ? LayerRendererType::Video
                                   : LayerRendererType::Solid),
                std::make_shared<Octree>(BoundingCube(glm::vec3(0.0f), 30.0f),
                                         std::pow(2, 9),
                                         memoryBudgetController_)));
        }
        for (auto& layer : base) layers_.push_back(std::move(layer));
        for (auto& layer : globalLayers_) layers_.push_back(layer);
        for (auto& layer : extras) layers_.push_back(std::move(layer));
        nextLayerId_ = std::max<Layer::Id>(nextLayerId_, firstExtraId);
    }

    // V4 light block (layers -> lights -> optional V5 weather -> Settings).
    // Older bundles do not contain it and keep the preset applied by
    // SceneManager::startLoad().
    if (header.version >= kSceneBundleVersionV4) {
        if (!lights_.load(raw)) {
            std::cerr << "LocalScene::load() invalid light block in "
                      << filePath << "; keeping preset lighting" << std::endl;
            // The light block is malformed; the remaining Settings blob cannot
            // be located safely, so stop here. Scene content (layers) loaded
            // above is still valid.
            file.close();
            return;
        }
    }

    std::unique_ptr<SceneEnvironment> loadedEnvironment;
    if (header.version >= kSceneBundleVersionV5) {
        loadedEnvironment = std::make_unique<SceneEnvironment>();
        if (!loadedEnvironment->load(raw)) {
            std::cerr << "LocalScene::load() invalid weather block in "
                      << filePath << "; keeping current scene weather" << std::endl;
            file.close();
            return;
        }
    }

    if (header.hasSettings != 0u) {
        // Settings grew over bundle versions (V6 appends ProceduralSdfSettings
        // after the original fields). Older bundles store a shorter raw
        // Settings blob at the end of the file: read what is available into a
        // zero/default-initialized struct so the existing prefix stays valid
        // and newly appended fields take their safe defaults.
        Settings loadedSettings = {};
        raw.read(reinterpret_cast<char*>(&loadedSettings), sizeof(Settings));
        const std::streamsize got = raw.gcount();
        raw.clear();
        if (got > 0 && settings) {
            *settings = loadedSettings;
        }
    }

    bool v7BlockParsed = false;
    if (header.version >= kSceneBundleVersionV7) {
        SdfCompressionConfig loadedConfig;
        if (!loadedConfig.read(raw)) {
            std::cerr << "[LocalScene::load] invalid compression config block in "
                      << filePath << "; keeping defaults/current config" << std::endl;
        } else {
            setSdfCompression(loadedConfig);
        }
        uint32_t compressedLayerCount = 0;
        raw.read(reinterpret_cast<char*>(&compressedLayerCount),
                 sizeof(compressedLayerCount));
        if (!raw || compressedLayerCount > 64u) {
            std::cerr << "[LocalScene::load] invalid compressed layer count in "
                      << filePath << "; keeping original octrees" << std::endl;
            raw.clear();
        } else {
            bool v7LayerStreamOk = true;
            SdfCompressionStats summary;
            std::vector<Layer::Id> importedIds;
            std::vector<SdfCompressedOctree> importedDocs;
            // savedLayerIds is scoped to the layer block above; re-derive the
            // mapping from the live scene's non-global layer order when the
            // layer list matches the saved stream. V7 always stores every
            // non-global layer, so the non-global layer order is the saved
            // index order.
            std::vector<Layer::Id> orderedLayerIds;
            {
                std::lock_guard<std::mutex> lock(layersMutex_);
                for (const auto& l : layers_) {
                    if (!l || l->isGlobal()) continue;
                    orderedLayerIds.push_back(l->id());
                }
            }
            for (uint32_t i = 0; i < compressedLayerCount; ++i) {
                uint32_t layerIndex = 0;
                uint64_t byteCount = 0;
                raw.read(reinterpret_cast<char*>(&layerIndex), sizeof(layerIndex));
                raw.read(reinterpret_cast<char*>(&byteCount), sizeof(byteCount));
                if (!raw || byteCount > (1ull << 30u)) {
                    std::cerr << "[LocalScene::load] truncated compressed layer block in "
                              << filePath << "; original octrees remain authoritative"
                              << std::endl;
                    raw.clear();
                    v7LayerStreamOk = false;
                    break;
                }
                std::vector<uint8_t> bytes(static_cast<size_t>(byteCount));
                if (byteCount > 0)
                    raw.read(reinterpret_cast<char*>(bytes.data()),
                             static_cast<std::streamsize>(byteCount));
                if (!raw) {
                    std::cerr << "[LocalScene::load] truncated compressed layer bytes in "
                              << filePath << std::endl;
                    raw.clear();
                    v7LayerStreamOk = false;
                    break;
                }
                SdfCompressedOctree imported;
                std::string importError;
                if (!SdfCompressedSerializer::deserialize(bytes.data(), bytes.size(),
                                                          imported, &importError)) {
                    std::cerr << "[LocalScene::load] rejected compressed layer " << i
                              << " (layer " << layerIndex << "): " << importError
                              << "; falling back to original octree" << std::endl;
                    continue;
                }
                summary.sourceNodes += imported.stats.sourceNodes;
                summary.surfaceSourceNodes += imported.stats.surfaceSourceNodes;
                summary.originalBytes += imported.stats.originalBytes;
                summary.compressedBytes += imported.stats.compressedBytes;
                summary.uniqueTemplates += imported.stats.uniqueTemplates;
                summary.compressedInstances += imported.stats.compressedInstances;
                summary.maxSdfError = std::max(summary.maxSdfError,
                                               imported.stats.maxSdfError);
                summary.rmsSdfError = std::max(summary.rmsSdfError,
                                               imported.stats.rmsSdfError);
                if (layerIndex >= orderedLayerIds.size()) {
                    std::cerr << "[LocalScene::load] compressed layer " << i
                              << " references unknown layer " << layerIndex
                              << "; falling back to original octree" << std::endl;
                    continue;
                }
                importedIds.push_back(orderedLayerIds[layerIndex]);
                importedDocs.push_back(std::move(imported));
            }
            if (!importedDocs.empty())
                setCompressedLayerDocuments(std::move(importedIds),
                                            std::move(importedDocs));
            if (summary.compressedBytes > 0u) {
                summary.compressionRatio =
                    static_cast<double>(summary.originalBytes) /
                    static_cast<double>(summary.compressedBytes);
                setSdfCompressionStats(summary);
            }
            v7BlockParsed = v7LayerStreamOk;
        }
    }

    // V8 surface-effect document. A malformed or truncated V8 tail leaves the
    // scene layers/compression intact and resolves to no restored effects.
    if (header.version >= kSceneBundleVersionV8 && v7BlockParsed) {
        uint64_t byteCount = 0;
        raw.read(reinterpret_cast<char*>(&byteCount), sizeof(byteCount));
        if (!raw || byteCount > (16ull << 20u)) {
            std::cerr << "[LocalScene::load] invalid surface-effect block in "
                      << filePath << "; ignoring surface effects" << std::endl;
            raw.clear();
        } else {
            std::string document(static_cast<size_t>(byteCount), '\0');
            if (byteCount > 0)
                raw.read(document.data(), static_cast<std::streamsize>(byteCount));
            if (!raw) {
                std::cerr << "[LocalScene::load] truncated surface-effect block in "
                          << filePath << std::endl;
                raw.clear();
            } else {
                std::lock_guard<std::mutex> lock(pendingEnvironmentMutex_);
                pendingLoadedSurfaceEffectDocument_ = std::move(document);
                hasPendingLoadedSurfaceEffectDocument_ = true;
            }
        }
    } else if (header.version >= kSceneBundleVersionV8) {
        std::cerr << "[LocalScene::load] skipping surface-effect block after "
                  << "invalid V7 stream in " << filePath << std::endl;
    }

    if (loadedEnvironment) {
        std::lock_guard<std::mutex> lock(pendingEnvironmentMutex_);
        pendingEnvironment_ = std::move(loadedEnvironment);
    }

    file.close();
    std::cout << "LocalScene::load('" << filePath << "') Ok! layers=" << layerCount()
              << " lights=" << lights_.size()
              << " weather=" << (header.version >= kSceneBundleVersionV5 ? 1 : 0)
              << std::endl;
}

void LocalScene::clearPendingEnvironment() {
    std::lock_guard<std::mutex> lock(pendingEnvironmentMutex_);
    pendingEnvironment_.reset();
}

bool LocalScene::takeLoadedEnvironment(SceneEnvironment& out) {
    std::lock_guard<std::mutex> lock(pendingEnvironmentMutex_);
    if (!pendingEnvironment_) return false;
    out = std::move(*pendingEnvironment_);
    pendingEnvironment_.reset();
    return true;
}

bool LocalScene::takeLoadedSurfaceEffectDocument(std::string& out) {
    std::lock_guard<std::mutex> lock(pendingEnvironmentMutex_);
    if (!hasPendingLoadedSurfaceEffectDocument_) return false;
    out = std::move(pendingLoadedSurfaceEffectDocument_);
    pendingLoadedSurfaceEffectDocument_.clear();
    hasPendingLoadedSurfaceEffectDocument_ = false;
    return true;
}

static void notifyChunkNodes(OctreeNode* node, const BoundingCube& cube, uint level,
                             OctreeAllocator& allocator, Octree::OctreeNodeDataHandler updateHandler, Octree::OctreeNodeDataHandler deleteHandler) {
    if (!node) return;
    if (node->isChunk()) {
        updateHandler(OctreeNodeData(level, node, cube));
        return;
    }
    OctreeNode* children[8] = {};
    node->getChildren(allocator, children);
    for (int i = 0; i < 8; ++i) {
        if (children[i])
            notifyChunkNodes(children[i], cube.getChild(i), level + 1, allocator, updateHandler, deleteHandler);
    }
    (void)deleteHandler;
}

void LocalScene::load(const std::string& filePath, std::vector<Octree::OctreeNodeDataHandler> updateHandlers, std::vector<Octree::OctreeNodeDataHandler> deleteHandlers, Settings* settings) {
    load(filePath, settings);
    std::lock_guard<std::mutex> lock(layersMutex_);
    if (updateHandlers.size() < layers_.size()) updateHandlers.resize(layers_.size());
    if (deleteHandlers.size() < layers_.size()) deleteHandlers.resize(layers_.size());
    for (size_t i = 0; i < layers_.size(); ++i) {
        Octree* tree = layers_[i]->octree();
        if (tree && tree->root && tree->allocator && updateHandlers[i])
            notifyChunkNodes(tree->root, *tree, 0, *tree->allocator, updateHandlers[i], deleteHandlers[i]);
    }
}

void LocalScene::reemitLayer(Layer& layer, const Octree::OctreeNodeDataHandler& updateHandler) {
    if (!updateHandler) return;
    // Hold the octree alive for the whole walk so a concurrent removeLayer
    // cannot free it mid-traversal; take the tree's shared lock so a
    // concurrent brush apply (unique lock) cannot mutate nodes under us.
    std::shared_ptr<Octree> tree = layer.octreeRef();
    if (!tree || !tree->root || !tree->allocator) return;
    Octree::OctreeNodeDataHandler noop;
    {
        std::optional<std::shared_lock<std::shared_mutex>> treeLock;
        if (gThreadLockedTree != tree.get())
            treeLock.emplace(tree->treeMutex);
        notifyChunkNodes(tree->root, *tree, 0, *tree->allocator, updateHandler, noop);
    }
}

void LocalScene::withLayerTreeReadLock(Layer& layer,
                                       const std::function<void()>& fn) {
    if (!fn) return;
    std::shared_ptr<Octree> tree = layer.octreeRef();
    if (!tree) return;
    const Octree* previous = gThreadLockedTree;
    if (previous == tree.get()) {
        fn();
        return;
    }
    std::shared_lock<std::shared_mutex> treeLock(tree->treeMutex);
    gThreadLockedTree = tree.get();
    try {
        fn();
    } catch (...) {
        gThreadLockedTree = previous;
        throw;
    }
    gThreadLockedTree = previous;
}

void LocalScene::invalidateTessellationCache(Layer& layer) {
    (void)layer;
    // buildChunkTopology skips nodes whose version matches this cache. After the
    // GPU slots for a layer are freed (disable / renderer switch), a re-emit
    // must re-tessellate even though octree versions are unchanged. The map
    // is keyed by node address only, so clear it wholesale; the next dispatch
    // of the re-enabled layer rebuilds exactly its own entries.
    std::lock_guard<std::mutex> lock(emittedMutex_);
    emittedVersion_.clear();
}

void LocalScene::invalidateTessellationCacheForAllLayers() {
    std::lock_guard<std::mutex> lock(emittedMutex_);
    emittedVersion_.clear();
}
