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
  The sidecar stores only foliage parameters; it has no `materials` member and
  does not overwrite `TreeParameters::materials`.

## `TreeDocument` (`TreeDocument.hpp`)

- `static constexpr int kFormatVersion = 3` (reads explicit v1/v2 and
  versionless legacy documents transparently; missing `version` means legacy
  implicit v2, never v3); `kFormatIdentifier = "vulkan-tree"`;
  `kExtension = ".vktree"`.
- Fields: metadata (`name`, `description`, `engineVersion`), `formatVersion`
  (defaults to `kFormatVersion` and is set to the canonical current version
  after any successful deserialization), `treeType`, `layerName`, `family`,
  `worldHeight`, `trunkMaterial` (procedural base), `placementMaterials`,
  `impostorSeed`, `impostorHandoffDistance`, `impostorFallbackTint`,
  `foliagePath`, `FoliageDocument foliage` (`hasFoliage`), `modelPath`,
  `TreeParameters parameters`, `std::vector<tree::TreeNode> nodes`,
  `std::vector<tree::FoliageCluster> clusters`, `std::vector<tree::RootNode> roots`,
  `std::vector<tree::BotanicalFeature> features`,
  `std::vector<tree::TreeCavity> cavities`,
  `std::vector<tree::TreeSegment> detailSegments`, `sourcePath`, plus non-serialized runtime provenance captured by `loadFromFile()`: `resolvedFoliagePath`, `resolvedFoliageSize`, `resolvedFoliageWriteTimeTicks` and `hasResolvedFoliageMetadata` (canonical resolved sidecar path and nanosecond metadata used by `BiomeTreeCache` snapshot freshness, never written by `serialize()` or affecting validation/identity).
- v3 adds `parameters.materials`, an object containing exactly six required
  string properties in writer order: `trunkBark`, `branchBark`, `rootBark`,
  `exposedRoot`, `deadwood`, `detailWood`. All six empty strings are a valid
  empty binding; partial bindings and invalid/unknown/variant identities are
  rejected with path-qualified errors (`tree.parameters.materials.<slot>`).
  Populated bindings are validated with
  `BotanicalMaterialCatalog::validateBinding()` only (no resolution or
  availability check), so known-but-unavailable canonical identities persist
  verbatim. Explicit v1/v2 and versionless inputs ignore `parameters.materials`
  and leave all six slots empty; canonical serialization upgrades them to v3
  with six empty strings.
- `bool validate(error)` — existing document/skeleton checks plus semantic
  binding validation via `BotanicalMaterialCatalog::validateBinding()` (empty
  accepted; populated must be valid canonical identities; availability not
  required).
- `std::string serialize()` — canonical writer always emits `version: 3` and
  the complete six-string `parameters.materials` object in fixed order,
  including empty slots as `""`; foliage remains externalized to `.vkfoliage`.
- `bool saveToFile(path,error)` — validates the document (including semantic
  binding) before creating directories, temporary files or touching the
  destination; invalid documents leave an existing destination unchanged and
  create no temporary file. Valid writes retain temp+rename behavior.
- `bool deserialize(json,error)` — parses and performs schema validation
  atomically into a local document (including v3 `materials` shape/duplicates/
  extras and binding validation); explicit versions above 3 and invalid
  versions are rejected with max 3 reported; a failed parse leaves the target
  document unchanged.
- `bool loadFromFile(path,error)` — resolves/loads the referenced v2
  `.vkfoliage` (absolute, CWD-relative, tree-directory-relative or
  parent-directory-relative), records the canonical resolved sidecar path and
  high-precision metadata in the non-serialized provenance fields, copies only
  `parameters.foliage`, validates the full document including semantic binding,
  and assigns atomically.
- `tree::TreeHandler buildHandler() const`; `void applyToHandler(tree::TreeHandler&) const`
  — restore skeleton/roots/features/cavities/details, stats, foliage and exact
  `parameters.materials` directly without running the generator.
- `ModelDocument toModel() const` — v1 model with procedural materials derived
  from legacy indices (`bark`, `bark_deep`, `deadwood`, `roots`,
  `exposedRoots`, `leaves`, `leaves_autumn`, `flowers`, `fruits`), branch/
  trunk-detail/root capsules, foliage and flower/fruit proxies, cavity `cut`
  ops, impostor solids, `extraFields.tree` metadata. Semantic binding does not
  affect model output.
- `static TreeDocument fromHandler(const tree::TreeHandler&, treeType, layerName,
  family, worldHeight, trunkMaterial, placementMaterials, foliagePath)` —
  captures `handler.params` including `materials` verbatim (empty stays empty).

## `TreeDocumentLibrary` (`TreeDocumentLibrary.hpp`)

- `bool loadDirectory(directory, error)` — recursively loads `*.vktree`
  (valid v1/v2/v3/versionless documents), rejects duplicate `treeType` and
  invalid documents atomically for the library load.
- `bool loadBuiltins(error)` — loads `assets/trees` / staged copies /
  `VULKAN_TREE_LIBRARY`.
- `void clear()`, `bool empty()`, `documents()`, `findByType(treeType)`,
  `findByLayerName(layerName)`.
- `static std::string findBuiltinDirectory()`; `static std::string resolveDocumentPath(configured)`.


## `TreeAssetBindingMigration` (`TreeAssetBindingMigration.hpp`)

- `static int run(std::span<const std::string> arguments, std::ostream& out,
  std::ostream& err)` — thin CLI engine for explicit v2→v3 `.vktree`
  migration. Arguments exclude `argv[0]`; supports `--dry-run` / `--apply`,
  exactly one of `--canonical` / `--validation-library` / `--all`, optional
  `--root <repoRoot>` and `--manifest <path>` (apply only) and `--help`.
  Returns `0` on success or idempotent already-migrated no-op, `1` on
  preflight/apply/verification/rollback failure and `2` on invalid CLI usage.
  Derives expected bindings only through
  `BotanicalMaterialCatalog::defaultBinding(species)` (cross-checked against
  `treebiome::parameters(...)`, `treeSpeciesParameters(...)` and
  `treeSpecimenParameters(...)`), persists known-but-unavailable canonical
  identities verbatim without calling `resolve()`, preserves parsed snapshots
  except top-level `version` and `parameters.materials`, protects
  `.vkfoliage`/`.vkmodel` bytes, writes deterministic manifests atomically and
  records recoverable backups/journal for rollback or interrupted execution.
