# `src/world/trees/foliage/`

CPU-side instanced tree foliage. `FoliageSystem` turns the foliage clusters that
`tree::TreeGenerator` already placed on the outer branches into deterministic
world-space leaf cards; `FoliageRenderer` uploads and draws them. In the
default SDF-repetition vegetation mode (`Settings::sdfVegetation.sdfLeaves =
true`) the same clusters are converted to `SDF_PRIM_LEAF_CLUSTER` instances by
`SdfVegetationSceneBuilder` and `MyApp::sdfLeavesActive_` skips the card draw;
cards remain the live near-leaf path when `sdfLeaves = false`. The module is
Vulkan-free and can be tested on the build thread.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `FoliageLeafType.hpp` | Atlas cell enum, names and grid constants (4x2 cells of 512 px; cells 0-5 populated). |
| `FoliageTreeFamily.hpp` | Cork oak / eucalyptus / pine family enum, family-to-cell mapping, default family tint and `foliageFamilyForSpecies()` mapping from species profiles. |
| `FoliageCardLod.hpp` | Optional per-tree card-rank caps (`nearRanks`, `farRanks`, `distance`) used by the build-time card LOD. Default keeps every card. |
| `FoliageSettings.hpp` | Shared builder + renderer settings: density, size/jitter, cards per cluster, card LOD, leaf override, wind, cull distance, tint. |
| `FoliageInstance.hpp` | 80-byte leaf-card POD shared in local tree space (center+size, axisX+stiffness, axisY+phase, axisZ+packed atlas cell/rank, tint+fade); the renderer composes it with per-tree transforms. |
| `FoliageTreeInstance.hpp` | One generated tree placed in the world (handler, transform, family, seed, tint). |
| `FoliageSystem.hpp`, `.cpp` | Deterministic card scatter around clusters, orientation, height-based stiffness, the optional rank cap, the shared per-model `buildTemplate()` path and the legacy multi-spot `buildAll()` path. |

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

- `FoliageSystem::buildTemplate()`, `buildTree()` and `appendTree()` accept `std::optional<float> windResponseOverride = std::nullopt`: `std::nullopt` reads `tree.params.foliage.windResponse`; any supplied value (including `0.0f`) is an explicit override and is clamped to the existing `[0.1f, 4.0f]` range before the unchanged stiffness formula. Explicit non-finite overrides deterministically resolve to neutral `1.0f` and never fall back to the shared handler. `BiomeForestBuilder`, `TreeLabValidationScene` and `MadeiraCinematicScene` pass `BiomeTreeModel::foliageWindResponse` so material-only cache views never reuse a stale `windResponse` from shared geometry handlers, including an explicit zero view value. `DesertBiome` (plant cache) and `MyApp` transform-only card rebuilds intentionally omit the override and use the tree handler parameter; `FoliageSystem::buildAll()`/`appendTree()` likewise use the tree parameter unless supplied.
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
  brightness; the tree foliage palette/config drives cluster placement, the
  preview and the impostor bake, not atlas card albedo. Use
  `FoliageSettings::tint` and the per-tree tint for grading. The species
  framework (`FoliageArchitecture`, `FoliageDistributionMode`, seasonal drop and
  `windResponse`) changes placement/extents or scales card stiffness; it never
  changes the card ABI.
- Card stiffness falls from 1 near the trunk toward ~0.1 at the crown. The
  shader turns that into height-based sway; the SDF branch geometry itself stays
  static until a future branch-mesh renderer implements deformation.

## Card LOD tiers

`FoliageCardLod` (in `FoliageSettings::cardLod`) selects a rank limit per
model: `nearRanks` within `distance` metres of the build view and `farRanks`
beyond it. Because one card set is now shared by every instance of a model,
`buildTemplate()` uses the near tier; the shader's per-card projected-height
LOD still drops distant ranks. The knobs (`VULKAN_FOLIAGE_CARD_RANKS`,
`VULKAN_FOLIAGE_CARD_LOD`) are documented in
[`docs/specs/foliage.md`](../../../docs/specs/foliage.md#build-time-card-lod). A capped
template uploads fewer shared `FoliageInstance` records.

### Runtime card LOD (default) and the T13 decision

`shaders/renderer/foliage/Foliage.vert` derives a per-card rank limit from the
projected card height (`0.5 * size * |P[1][1]| / distance`): all 16 ranks above
1.0% of the viewport height, 8 ranks down to 0.3%, 4 below that. That runtime
LOD is unconditional and *is* the default: no setting or environment variable
is involved, and it costs no instance memory. The build-time rank cap is the
opt-in complement.

The iteration-4 crown-overdraw item (T13) measured what the two tiers are worth
at the cork view: 161,664 maximal replay cards with a 62-layer maximum and a
p99 of 35 layers at the default; `VULKAN_FOLIAGE_CARD_RANKS=8` emits 80,832
cards with a 36-layer maximum and a p99 of 19, at a measured card interval of
0.42 ms inside a 57.70 ms shading interval (early-z already absorbs most
layers today), so the default-path gain is 0.2-0.3 ms now and 0.5-2 ms at
higher resolution or after the trace/water fixes.

Decision: **keep every default at its current value** - the shader tiers stay
16/8/4 and `FoliageCardLod` stays off (16/16, `distance = 0`).

- The p99 overdraw tail comes from *near* crowns, and the runtime LOD
  deliberately keeps all 16 ranks there. Lowering the near threshold would thin
  mid-distance crowns that are not over-drawing, i.e. it would change the image
  without addressing the layer tail.
- The only lever that removes whole near-crown layers is the build-time rank
  cap, which changes the emitted card vector (and `hashSettings()`); that is a
  visual-quality decision, not a safe runtime default.
- No shader-only change can both keep the close crown identical and cut the
  near-crown layers: the cards are genuinely visible, so p99 <= 20 needs fewer
  generated ranks, not a cheaper draw.

Before anyone flips a default, run the T13 gate: rebuild the maximal overdraw
overdraw dump (the T13 measurement workflow is documented in the handbook's
performance chapter), capture the cork and a close crown view, and compare
`[Bench]` solid/card intervals. Acceptance: p99 <= 20, <= 81k cards, and an
identical first-ring capture. Until that comparison exists, the opt-in default
is unchanged on purpose.

## Integration path

1. Build one shared card set per tree model:
   `auto cards = FoliageSystem::buildTemplate(tree, family, settings, seed);`
   and keep one `Transformation` per tree instance. The forest builder stores
   the shared set in `LayerFoliage::cards`; `MyApp` uploads it with the
   transforms.
2. Publish it once at scene load:
   `sceneRenderer->foliageRenderer->setSettings(settings);`
   `sceneRenderer->foliageRenderer->setForest(app, cardLayers);`
3. Per frame call `update(time, windDirection, windStrength)` before recording,
   then `draw(app, solidCmd, frameIdx, mainSet)` inside the solid colour+depth
   scope after the terrain and tree impostors.
4. Edit the shared settings from `FoliageWidget`. The panel mirrors edits into
   the renderer and can trigger a rebuild through its changed callback.

`BiomeForestBuilder` builds one shared card template per family×generation
layer; the generic builder/`MyApp` attach the layer assets and `MyApp` uploads
the shared card sets plus one transform per tree, then draws them in the solid
pass. The exact wiring is listed in
[../../../vulkan/renderer/foliage/API.md](../../../vulkan/renderer/foliage/API.md).

## Limits

- The builder reads `generator.foliage`, so the tree must be generated with
  `FoliageParameters::enabled = true`. The tree octree SDF no longer stamps
  those clusters as volumes: `TreeHandler::applyToOctree()` emits branches
  only, so near leaves are either the default runtime SDF leaf clusters
  (`SDF_PRIM_LEAF_CLUSTER`, `sdfLeaves=true`) or these leaf cards (when
  `sdfLeaves=false`).
- Leaves are opaque cutouts, not blended transparency. They depth-write and
  composite before the post-process pass.
- Branch sway moves cards around static branches; a close camera can reveal the
  attachment if `branchSway` is raised far beyond the default.
- Alpha-to-coverage is not used because the current solid target is
  single-sample. The shader emits alpha 1 and discards by cutoff.


## Botanical foliage evolution (v2)

`FoliageParameters` v2 adds leaf morphology (serration, pointed tip,
curvature, midrib, vein density, compound leaflets), orientation/attachment
tilt+overlap, inner/outer/sun/shadow density weights, multi-tone young/old/
sun/shadow/spring/autumn/winter palette and seasonal density scales with an
`evergreen` flag. `FoliageShape` adds Compound, Serrated, Palmate, Cordate and
Paddle while keeping values 0..4 stable. `FoliageCluster` carries evaluated
age/sun tone, season, leaf shape and colour alongside the legacy tint/axes/
half extents. `FoliageSystem` cards and impostor baking keep the identical
80-byte `FoliageInstance` layout and atlas cells; `FoliageDocument` v2 stores
the new fields and v1 documents load with neutral defaults. See
`docs/specs/foliage.md` for the seasonal rules and the note that the app-owned
`SdfVegetationSceneBuilder` still consumes only the legacy cluster fields.
