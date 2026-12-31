# `src/geometry/octree/raymarch/`

CPU-side flattened octree raymarch tables and dirty-region/build-mode records.

**API reference:** [API.md](API.md)
**Progressive Task D module:** [progressive/README.md](progressive/README.md) and [progressive/API.md](progressive/API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `OctreeRaymarchNode.hpp` | One flattened octree node consumed by the split SDF raymarch passes |
| `OctreeRaymarchRoot.hpp` | One rendered layer root: the node index the shader starts from plus the |
| `OctreeRaymarchTable.cpp` | Store `child` in `slot` of `parent`'s compact child header. |
| `OctreeRaymarchTable.hpp` | CPU-side owner of one raymarch table revision. The owner (MyApp) rebuilds it |
| `RaymarchBuildMode.hpp` | Which table/vegetation build path produced the published revision. |
| `RaymarchDirtyRegion.hpp` | One pending octree edit, recorded at the paint/apply funnel and consumed by |
| `progressive/gpu/` | Phase 6B Task F Vulkan-free CPU-to-GPU progressive streaming planner/mirror/coordinator (exact table-byte diff ranges, full-replacement fallback, bounded staging/batch budgets, atomic publication and retirement tokens); production renderer opt-in path is documented in `src/render/passes/octree/README.md` and [`progressive/gpu/README.md`](progressive/gpu/README.md). |
| `progressive/ProgressiveRaymarch*` | Phase 6B Task G host-side shader contract constants/status/result/validator for complete root/child graph, ABI and progressive table publication safety; documented in [`progressive/README.md`](progressive/README.md) and `docs/specs/progressive_raymarch_integration.md`. |
| `progressive/` | Vulkan-free Phase 6B Task D progressive LOD refinement and parent-to-child representation model: immutable `ProgressiveNodeSet`/`NodeSetDelta`, exact child validation, parent fallback policy, deterministic content versioning, last-valid controller, short-lock `Octree` value capture and CPU deterministic bridge/parity to the existing 96-byte `OctreeRaymarchTable`; see [`progressive/README.md`](progressive/README.md) and [`progressive/API.md`](progressive/API.md). |
