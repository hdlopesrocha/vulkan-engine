# Authored Tree Documents (`.vktree`, `.vkfoliage`)

Scenes load trees as authored assets instead of running space-colonization
simulation at load time. The nine canonical biome trees live under
`assets/trees/` with their foliage documents in `assets/trees/foliage/` and
generated procedural models under `assets/models/trees/`.

## `.vkfoliage` (`FoliageDocument`)

`format: "vulkan-foliage"`, `version: 1`. `foliage` stores the complete
`tree::FoliageParameters` set: `enabled`, `materialIndex`, density/depth/order
placement, `size`/`sizeJitter`/`lengthScale`/`widthScale`/`thickness`/
`outwardOffset`, `surfaceOnly`/`surfaceThreshold`, `maxClusters`, `seed`,
`architecture`, `distribution`, whorl/along-branch/cluster parameters,
`orientationVariation`, `droop`, `windResponse`, `seasonalDrop`,
`autumnColor`/`autumnMix`, `shape`, `bump`/`bumpFrequency`/`bumpAmplitude`/
`bumpRotationDeg`, `primaryColor`/`secondaryColor`, `colorNoiseFrequency` and
`colorVariation`.

## `.vktree` (`TreeDocument`)

`format: "vulkan-tree"`, `version: 1`. Top-level fields:

- `metadata`, `treeType` (stable key, e.g. `cork-oak-young`), `layerName`
  (matching scene-forest layer names), `family` (`cork-oak`/`eucalyptus`/
  `pine`), `worldHeight`, procedural `trunkMaterial` base,
  `placementMaterials`, and `impostor` metadata (`seed`, `handoffDistance`,
  `fallbackTint`).
- `foliage`: relative path to the referenced `.vkfoliage` (resolved against the
  `.vktree` directory and parent asset root).
- `model` (optional): relative path to the generated `.vkmodel`.
- `parameters`: every `TreeParameters` field except foliage (species, age,
  generation LOD, crown shape/distribution/distributionParams, growth,
  environment, branching, trunk, taper, radius scales, variation, mesh leaf
  size and light emission fields).
- `skeleton`: authored `nodes` (`[x,y,z,radius,parent,depth,branchOrder]`) and
  `clusters` (`center`, `axisX/Y/Z`, `half`, `tint`) snapshots exported from
  the Tree Lab or generated once from the tree generator. `loadFromFile()`
  restores a `TreeHandler` directly from these arrays (no generator run).

`TreeDocumentLibrary` recursively discovers `assets/trees/**/*.vktree`
(`VULKAN_TREE_LIBRARY` overrides), loads each referenced foliage document and
looks up by tree type or layer name. `BiomeTreeCache` prefers the authored
asset for each of the nine biome units and only falls back to generation when
an asset is missing, species overrides are active, or explicit tree overrides
request a new bake.

## Scene references and generated `.vkmodel`

Scene-forest `dynamicLayers` entries in Main, Open World, Dynamic Materials,
Lisbon and Madeira carry:

```json
{"tree": "assets/trees/cork-oak-young.vktree",
 "model": "assets/models/trees/cork-oak-young.vkmodel"}
```

`TreeDocument::toModel()` produces the model document: procedural `bark`/
`leaves` materials, tapered-capsule branch operations from the skeleton,
ellipsoid foliage-cluster proxy operations, element-group `comments`,
impostor solids and a root cube scaled to `worldHeight`. Tree models are
model-export-only in the Tree Lab.

## Tree Lab editor

`TreeWidget` includes an **Authored tree assets** section: import a `.vktree`
(loads its foliage and publishes the parameters to the active tree scene),
export the current edited tree as `.vktree` plus its `foliage/<id>.vkfoliage`
sidecar, and export the procedural model as `.vkmodel` only. The export world
height control scales the generated model. `scripts/test_tree_documents.sh
--generate-assets` regenerates all nine canonical biome assets.
