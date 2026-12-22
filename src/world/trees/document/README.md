# `src/world/trees/document/`

Vulkan-free authored tree asset documents.

| File | Purpose |
|---|---|
| `FoliageDocument.hpp/.cpp` | `.vkfoliage` v1 (`vulkan-foliage`): complete `tree::FoliageParameters`, validation, deterministic JSON, atomic save/load. |
| `TreeDocument.hpp/.cpp` | `.vktree` v1 (`vulkan-tree`): tree identity/layer/family/world height/trunk/placement materials/impostor, referenced `.vkfoliage`, complete `TreeParameters` (non-foliage), authored skeleton nodes and foliage clusters, optional generated `.vkmodel` path; `loadFromFile` resolves foliage, `applyToHandler`/`buildHandler` restore a `TreeHandler` without running the generator, `toModel` generates the procedural `.vkmodel`, `fromHandler` captures an authored snapshot from the Tree Lab. |
| `TreeDocumentLibrary.hpp/.cpp` | Recursive `assets/trees/**/*.vktree` discovery (`VULKAN_TREE_LIBRARY` override), duplicate-type rejection, lookup by tree type/layer name and path resolution. |

Format and scene integration: [`docs/specs/tree-document.md`](../../../../docs/specs/tree-document.md) and [`assets/trees/README.md`](../../../../assets/trees/README.md).
