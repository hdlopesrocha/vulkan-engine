#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/octree/raymarch/OctreeRaymarchNode.hpp"
#include "src/geometry/octree/raymarch/OctreeRaymarchRoot.hpp"

// CPU-side owner of one raymarch table revision. The owner (MyApp) rebuilds it
// on a debounce and hands it to OctreeRaymarchRenderer, which uploads the same
// revision into each frame slot exactly once (version match = already there).
class OctreeRaymarchTable {
public:
    // meta.w packing, shared with shaders/includes/octree/RaymarchNodeRecord.glsl:
    //   bit0       leaf (no children block)
    //   bit1       derived payload valid (RM_FLAG_PAYLOAD): meta.x = resolved
    //              material index, hsv1.z = 1/Lipschitz bound. Written by the
    //              renderer's once-per-revision OctreeDerive.comp pass.
    //   bits8..15  mask of surface children pruned by the node cap (per slot)
    //   bits16..31 two-bit SpaceType per child slot (non-surface leaves only)
    // meta.y is the stored-child base (NOT a SpaceType): all stored nodes are
    // Surface by construction, and their children are contiguous.
    static constexpr uint32_t FLAG_LEAF = 1u;
    static constexpr uint32_t FLAG_PAYLOAD = 1u << 1;
    static constexpr uint32_t PRUNED_CHILD_SHIFT = 8u;
    static constexpr uint32_t CHILD_TYPE_SHIFT = 16u;

    void clear();

    // Append one record and return its table index. Callers patch parent child
    // links by index afterwards: the vector may reallocate between appends.
    uint32_t append(const OctreeRaymarchNode& node);

    void setChild(uint32_t parent, int slot, int32_t child);
    void setPrunedChild(uint32_t parent, int slot);
    void setChildType(uint32_t parent, int slot, uint32_t type);

    std::vector<OctreeRaymarchNode> nodes;
    // Root entry per rendered layer (node index + stable Layer::Id + surface
    // AABB). The shader sorts the roots by AABB entry, marches them front to
    // back and clamps every later march to the nearest hit so far; the id
    // feeds the per-layer debug tint.
    std::vector<OctreeRaymarchRoot> layerRoots;
    // Host-only active procedural brush bases (MSB stripped), one sorted list
    // per layer root plus their sorted union, populated while building the
    // table from stored node brush indices. Also stores the raw signed brush
    // indices (-1 discard excluded) referenced by stored nodes so the CPU
    // active-material gate can inspect explicit Texture Mixer entries that
    // carry a procedural MSB even when the node brush itself is loaded. Used
    // by the CPU variant/relief gate instead of scanning every catalogue
    // profile. Never uploaded.
    std::vector<std::vector<uint32_t>> layerProceduralBrushes;
    std::vector<uint32_t> activeProceduralBrushes;
    std::vector<std::vector<int32_t>> layerBrushIndices;
    std::vector<int32_t> activeBrushIndices;
    void rebuildActiveProceduralBrushes();
    // Monotonic revision. Bumped by the owner on every rebuild (including an
    // empty result) so stale per-slot uploads are cleared.
    uint64_t version = 0;

    // ── Host-only build provenance (never uploaded) ──────────────────────
    // True when the last build used the plain global-budget pass without
    // pruning a single surface child. Only then is every layer slice
    // independent of the global cap, so LocalScene may rebuild one layer's
    // contiguous slice and splice it while reusing the other slices.
    bool incrementalSafe = false;
    // FNV-1a of the rendered layer list (ids, renderer kinds, enabled/
    // impostor gates, octree pointers). An incremental slice build requires
    // an exact match: a layer add/remove/replace invalidates the slices.
    uint64_t layerSignature = 0;
};

// Node-record patching helpers shared by the full table pass and the
// incremental slice builder. They operate on a plain node vector so a slice can
// be assembled away from the table before it is spliced in; the absolute
// child-base contract is identical to the member functions above.
namespace octree_raymarch {
void setChild(std::vector<OctreeRaymarchNode>& nodes, uint32_t parent, int slot,
              int32_t child);
void setPrunedChild(std::vector<OctreeRaymarchNode>& nodes, uint32_t parent,
                    int slot);
void setChildType(std::vector<OctreeRaymarchNode>& nodes, uint32_t parent,
                  int slot, uint32_t type);
} // namespace octree_raymarch

// Deterministic hash of the uploaded table bytes (node records + root entries).
// Used by the build log and by the incremental-vs-full verification path.
uint64_t octreeRaymarchTableHash(const OctreeRaymarchTable& table);
