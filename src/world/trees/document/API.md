# `src/world/trees/document/` API

## `FoliageDocument` (`FoliageDocument.hpp`)

- `static constexpr int kFormatVersion = 1`; `kFormatIdentifier = "vulkan-foliage"`; `kExtension = ".vkfoliage"`.
- Fields: `name`, `description`, `engineVersion`, `formatVersion`, `tree::FoliageParameters parameters`, `sourcePath`.
- `geojson::Value toJson() const`; `bool fromJson(const geojson::Value&, std::string* error = nullptr)`; `bool validate(std::string* error = nullptr) const`; `serialize()`, `deserialize(json,error)`, `saveToFile(path,error)`, `loadFromFile(path,error)`.

## `TreeDocument` (`TreeDocument.hpp`)

- `static constexpr int kFormatVersion = 1`; `kFormatIdentifier = "vulkan-tree"`; `kExtension = ".vktree"`.
- Fields: metadata (`name`, `description`, `engineVersion`), `formatVersion`, `treeType`, `layerName`, `family`, `worldHeight`, `trunkMaterial` (procedural base), `placementMaterials`, `impostorSeed`, `impostorHandoffDistance`, `impostorFallbackTint`, `foliagePath`, `FoliageDocument foliage` (`hasFoliage`), `modelPath`, `TreeParameters parameters`, `std::vector<tree::TreeNode> nodes`, `std::vector<tree::FoliageCluster> clusters`, `sourcePath`.
- `bool validate(error)`, `serialize()`, `deserialize(json,error)`, `saveToFile(path,error)`, `loadFromFile(path,error)`.
- `tree::TreeHandler buildHandler() const`; `void applyToHandler(tree::TreeHandler&) const` — restores the authored skeleton/clusters and stats directly.
- `ModelDocument toModel() const` — procedural branch-capsule/leaf-cluster model with comments, materials and impostor solids.
- `static TreeDocument fromHandler(const tree::TreeHandler&, treeType, layerName, family, worldHeight, trunkMaterial, placementMaterials, foliagePath)`.

## `TreeDocumentLibrary` (`TreeDocumentLibrary.hpp`)

- `bool loadDirectory(directory, error)` — recursively loads `*.vktree`, rejects duplicate `treeType`.
- `bool loadBuiltins(error)` — loads `assets/trees` / staged copies / `VULKAN_TREE_LIBRARY`.
- `void clear()`, `bool empty()`, `documents()`, `findByType(treeType)`, `findByLayerName(layerName)`.
- `static std::string findBuiltinDirectory()`; `static std::string resolveDocumentPath(configured)`.
