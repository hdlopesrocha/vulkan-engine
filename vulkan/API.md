# `vulkan/` API

Public draw-metadata records shared by the octree build, the streaming publishers and the renderer stack.

## Classes

This folder declares no classes.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `LavaAnchor` | `LavaAnchor.hpp` | `glm::vec3 position = glm::vec3(0.0f)`; `glm::vec3 normal = glm::vec3(0.0f, 1.0f, 0.0f)`; `float seed = 0.0f` | One lava/flame emitter sampled from a brush-4 chunk surface during the build. |
| `LoDMesh` | `LoDMesh.hpp` | `uint8_t lod`; `unsigned int version`; `float cellSize`; `glm::vec3 boundsMin`, `boundsMax`, `boundsBase`; `uint32_t gpuSlot = UINT32_MAX`, `gpuVertexCount`, `gpuIndexCount`, `gpuBaseVertex`, `gpuFirstIndex`; `std::vector<LavaAnchor> lavaAnchors`; `int32_t brushIndex`, `textureType` | Per-chunk draw metadata published by the octree build. `lod == 0` is a frontier chunk. |
| `PendingMeshData` | `PendingMeshData.hpp` | `Layer::Id layer`; `NodeID nid`; `LoDMesh lodMesh`; `OctreeNodeData nodeData`; `uint8_t _pad[7]` | One queued chunk publish. `nodeData` is the source node's world cube. |

`LodMesh.hpp` is an umbrella header that includes `LavaAnchor.hpp` and `LoDMesh.hpp`.

## Free functions

This folder declares no free functions.

## Contracts

- `LoDMesh` carries draw metadata and host-side material identity only: the GPU-resident build writes the Cartesian vertex/index stream directly into the renderer's packed pools (`gpuSlot`, `gpuBaseVertex`, `gpuFirstIndex`), and the host never receives that stream.
- `LavaAnchor` values are resolved on the CPU from the chunk node's SDF crossing; `SdfRenderer` derives flame scale and seed from its lava configuration.
- `PendingMeshData` is padded to a multiple of 8 bytes on purpose: an odd-sized value type makes the `std::unordered_map` in-place value slot smaller than `sizeof(PendingMeshData)` used by the generated move/copy constructor, which would read past the node and corrupt the adjacent heap chunk header.
- Subfolder headers follow the one-public-type-per-header rule in [`../docs/specs/coding-rules.md`](../docs/specs/coding-rules.md): `includes/debug/DebugMode.hpp` owns `DebugMode`, `renderer/sdf/SdfFrameSlot.hpp` owns `SdfFrameSlot`, `streaming/MPSCQueue.hpp` owns `streaming::MPSCQueue<T>` and `sync/Entry.hpp` owns `SubmissionTracker::Entry`.
- Related APIs: [`core/API.md`](core/API.md), [`pipeline/API.md`](pipeline/API.md), [`resources/API.md`](resources/API.md), [`streaming/API.md`](streaming/API.md), [`sync/API.md`](sync/API.md), [`ubo/API.md`](ubo/API.md), [`ssbo/API.md`](ssbo/API.md), [`includes/API.md`](includes/API.md), [`renderer/README.md`](renderer/README.md), and the octree design note [`../docs/handbook/chapters/geometry/09-octree-and-meshing.tex`](../docs/handbook/chapters/geometry/09-octree-and-meshing.tex).
