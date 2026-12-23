# `src/world/trees/document/` API

## `FoliageDocument` (`FoliageDocument.hpp`)

- `static constexpr int kFormatVersion = 2` (reads v1 with neutral defaults);
  `kFormatIdentifier = "vulkan-foliage"`; `kExtension = ".vkfoliage"`.
- Fields: `name`, `description`, `engineVersion`, `formatVersion`,
  `tree::FoliageParameters parameters`, `sourcePath`.
- `geojson::Value toJson() const`; `bool fromJson(const geojson::Value&, std::string* error = nullptr)`;
  `bool validate(std::string* error = nullptr) const`; `serialize()`,
  `deserialize(json,error)`, `saveToFile(path,error)`, `loadFromFile(path,error)`.
- v2 adds optional `marginSerration`, `tipPointedness`, `leafCurvature`,
  `midribDepth`, `veinDensity`, `compoundLeaflets`, `innerDensity`,
  `outerDensity`, `sunDensity`, `shadowDensity`, `orientationTilt`,
  `clusterOverlap`, `leafAttachAngleDeg`, `youngColor`, `oldColor`,
  `sunColor`, `shadowColor`, `springColor`, `winterColor`,
  `springDensityScale`, `autumnDensityScale`, `winterDensityScale`,
  `evergreen`; v1 files deserialize with their historical defaults. Extended
  `FoliageShape` values (Compound/Serrated/Palmate/Cordate/Paddle) validate.

## `TreeDocument` (`TreeDocument.hpp`)

- `static constexpr int kFormatVersion = 2` (reads v1 transparently);
  `kFormatIdentifier = "vulkan-tree"`; `kExtension = ".vktree"`.
- Fields: metadata (`name`, `description`, `engineVersion`), `formatVersion`,
  `treeType`, `layerName`, `family`, `worldHeight`, `trunkMaterial` (procedural
  base), `placementMaterials`, `impostorSeed`, `impostorHandoffDistance`,
  `impostorFallbackTint`, `foliagePath`, `FoliageDocument foliage`
  (`hasFoliage`), `modelPath`, `TreeParameters parameters`,
  `std::vector<tree::TreeNode> nodes`, `std::vector<tree::FoliageCluster> clusters`,
  `std::vector<tree::RootNode> roots`, `std::vector<tree::BotanicalFeature> features`,
  `std::vector<tree::TreeCavity> cavities`,
  `std::vector<tree::TreeSegment> detailSegments`, `sourcePath`.
- `bool validate(error)`, `serialize()`, `deserialize(json,error)`,
  `saveToFile(path,error)`, `loadFromFile(path,error)`.
- `tree::TreeHandler buildHandler() const`; `void applyToHandler(tree::TreeHandler&) const`
  — restores skeleton/roots/features/cavities/details and stats directly.
- `ModelDocument toModel() const` — v1 model with procedural materials
  (`bark`, `bark_deep`, `deadwood`, `roots`, `exposedRoots`, `leaves`,
  `leaves_autumn`, `flowers`, `fruits`), branch/trunk-detail/root capsule ops,
  foliage and flower/fruit ellipsoid proxies, cavity `cut` ops, impostor
  solids, `extraFields.tree` botanical/season/root/feature/foliage/counts/
  memory/LOD metadata (`full`/`medium`/`coarse`/`impostor`).
- `static TreeDocument fromHandler(const tree::TreeHandler&, treeType, layerName,
  family, worldHeight, trunkMaterial, placementMaterials, foliagePath)`.

## `TreeDocumentLibrary` (`TreeDocumentLibrary.hpp`)

- `bool loadDirectory(directory, error)` — recursively loads `*.vktree`,
  rejects duplicate `treeType`.
- `bool loadBuiltins(error)` — loads `assets/trees` / staged copies /
  `VULKAN_TREE_LIBRARY`.
- `void clear()`, `bool empty()`, `documents()`, `findByType(treeType)`,
  `findByLayerName(layerName)`.
- `static std::string findBuiltinDirectory()`; `static std::string resolveDocumentPath(configured)`.
