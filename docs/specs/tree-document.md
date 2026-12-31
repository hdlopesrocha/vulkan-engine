# Authored Tree Documents (`.vktree` v3, `.vkfoliage` v2)

Scenes load trees as authored assets instead of running space-colonization or
botanical placement at load time. The nine canonical biome trees live under
`assets/trees/` with foliage documents in `assets/trees/foliage/` and generated
procedural models under `assets/models/trees/`. The species validation library
uses `assets/trees/library/<species-slug>/<type>.vktree` and
`assets/models/trees/library/<species-slug>/<type>.vkmodel`.

## `.vkfoliage` (`FoliageDocument`, v2)

`format: "vulkan-foliage"`, `version: 2` (v1 documents load with neutral
defaults for the new fields). `foliage` stores the complete
`tree::FoliageParameters`: legacy placement/density/architecture/distribution/
silhouette/bump/palette fields plus botanical morphology (`marginSerration`,
`tipPointedness`, `leafCurvature`, `midribDepth`, `veinDensity`,
`compoundLeaflets`), crown fill/orientation (`innerDensity`, `outerDensity`,
`sunDensity`, `shadowDensity`, `orientationTilt`, `clusterOverlap`,
`leafAttachAngleDeg`), multi-tone palette (`youngColor`, `oldColor`,
`sunColor`, `shadowColor`, `springColor`, `winterColor`), seasonal density
scales (`springDensityScale`, `autumnDensityScale`, `winterDensityScale`) and
`evergreen`. `FoliageShape` adds `Compound`, `Serrated`, `Palmate`, `Cordate`
and `Paddle` after the historical values 0..4.

## `.vktree` (`TreeDocument`, v3)

`format: "vulkan-tree"`, `version: 3`. Explicit v1/v2 documents and legacy
documents with no `version` member load transparently; a missing version is
treated as implicit legacy v2 (never v3), so it does not require the v3
materials object. v1 optional fields default to neutral values; all legacy
loads leave `parameters.materials` empty and ignore any `materials` member in
older-version inputs. The writer always emits version 3 canonically, upgrading
legacy documents to v3 with six empty material strings. Top-level fields:

- `metadata`, `treeType` (stable key, e.g. `cork-oak-young`), `layerName`
  (matching scene-forest layer names), `family` (`cork-oak`/`eucalyptus`/
  `pine`), `worldHeight`, procedural `trunkMaterial` base,
  `placementMaterials`, and `impostor` metadata (`seed`, `handoffDistance`,
  `fallbackTint`).
- `foliage`: relative path to the referenced `.vkfoliage` (resolved against the
  `.vktree` directory and parent asset root).
- `model` (optional): relative path to the generated `.vkmodel`.
- `parameters`: every `TreeParameters` field except foliage (species, age,
  season, generation LOD, crown shape/distribution/distributionParams, growth,
  environment, branching, trunk shape/flare/twist/buttress/clustered stems,
  damage/hollow/cavity/knot/dead/broken controls, bark type/parameters/colors/
  material base, root architecture/mode/depth/spread/density/exposure/flare/
  twist/bias, flower/fruit types/colors/sizes/densities/seasons/maturity/
  persistence, taper/radius scales, variation strengths/intensity, mesh leaf
  size and light emission fields) plus v3 `materials`.
- `parameters.materials` (v3 required object): exactly six required string
  properties in canonical writer order — `trunkBark`, `branchBark`, `rootBark`,
  `exposedRoot`, `deadwood`, `detailWood`. All six empty strings are a valid
  explicit empty binding; partial bindings are invalid. Populated bindings are
  validated with `BotanicalMaterialCatalog::validateBinding()` (canonical organ
  prefix, known species slug, no resolution/availability check); known-but-
  unavailable identities persist verbatim. Missing properties, wrong JSON
  types, duplicate properties, extra properties, malformed/variant strings and
  wrong organ prefixes are rejected with path-qualified errors such as
  `tree.parameters.materials.trunkBark: ...`. The writer always emits all six
  strings including empty ones; legacy v1/v2/versionless inputs ignore any
  `parameters.materials` and load with an empty binding. No default binding is
  inferred from species/family/legacy material indices.
- Validation/persistence: `deserialize()` performs schema/version binding
  validation atomically without mutating the target on failure;
  `TreeDocument::validate()` also rejects invalid/partial populated bindings;
  `saveToFile()` validates before creating directories/temp files or touching
  the destination. `loadFromFile()` loads the referenced `.vkfoliage` and
  copies only `parameters.foliage`, preserving `parameters.materials`.
  All 159 committed production assets are now explicit v3 with authoritative
  six-slot bindings applied from their preserved v2 snapshots by the explicit
  migration tool (see [assets/trees/README.md](../../assets/trees/README.md));
  legacy v1/v2/versionless documents still load with empty bindings and
  canonicalize to v3 on save.
- `botanical`: summary block (species id/name/Latin, age stage, season, seed,
  variation intensity, bark/root/feature summaries, counts, detail segment
  count). Authoring/validation metadata; deserialization derives authoritative
  values from `parameters` and `skeleton`.
- `skeleton`:
  - `nodes`: arrays `[x,y,z,radius,parent,depth,branchOrder]` (v2 adds optional
    trailing `dead,broken` 0/1 values; v1 arrays of 7 accepted).
  - `clusters`: `center`, `axisX/Y/Z`, `half`, `tint`; v2 adds optional
    `ageTint`, `sunTint`, `season`, `leafShape`, `color`.
  - `roots`: objects `{position, radius, parent, depth, branchOrder, exposed}`
    forming a parent-indexed connected root tree attached at the trunk base.
  - `features`: objects `{type, center, axisX/Y/Z, half, color, season, mature,
    isFlower}` for precomputed flowers/fruits/cones/catkins/pods.
  - `cavities`: objects `{center, radii, hollow, trunkNode}` for trunk/branch
    hollows/cavities (exported as `cut` operations).
  - `detailSegments`: objects `{start, end, r1, r2, depth, branchOrder, kind,
    dead, exposed}` for buttress/flute/knot capsules not part of the branch
    parent graph.
- `loadFromFile()` resolves and loads the referenced `.vkfoliage`, restores a
  `TreeHandler` directly from these arrays (no generator run), and validates
  acyclic parent indices, finite geometry, enum ranges and snapshot counts.

## VK Model export (`TreeDocument::toModel`)

`toModel()` emits a `ModelDocument` v1 (`vulkan-model`) directly usable by the
existing `ModelDocument::stamp` interpreter with minimal runtime preparation:
procedural materials (valid catalogue bases within `kProceduralTextureBaseCount`),
operation groups and metadata:

- materials: `bark` (species/material base + HSV), `bark_deep`, `deadwood`,
  `roots`, `exposedRoots`, `leaves`/`leaves_autumn` (foliage material index),
  `flowers`, `fruits`; all procedural and referenced by operations.
- operations: tapered capsules for trunk/branches/dead branches/broken stubs/
  trunk detail/exposed and underground roots; ellipsoid foliage-cluster proxy
  volumes; ellipsoid flower/fruit proxies (grouped `flowers`/`fruits` with
  feature comments); `cut` ellipsoid operations for hollows/cavities. Optional
  operation metadata fields are preserved but ignored by the interpreter.
- `comments`: element-group descriptions; `impostor.solids`: crown ellipsoid,
  trunk capsule and root occlusion proxies with stable seed/handoff height/tint.
- conservative `bounds` cube/scaling derived from all scaled primitives
  (including underground roots) so the octree root encloses the complete SDF.
- `dimensions`: `worldHeight`, `branchCapsules`, `deadwoodSegments`,
  `brokenStubs`, `trunkDetailSegments`, `rootSegments`, `rootNodes`,
  `foliageClusters`, `flowers`, `fruits`, `botanicalFeatures`, `cavities`,
  `sdfPrimitives`, LOD counts (`lodMediumBranches`, `lodMediumFoliage`,
  `lodCoarseBranches`, `lodCoarseFoliage`), `estimatedMemoryBytes`,
  `estimatedGpuBytes`.
- `extraFields.tree`: species/id/name/Latin, age stage/season/seed/variation,
  bark/root/feature/foliage summaries, detailed counts, memory estimates and
  `lods` (`full`, `medium`, `coarse`, `impostor`). Each LOD carries a
  smooth-transition threshold, compact reduced branch `[ax,ay,az,bx,by,bz,r1,r2]`
  arrays, reduced foliage `[x,y,z,rx,ry,rz]` arrays, feature arrays, counts and
  conservative bounds. Full=all authored elements; medium keeps lower-order
  limbs/details/roots and reduced foliage; coarse keeps major limbs/roots and
  fewer foliage clusters; impostor summarizes billboard solids/handoff.
  LOD generation is deterministic geometry-index selection (no triangle mesh,
  Marching Cubes, Surface Nets, Dual Contouring or QEF). Runtime continues to
  use existing branch SDF/card/impostor LOD; LOD summaries are serialized for
  tools/future runtime selection.
- `TreeExportStats::compute(document, model, exportMs, loadMs)` reports
  deterministic counts, estimates, serialized size/content hash and measured
  wall times; identical inputs produce byte-identical model JSON and
  `ModelDocument::contentHash()`.

## Generation tooling

- `tests/tree_document_test.cpp --generate-assets [root]`: write the nine
  canonical `.vktree`, `.vkfoliage` and `.vkmodel` assets from
  `treebiome::parameters` (botanical species profiles at forest-LOD budgets).
- `tests/tree_document_test.cpp --generate-library [root]` (or
  `--generate-all`) and `scripts/test_tree_documents.sh --generate-*`: write
  the full `TreeValidationCatalog` species x five-stage library (all 30
  species, 150 entries) to `assets/trees/library/` and models to
  `assets/models/trees/library/` plus the validation manifest.
- `scripts/generate_tree_assets.sh` compiles `tests/tree_asset_generator.cpp`
  and supports:
  - `--canonical --root . [--write-models]` — canonical nine documents
    (models only with `--write-models`, allowing docs staging without touching
    `assets/models/`).
  - `--species-library <dir> --species <slug,...> --stages all|mature|... --seasons all|summer|... [--write-models]`
    — arbitrary species/stage/season `.vktree/.vkfoliage` (+ `.vkmodel`).
  - `--validation-library <assetRoot> --species ... --stages ... [--write-models]`
    — exact catalogue paths under `assets/trees/library` and
    `assets/models/trees/library`.
  - `--validation-manifest <path>` — validation catalogue manifest JSON.

## Compatibility and migration

- Explicit v1/v2 `.vktree` documents and v1/v2 `.vkfoliage` documents load and
  validate; missing botanical/root/feature/cavity/morphology fields take
  neutral defaults. Versionless tree documents use implicit legacy v2.
  `.vktree` writes v3 canonically (six-string empty binding for legacy
  upgrades); `.vkfoliage` remains v2. The 159 committed production assets keep
  their original `treeType`, layer names, family, legacy material fields,
  descriptions, scene references, geometry/botanical snapshots and byte-exact
  sidecars/models; only `version` (2→3) and the authoritative six-slot
  `parameters.materials` differ, applied by the explicit migration tool
  (`scripts/migrate_tree_asset_semantic_bindings.sh`). Authored snapshots are
  regenerated through the generator/exporter pipeline, never hand-edited.
  `.vkmodel` export still uses legacy material indices
  (`TreeDocument::toModel()`) and is independent of the semantic binding.
- `TreeDocumentLibrary` recursively discovers canonical assets, validation
  library assets and any additional `.vktree` documents; duplicate `treeType`
  values are rejected.
