# `src/core/clothing/`

Vulkan-free Clothes Lab data layer: stable string/enum identifiers, procedural
garment definitions and component recipes, reusable catalogue entries, the
52-entry built-in catalogue, fabric/material profiles and pattern evaluators,
body measurements/fit parameters, `.vkclothing`/`.vkoutfit` JSON documents,
outfit libraries and validation reports, and the small Clothes Lab UI/inspection
enums and profiler.

| Group | Files | Purpose |
|---|---|---|
| Identifiers/enums | `GarmentCategory.*`, `GarmentSubcategory.*`, `GarmentLayer.*`, `GarmentComponentType.*`, `GarmentBodyRegion.*`, `GarmentFitProfile.*`, `GarmentDetailLod.*`, `GarmentFabricFamily.*`, `GarmentFabricPattern.*`, `OutfitCompatibilityStatus.*`, `ClothesLabLayerMode.*`, `ClothesLabDisplayMode.*`, `ClothesLabCameraView.*`, `ClothesLabAnimationPreset.*` | Stable append-only enum values and key/display/parse helpers. |
| Garment data | `GarmentDefinition.*`, `GarmentComponent.*`, `GarmentMaterialSlot.*`, `GarmentBoneBinding.*`, `GarmentInstanceConfig.*`, `GarmentMaterialOverride.*`, `GarmentCatalogueEntry.*`, `GarmentCatalogueFilter.hpp`, `GarmentCatalogue.*` | Authorable reusable garment recipes, component parameter maps, catalogue queries and the built-in catalogue. |
| Fit and measurements | `GarmentBodyMeasurements.*`, `GarmentFitParameters.*`, `ClothesLabGeometryControl.hpp`, `ClothesLabProfile.*` | Body landmark measurements, independent fit parameters, geometry-control descriptors and `ClothesLabProfiler`. |
| Fabric materials | `GarmentFabricProfile.*`, `GarmentFabricMaterial.*`, `GarmentFabricLibrary.*`, `GarmentMaterialSet.*`, `GarmentFabricGpuRecord.hpp`, `GarmentTextilePatternEvaluator.*` | 12 built-in fabric profiles, per-instance overrides, 96-byte GPU records and CPU pattern parity evaluator. |
| Documents and outfits | `GarmentDocument.*`, `OutfitDefinition.*`, `OutfitLibrary.*`, `OutfitValidationReport.*`, `OutfitValidationIssue.hpp` | Deterministic JSON codecs, built-in outfits, validation issues and library management. |

`GarmentFitParameters::forProfile(Fitted)` keeps regional clearances positive for the calibrated avatar envelope while remaining tighter than Regular/Loose via lower ease/allowance; slim design scales below 1 are clamped in the geometry layer so cloth never shrinks inside the body. The core never includes geometry/world/app/render/UI headers. Serialization
stores definitions and references only; fitted geometry, GPU words/caches and
scene state stay transient. See `API.md` for the public type summaries and
`docs/specs/clothes-lab.md` (contract) plus
`docs/clothes_lab_runtime_validation_closure.tex` (Phase 0--10 closure).
