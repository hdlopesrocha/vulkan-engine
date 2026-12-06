# `models/tree/foliage/`

CPU-side instanced tree foliage. `FoliageSystem` turns the foliage clusters that
`tree::TreeGenerator` already placed on the outer branches into deterministic
world-space leaf cards; `FoliageRenderer` uploads and draws them. The module is
Vulkan-free and can be tested on the build thread.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `FoliageLeafType.hpp` | Atlas cell enum, names and grid constants (4x2 cells of 512 px; cells 0-5 populated). |
| `FoliageTreeFamily.hpp` | Cork oak / eucalyptus / pine family enum, family-to-cell mapping and default family tint. |
| `FoliageCardLod.hpp` | Optional per-tree card-rank caps (`nearRanks`, `farRanks`, `distance`) used by the build-time card LOD. Default keeps every card. |
| `FoliageSettings.hpp` | Shared builder + renderer settings: density, size/jitter, cards per cluster, card LOD, leaf override, wind, cull distance, tint. |
| `FoliageInstance.hpp` | 80-byte world-space leaf-card POD (center, size, axes, stiffness, phase, tint, packed atlas cell + card rank). |
| `FoliageTreeInstance.hpp` | One generated tree placed in the world (handler, transform, family, seed, tint). |
| `FoliageSystem.hpp`, `.cpp` | Deterministic card scatter around clusters, orientation, height-based stiffness, the optional rank cap and the multi-spot `buildAll()` path. |

## Atlas cells

| Cell | Source leaf | Family |
|---|---|---|
| 0 / 1 | Leaf001 left / right | Cork oak leaf spray |
| 2 / 3 | Leaf002 left / right | Eucalyptus leaf spray |
| 4 / 5 | Leaf003 left / right | Pine leaf spray |

Each cell is a ten-leaf spray around a short stem, built from the source leaf
and packed by `scripts/build_leaf_atlas.sh`; one card therefore reads as a
branchlet rather than an oversized single leaf. `leaf_atlas_color.png` is sRGB
with source alpha, `leaf_atlas_normal.png` is a tangent-space normal map, and
`leaf_atlas_params.png` packs `R = AO`, `G = roughness`, `B = opacity`, `A = 1`.
The renderer splits the six populated cells into separate 2D-array layers so
their mip chains cannot bleed into a neighbouring spray.

## Build contract

- `FoliageSystem::buildTree()` / `appendTree()` read
  `tree.generator.foliage` and the generator's crown dimensions. They do not
  regenerate or modify the tree.
- The model transform must be the same `Transformation` used to stamp the SDF
  tree and bake the impostor. Cards are placed with
  `world = translate + quaternion * (scale * local)`, matching
  `SignedDistanceFunction`.
- The seed is deterministic: the same tree, transform, settings and seed produce
  the same cards in the same order. `density` thins whole clusters; each
  populated cluster emits `cardsPerCluster` cards.
- Each card receives a 0..15 rank inside its cluster, packed above the atlas
  cell in `FoliageInstance::atlasCell` (low three bits stay the cell). The rank
  is the scatter order, so the vertex-shader LOD thins a distant cluster evenly.
  Use the `packCardCellAndRank()` / `cardCellFromPacked()` /
  `cardRankFromPacked()` helpers instead of reading the field.
- `FoliageSettings::cardLod` is an optional build-time cap on those ranks. When
  `rankLimit(distance)` is below 16, `appendTree()` consumes the card's RNG
  draws but skips emitting cards at or above the limit, so the surviving vector
  is exactly the uncapped vector minus whole ranks (same order, same data). The
  default (`nearRanks = farRanks = 16`, `distance = 0`) emits every card. The
  cap is independent of the vertex shader's projected-size LOD: the shader can
  still thin what the builder kept, but it can never bring back a dropped rank.
- Family selects a base/variant atlas pair. `leafTypeOverride >= 0` pins one
  exact cell, both in `FoliageSettings` and per tree.
- Cards take their albedo from the atlas. `cluster.tint` only modulates card
  brightness; the tree foliage palette is only used by the impostor bake, not
  by the card path. Use `FoliageSettings::tint` and the per-tree tint for grading.
- Card stiffness falls from 1 near the trunk toward ~0.1 at the crown. The
  shader turns that into height-based sway; the SDF branch geometry itself stays
  static until a future branch-mesh renderer implements deformation.

## Card LOD tiers

`FoliageCardLod` (in `FoliageSettings::cardLod`) selects a rank limit per tree:
`nearRanks` within `distance` metres of the build view and `farRanks` beyond
it. The scene forest builder passes the per-tree trunk distance;
`buildAll()` and the render-thread rebuild pass 0, so they use the near tier.
The knobs (`VULKAN_FOLIAGE_CARD_RANKS`, `VULKAN_FOLIAGE_CARD_LOD`) are
documented in [`docs/foliage.md`](../../../docs/foliage.md#build-time-card-lod).
No GPU or renderer change is involved: a capped build simply uploads fewer
`FoliageInstance` records.

## Integration path

1. Build a card vector for every tree spot (same transforms as the SDF trees):
   fill `std::vector<FoliageTreeInstance>` and call
   `FoliageSystem::buildAll(spots, settings)`, or call `buildTree()` per asset.
2. Publish it once at scene load:
   `sceneRenderer->foliageRenderer->setSettings(settings);`
   `sceneRenderer->foliageRenderer->setInstances(app, system.instances());`
3. Per frame call `update(time, windDirection, windStrength)` before recording,
   then `draw(app, solidCmd, frameIdx, mainSet)` inside the solid colour+depth
   scope after the terrain and tree impostors.
4. Edit the shared settings from `FoliageWidget`. The panel mirrors edits into
   the renderer and can trigger a rebuild through its changed callback.

`MainSceneLoader` builds one asset per tree layer on its parallel workers and
attaches it through `SceneLoaderCallback::layerFoliage`; `MyApp` uploads the
rebuilt cards and draws them in the solid pass. The exact wiring is listed in
[../../../vulkan/renderer/foliage/API.md](../../../vulkan/renderer/foliage/API.md).

## Limits

- The builder reads `generator.foliage`, so the tree must be generated with
  `FoliageParameters::enabled = true`. The tree SDF no longer stamps those
  clusters as volumes: `TreeHandler::applyToOctree()` emits branches only, so
  the cards are the sole near foliage representation.
- Leaves are opaque cutouts, not blended transparency. They depth-write and
  composite before the post-process pass.
- Branch sway moves cards around static branches; a close camera can reveal the
  attachment if `branchSway` is raised far beyond the default.
- Alpha-to-coverage is not used because the current solid target is
  single-sample. The shader emits alpha 1 and discards by cutoff.
