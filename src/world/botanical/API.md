# `src/world/botanical/` API

## Layer identity

- `enum class BotanicalLayerType : std::uint8_t` — `Roots = 0`,
  `StructuralSystem`, `BarkSurface`, `Foliage`, `Reproductive`,
  `SecondaryVegetation`, `Count`.
- `kBotanicalLayerTypeCount`, `kBotanicalAllLayersMask`.
- `botanicalLayerBit(layer)`, `botanicalLayerValid(layer)`.
- `botanicalLayerTypeName(layer)`, `botanicalLayerStableKey(layer)`,
  `botanicalLayerTypeFromKey(key, out)`.

## Changes and invalidation

- `enum class BotanicalChange : std::uint8_t` — `Geometry`, `Material`,
  `ConfigurationVersion`, `Seed`, `EnableState`, `Season`, `Maturity`,
  `Environment`, `Damage`, `Species`.
- `struct BotanicalInvalidation { std::uint32_t geometryMask; std::uint32_t materialMask; bool empty() const; bool invalidatesGeometry(layer) const; bool invalidatesMaterial(layer) const; }`.
- `botanicalLayerDependencyMask(layer)` — forward dependencies.
- `botanicalLayerDependentMask(layer)` — reverse dependencies.
- `botanicalLayerInvalidation(changed, change)` — invalidation matrix.
  - `Material` changes return geometryMask `0` and only the changed layer's
    material bit.
  - `Season` changes return geometryMask `0`, material bits for foliage and
    reproductive layers.
  - `Maturity` changes invalidate geometry + material of reproductive only.
  - `Environment` changes invalidate roots, structural system and their
    dependents.
  - Geometry/version/seed/enable/damage changes invalidate the changed layer,
    its dependents and material on the same mask.
  - `Species` changes invalidate every layer.

## Seeds

`class BotanicalSeed`:
- `static std::uint64_t mix(value, stream)`
- `static std::uint64_t hashText(text)`
- `static std::uint64_t fromIdentity(speciesId, instanceId, salt = 0)`
- `static std::uint64_t forLayer(plantSeed, layer)`
- `static int toTreeSeed(seed)`
- `static std::uint32_t toUint32(seed)`

## Layer configuration

`struct BotanicalLayerConfig`:
`type`, `enabled`, `seed` (uint64), `version`, `dependencies`, `parameters`
(map<string,double>), `materialProfile`, `materialIndex`, `materialTint`,
`materialParameters` (map<string,double>).
- `operator==`, `sameGeometry(other)`, `sameMaterial(other)`, `validate(error)`.
- `toJson()`, `fromJson(node, error)`.
- `botanicalDefaultLayerConfig(type)`.

## Species definition and catalog

`struct BotanicalSpeciesDefinition`:
`id`, `scientificName`, `commonNames`, `legacySpecies`, `growthStages`,
`layers`, `version`; constants `kFormatVersion = 1`,
`kFormatIdentifier = "vulkan-botanical-species"`.
- `const tree::TreeSpeciesProfile& profile() const`
- `supportsLayer(type)`, `layer(type)` (const/mutable)
- `validate(error)`, `toJson()`, `fromJson(node, error)`, `serialize()`,
  `deserialize(json, error)`.

`class BotanicalSpeciesCatalog`:
- `static std::span<const BotanicalSpeciesDefinition> species()`
- `static const BotanicalSpeciesDefinition* findById(id)`
- `findByScientificName(name)`, `findByLegacySpecies(tree::TreeSpeciesId)`
- `static bool validateAll(error)`
- built-ins: `quercus-suber`, `quercus-ilex`, `olea-europaea`,
  `pinus-pinaster`, `pinus-pinea`, `arbutus-unedo`, `erica-arborea`.

## Individual plant and runtime

`struct BotanicalPlant`: `id`, `speciesId`, `seed`, `growthStage`,
`variation` (`tree::VariationProfile`), `variationIntensity`, `layers`,
`version`; constants `kFormatVersion = 1`,
`kFormatIdentifier = "vulkan-botanical-plant"`.
- `static BotanicalPlant create(species, instanceId, seed = 0)`
- `supportsLayer`, `layer`, `layerSeed`, `setSeed`, `validate(species, error)`,
  `toJson`, `fromJson(node, species = nullptr, error)`, `serialize`,
  `deserialize(json, species = nullptr, error)`.

`struct BotanicalLayerRuntime`: `geometryRevision`, `materialRevision`,
`appliedLayerVersion`, `geometryDirty`, `materialDirty`.

`class BotanicalPlantRuntime`:
- `reset(plant, species)`, `initialized()`
- `applyLayerConfig(plant, updated) -> BotanicalInvalidation`
- `notifyChange(source, change) -> BotanicalInvalidation`
- `applyPlantSeed(plant, seed) -> BotanicalInvalidation`
- `applyGrowthStage(plant, stage) -> BotanicalInvalidation`
- `markGeometryGenerated(layer)`, `markMaterialGenerated(layer)`
- `geometryDirty`, `materialDirty`, `geometryRevision`, `materialRevision`,
  `appliedLayerVersion`, `layerRuntime`, `anyGeometryDirty`,
  `anyMaterialDirty`.

## Existing pipeline bridge

`class BotanicalPlantBridge`:
- `static tree::TreeParameters toTreeParameters(plant, species, season = Summer)`
  — default layers are bit-identical to
  `tree::treeSpecimenParameters(species.legacySpecies, stage, seed, season, variationIntensity)`;
  layer enable/material overrides map to existing `TreeParameters` flags and
  material indices.
