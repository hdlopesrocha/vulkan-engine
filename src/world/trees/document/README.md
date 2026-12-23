# `src/world/trees/document/`

Vulkan-free authored tree asset documents (v2 with transparent v1 migration).

| File | Purpose |
|---|---|
| `FoliageDocument.hpp/.cpp` | `.vkfoliage` v2 (`vulkan-foliage`): complete `tree::FoliageParameters` including botanical morphology, inner/outer/sun/shadow densities, multi-tone palette and seasonal scales; v1 documents load with neutral defaults; validation, deterministic JSON, atomic save/load. |
| `TreeDocument.hpp/.cpp` | `.vktree` v2 (`vulkan-tree`): tree identity/layer/family/world height/materials/impostor, referenced `.vkfoliage`, complete `TreeParameters` (botanical/trunk/bark/root/feature/season data), authored skeleton (`nodes` with dead/broken flags, `clusters` with age/sun/season/shape/color, `roots`, `features`, `cavities`, `detailSegments`, `botanical` summary), optional `.vkmodel` path. `loadFromFile` resolves foliage; `buildHandler`/`applyToHandler` restore a `TreeHandler` without running growth/botanical passes; `toModel` emits the precomputed procedural `.vkmodel` with materials/groups/cuts/feature proxies/LOD summaries/export metadata; `fromHandler` captures an authored snapshot from the Tree Lab or generator. |
| `TreeDocumentLibrary.hpp/.cpp` | Recursive `assets/trees/**/*.vktree` discovery (`VULKAN_TREE_LIBRARY` override), duplicate-type rejection, lookup by tree type/layer name and path resolution. |

Format and export details: [`docs/specs/tree-document.md`](../../../../docs/specs/tree-document.md)
and [`assets/trees/README.md`](../../../../assets/trees/README.md).
