# `src/geometry/clothing/`

Vulkan-free SDF-first garment geometry layer built on the existing
`CharacterPrimitive`, `CharacterSweepSample` and `CharacterSdfModel`
infrastructure. It compiles reusable garment components into immutable
content-hashed SDF templates, fits them to body measurements, reports/repairs
clearance, skins them with the existing skeleton and packs the existing compact
GPU word format.

| File | Purpose |
|---|---|
| `GarmentGeometryBuilder.*` | Compiles garment definitions/components into `CharacterPrimitive` records and `CharacterSdfModel` fields (torso/sleeve/leg shells with local-profile swept cavities, collar/cuff/cuff-hem/hood/pockets/buttons/zippers/seams/panels/folds/pleats/drawstrings/footwear, detail LOD filtering). Torso/limb envelopes use calibrated anatomical margins and clamp slim design scales to the body envelope; cuffs/hems orient along the parent axis; pockets/mirrored details follow the fitted shell/leg surface; footwear uses the foot coordinate frame. |
| `GarmentGeometryTemplate.*` | Immutable compiled garment template: primitives, component/material/binding metadata, bounds, SDF evaluation/normals, GPU word packing and content hash. |
| `GarmentGeometryLibrary.*` | Content-hashed immutable template library with reference counting/reuse and `GeometryTemplateKey` resolution. |
| `GarmentBodyFitter.*` | Measurement extraction, fit-resolution/overrides, fitting, clearance analysis, penetration correction and inner-layer clearance accounting. |
| `GarmentClearanceReport.*` | Per-region clearance/fabric-thickness/penetration report. |
| `GarmentDeformer.*`, `GarmentDeformationStats.hpp` | Skeleton pose skinning (blended bone transforms, volume compensation, incremental dirty-component updates) and local body-clearance correction. Shared sweep cavities follow the fitted outer profile; correction accepts the published character `CharacterSdfModel`, skips unchanged poses/groups, expands only major shell-sweep station radii radially, and reuses cached corrected geometry. |

Geometry never includes app/UI/render/world headers. See `API.md` and
`docs/clothes_lab_geometry_engine.tex`, `docs/clothes_lab_body_fitting.tex`,
`docs/clothes_lab_animation_integration.tex` and
`docs/clothes_lab_runtime_validation_closure.tex`.
