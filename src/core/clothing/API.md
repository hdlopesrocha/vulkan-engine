# `src/core/clothing/` API

Vulkan-free data/contract layer. One public type per header (matching `.cpp`
for non-trivial behaviour); string keys are persistent and append-only numeric
enum values never renumber.

## Identifiers and keys

- `GarmentCategory` (`GarmentCategory.hpp`): `UpperBody`, `LowerBody`,
  `Footwear`, `Accessories`, `Count`; `garmentCategoryKey`,
  `garmentCategoryDisplayName`, `garmentCategoryFromKey`.
- `GarmentSubcategory` (`GarmentSubcategory.hpp`): `TShirt`, `Shirt`,
  `Sweater`, `Hoodie`, `Sweatshirt`, `Jacket`, `Coat`, `Trousers`, `Shorts`,
  `Sneakers`, `CasualShoes`, `FormalShoes`, `Boots`, `Belt`, `Cap`, `Hat`,
  `Glove`, `Scarf`, `Count`; key/display/fromKey helpers and
  `garmentCategoryForSubcategory`.
- `GarmentLayerClass` (`GarmentLayer.hpp`): layer classes/priorities plus
  `garmentLayerDefaultPriority`, `garmentCoverageSlotKey`,
  `garmentCoverageSlotFromKey`.
- `GarmentComponentType` (`GarmentComponentType.hpp`): 34 reusable component
  types (torso/sleeve/leg/neck/front openings, collar, cuff, waistband, hem,
  hood, shoe sole/upper/shaft/tongue/lace/toe-cap/heel/panel, belt, hat, glove,
  scarf, buttons, pockets, zipper, seams, panels, folds, pleats, drawstrings,
  belt loops, lapels) with key/display/fromKey, cut-only and paired-by-default
  predicates.
- `GarmentBodyRegion` (`GarmentBodyRegion.hpp`), `GarmentFitProfile`
  (`GarmentFitProfile.hpp`: `Fitted`, `Regular`, `Loose`, `Oversized`),
  `GarmentDetailLod` (`GarmentDetailLod.hpp`: `Close`, `Normal`, `Distant` plus
  `garmentProjectedHeightPixels`, `garmentDetailLodForDistance`,
  `garmentDetailLodForProjectedPixels`).
- `GarmentFabricFamily` (`GarmentFabricFamily.hpp`) and
  `GarmentFabricPattern` (`GarmentFabricPattern.hpp`) key/display parsers.
- `OutfitCompatibilityStatus` (`OutfitCompatibilityStatus.hpp`:
  `Allowed`, `AllowedWithAdjustment`, `Warning`, `Blocked`), plus
  `ClothesLabLayerMode`, `ClothesLabDisplayMode`, `ClothesLabCameraView`,
  `ClothesLabAnimationPreset`, `ClothesLabGeometryControl` and
  `ClothesLabProfile` (`ClothesLabProfiler::record/reset/enabled`).

## Garment definitions and catalogue

- `GarmentComponent` (`GarmentComponent.hpp`): component id/type/parent,
  material slot, attachment region, enabled/mirrored, `std::map<std::string,float>
  parameters`, `hasParameter`, `parameter(key, fallback)`,
  `setParameter`, `sanitize`, `validate`, `contentHash`.
- `GarmentDefinition` (`GarmentDefinition.hpp`): stable id/name/description/
  designId, category/subcategory/layer priority/coverage mask/compatible
  layers, attachment regions, default fit profile + `GarmentFitParameters`,
  supported fits, material slots, component list, metadata/extra fields;
  `sanitize`, `validate`, `findComponent`, `findMaterialSlot`,
  `availableMaterialProfiles`, `toJson/fromJson`, `contentHash`.
- `GarmentMaterialSlot` (`GarmentMaterialSlot.hpp`): slot/profile/material
  reference/base colour/pattern/variation/surface detail/wear/extra fields with
  sanitize/validate/contentHash.
- `GarmentBoneBinding` (`GarmentBoneBinding.hpp`): persistent bone key + weight;
  `garmentMirrorBoneKey/Id`.
- `GarmentInstanceConfig` (`GarmentInstanceConfig.hpp`): garmentId/instanceId,
  fit profile/overrides, geometry overrides, material overrides, visible/
  enabled, layer priority offset, inter-garment clearance.
- `GarmentMaterialOverride` (`GarmentMaterialOverride.hpp`).
- `GarmentCatalogueEntry` (`GarmentCatalogueEntry.hpp`): definition,
  compatible material profiles, tags, thumbnail id.
- `GarmentCatalogueFilter` (`GarmentCatalogueFilter.hpp`): search/category/
  subcategory/fit/material/favourites/recent filters.
- `GarmentCatalogue` (`GarmentCatalogue.hpp`): `createBuiltin()`,
  `add`, `remove`, `find`, `entries`, `query`, `bySubcategory`, `byCategory`,
  `ids`, `size`, `loadDirectory`, `exportDirectory`, `catalogueRevision`.

## Fabric materials

- `GarmentFabricProfile` (`GarmentFabricProfile.hpp`): profile parameters,
  `sanitize/validate/serialize/deserialize/contentHash`,
  `toProceduralTextureSettings`.
- `GarmentFabricMaterial` (`GarmentFabricMaterial.hpp`): resolved material
  values + `packGpuRecord`/`packGpuWords`.
- `GarmentFabricLibrary` (`GarmentFabricLibrary.hpp`): `createBuiltin()`,
  `find`, `ids`, `entries`, `size`, `add`.
- `GarmentFabricGpuRecord` (`GarmentFabricGpuRecord.hpp`): 96 B (6 vec4)
  std430 record layout mirrored by `shaders/includes/clothing/GarmentFabric.glsl`.
- `GarmentMaterialSet` (`GarmentMaterialSet.hpp`): per-slot resolved material
  table, `find`, `setProfile/Color/Roughness/...`, `packGpuRecords`,
  `packGpuWords`, `contentHash`.
- `GarmentTextilePatternEvaluator` (`GarmentTextilePatternEvaluator.hpp`):
  CPU mirror of the shared GLSL pattern/height/LOD evaluator.

## Measurements, fit and outfits

- `GarmentBodyMeasurements` (`GarmentBodyMeasurements.hpp`): `fromRestPose`,
  `sanitize`, `validate`, `waistY`, `contentHash`.
- `GarmentFitParameters` (`GarmentFitParameters.hpp`): 20 independent fields,
  `forProfile`, `applyProfile`, `sanitize`, `validate`, `contentHash`; free
  functions `garmentFitParameterKey/Count/Value`, `setGarmentFitParameter`,
  `garmentFitParameterIndex`.
- `GarmentDocument` (`GarmentDocument.hpp`): `.vkclothing` v1
  `serialize/deserialize/loadFromFile/saveToFile/validate`.
- `OutfitDefinition` (`OutfitDefinition.hpp`): `.vkoutfit` v1 outfit + `sanitize/
  validate/serialize/deserialize/loadFromFile/saveToFile/contentHash`.
- `OutfitLibrary` (`OutfitLibrary.hpp`): `createBuiltin()` (casual, winter,
  sport, urban, formal), `add/find/remove/rename/duplicate/outfits/size`,
  `saveDirectory/loadDirectory`.
- `OutfitValidationIssue` (`OutfitValidationIssue.hpp`) and
  `OutfitValidationReport` (`OutfitValidationReport.hpp`): issue list,
  warning/error helpers, `hasErrors`, `summary`.
