# `src/world/trees/document/`

Vulkan-free authored tree asset documents (`.vktree` v3 with transparent v1/v2
and versionless migration; `.vkfoliage` stays v2 with transparent v1
migration).

| File | Purpose |
|---|---|
| `FoliageDocument.hpp/.cpp` | `.vkfoliage` v2 (`vulkan-foliage`): complete `tree::FoliageParameters` including botanical morphology, inner/outer/sun/shadow densities, multi-tone palette and seasonal scales; v1 documents load with neutral defaults; validation, deterministic JSON, atomic save/load. The sidecar has no semantic wood/bark binding and is not modified by `.vktree` v3. |
| `TreeDocument.hpp/.cpp` | `.vktree` v3 (`vulkan-tree`): tree identity/layer/family/world height/materials/impostor, referenced `.vkfoliage`, complete `TreeParameters` plus inline six-slot semantic `parameters.materials` (`trunkBark`, `branchBark`, `rootBark`, `exposedRoot`, `deadwood`, `detailWood`), authored skeleton (`nodes` with dead/broken flags, `clusters` with age/sun/season/shape/color, `roots`, `features`, `cavities`, `detailSegments`, `botanical` summary), optional `.vkmodel` path. The v3 writer always emits the `materials` object with all six string properties (empty slots as `""`). Explicit v1/v2 and missing-version legacy documents load with an empty binding, ignore any legacy `parameters.materials`, and canonicalize to v3 with six empty strings. `validate()` and the pre-write `saveToFile()` guard reject invalid/partial bindings without requiring material availability; `loadFromFile` resolves foliage without overwriting `parameters.materials`; `buildHandler`/`applyToHandler` restore a `TreeHandler` without running growth/botanical passes; `toModel` emits the precomputed procedural `.vkmodel` with legacy material indices/groups/cuts/feature proxies/LOD summaries/export metadata; `fromHandler` captures an authored snapshot from the Tree Lab or generator including its semantic binding. |
| `TreeDocumentLibrary.hpp/.cpp` | Recursive `assets/trees/**/*.vktree` discovery (`VULKAN_TREE_LIBRARY` override), duplicate-type rejection, lookup by tree type/layer name and path resolution. Loads mixed valid v1/v2/v3 documents transparently; the 159 committed production assets are v3 with authoritative semantic material bindings. |
| `TreeAssetBindingMigration.hpp/.cpp` | Explicit CPU-only v2→v3 asset migration subsystem (not part of legacy loading): authoritative catalogue discovery/verification for the 9 canonical and 150 validation-library assets, `BotanicalMaterialCatalog::defaultBinding()` derivation cross-checked against parameter constructors, deep parsed-JSON snapshot preservation, sidecar/model SHA-256 protection, deterministic dry-run/apply/manifest CLI, all-or-nothing preflight, backups/journal/recovery and rollback. |

Format and export details: [`docs/specs/tree-document.md`](../../../../docs/specs/tree-document.md)
and [`assets/trees/README.md`](../../../../assets/trees/README.md).
