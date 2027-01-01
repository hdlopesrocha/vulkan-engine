# `src/world/clothing/`

Vulkan-free outfit runtime that composes the core catalogue/fabric libraries
with the geometry fitter/deformer for one character body: equip/replace/remove
instances, layer-priority ordering and inner-layer clearance accounting,
per-instance fit/geometry/material edits, inter-garment validation, outfit
load/save conversion and per-frame skeleton deformation.

| File | Purpose |
|---|---|
| `OutfitRuntime.hpp/.cpp` | Owns fitted/posed garment templates, resolved material sets, deformation caches, compatibility/validation reports and layer adjustments. `deformOutfit(skeleton, pose, error, collisionBody)` accepts the optional published anatomy `CharacterSdfModel` for local clearance correction. |

See `API.md`, `src/core/clothing/README.md`,
`src/geometry/clothing/README.md`, `docs/clothes_lab_outfit_system.tex` and
`docs/clothes_lab_runtime_validation_closure.tex`.
