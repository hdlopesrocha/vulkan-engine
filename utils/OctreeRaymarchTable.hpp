#pragma once

#include <cstdint>
#include <vector>

#include "OctreeRaymarchNode.hpp"
#include "OctreeRaymarchRoot.hpp"
#include "OctreeRaymarchPayload.hpp"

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
    //   bit2       QEF payload valid (RM_FLAG_QEF): OctreeRaymarchPayload[node]
    //              holds the QEF position/normal. Also written by the derive
    //              pass, in the same invocation as bit1.
    //   bits8..15  mask of surface children pruned by the node cap (per slot)
    //   bits16..31 two-bit SpaceType per child slot (non-surface leaves only)
    // meta.y is the stored-child base (NOT a SpaceType): all stored nodes are
    // Surface by construction, and their children are contiguous.
    static constexpr uint32_t FLAG_LEAF = 1u;
    static constexpr uint32_t FLAG_PAYLOAD = 1u << 1;
    static constexpr uint32_t FLAG_QEF = 1u << 2;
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
    // Monotonic revision. Bumped by the owner on every rebuild (including an
    // empty result) so stale per-slot uploads are cleared.
    uint64_t version = 0;
};
