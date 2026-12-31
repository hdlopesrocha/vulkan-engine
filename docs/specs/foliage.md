# Instanced tree foliage

Status: implemented in `foliage/`, `src/render/passes/foliage/`,
`shaders/renderer/foliage/`, `widgets/FoliageWidget.{hpp,cpp}`,
`src/world/layers/LayerFoliage.hpp`, `src/world/scenes/GlobalTrees.hpp`, `src/world/scenes/SceneDocumentScene.hpp`
and `src/app/MyApp.cpp`.

The procedural trees already own a foliage-cluster description: `tree::TreeHandler`
exposes the clusters that `TreeGenerator` placed on the outer branches. The
default `Settings::SdfVegetationSettings::sdfLeaves=true` path (with
`sdfVegetation.enabled`) turns those clusters into wind-reactive
`SDF_PRIM_LEAF_CLUSTER` volumes in `SdfRenderer.frag`
(`src/app/controllers/SdfVegetationSceneBuilder.cpp`: one cluster per
`FoliageCluster` per tree transform, normal-aligned, shared definition/material
per tree model, ~0.62 m world leaf cells; `sceneConfiguration.leafCanopies`
adds authored crown volumes for diorama scenes). When SDF leaves are active the
instanced leaf-card pass is skipped (`MyApp::sdfLeavesActive_`). The leaf-card
path remains live for `sdfLeaves=false` (and for legacy/selectable setups). So
a tree has:

- SDF branch capsules for the near raymarched mesh,
- wind-reactive SDF leaf clusters for the near crown (default) or instanced
  leaf cards as the alternative near leaf representation when SDF leaves are
  disabled, and
- one impostor atlas for the far billboard hand-off.

All representations use the same generated tree and the same world
transform, so they line up without a separate placement pass. Species-driven
foliage architectures (broadleaf, needles, scale, narrow leaves, compound),
placement modes (terminal, branch-order, whorl, along-branch, cluster,
crown-surface), seasonal cluster drop/autumn tint and card wind-response scaling
are configured in `src/world/trees/FoliageParameters.hpp` /
`src/world/trees/FoliageArchitecture.hpp` and never alter the shared 80-byte
`FoliageInstance` layout, atlas cells or impostor pipeline.

## Atlas

`scripts/build_leaf_atlas.sh` reads the CC0 AmbientCG source sheets in
`assets/textures/foliage/source/Leaf001..Leaf003` and writes
`assets/textures/foliage/atlas/leaf_atlas_{color,normal,params}.png`:

- 2048x1024 RGBA, 4x2 cells of 512 px; cells 0-5 are populated.
- One card is a deterministic ten-leaf spray around a short stem, not a single
  leaf. The same transform drives colour, tangent-space normal and the packed
  `R = AO`, `G = roughness`, `B = opacity` params map, so the three maps stay
  aligned.
- Cells 0/1, 2/3 and 4/5 are the cork, eucalyptus and pine pairs. The builder
  picks the family pair (or a widget override) per tree.
- The scanner border is trimmed and the pine sheet's bright scan edge is
  recoloured before packing. `leaf_atlas_params.png` uses `A = 1`.

The renderer splits the six populated cells into separate 2D-array layers with
full per-layer mip chains. Array layers + clamp-to-edge mean a coarser mip of
one spray cannot bleed into a neighbouring cell, and the alpha cutout fades the
cutoff at high LOD instead of popping the distant silhouette away.

The impostor bake in `src/world/trees/TreeImpostor.cpp` samples the same colour, normal and
params maps for its leaf cards, so the near cards and the far billboards share
the same leaf art and per-card tint. The cluster canopy supplies a macro normal
and the leaf normal map adds the leaf-scale orientation; both are captured with
a leaf/trunk mask and depth-based AO into a half-resolution shading atlas. The
runtime re-lights those inputs with the live sun instead of baking a fixed
light into the albedo.

## CPU builder

`foliage::FoliageSystem` is Vulkan-free and deterministic:

- `buildTemplate()` walks `tree.generator.foliage` once per model with the
  identity transform; each selected cluster emits `cardsPerCluster` local-space
  cards. `density` thins whole clusters. `buildTree()` / `appendTree()` remain
  the explicit-transform variant for one-off assets.
- Every instance of a model reuses that one card set and supplies only its
  `Transformation`; the renderer composes the two on the GPU.
- Card centres are scattered through the cluster ellipsoid. The card basis is
  re-orthonormalised after the model transform, tilted, and given a
  deterministic phase. `stiffness` falls from ~1 at the trunk to ~0.1 at the
  crown.
- Every card gets a deterministic 0..15 rank inside its cluster, packed above
  the atlas cell in `FoliageInstance::atlasCell` (low three bits = cell). The
  rank is the scatter order, so it is spread uniformly over the cluster
  ellipsoid; the vertex-shader card LOD uses it to drop distant cards without
  hollowing out one side of a crown. With more than 16 cards per cluster the
  rank repeats (`card * 16 / cardsPerCluster`); with fewer it still spans 0..15
  so the same LOD thresholds thin every cluster proportionally.
- `FoliageSettings::cardLod` can drop the highest ranks at build time, so those
  cards never reach the shared template (see "Build-time card LOD" below). The
  default keeps every card.
- `buildAll()` repeats the per-spot path into one flat vector for callers that
  explicitly need expanded cards; the static helpers are re-entrant, so scene
  builders can build tree layers on parallel workers.
- The same settings/seed produce the same cards in the same order, including
  the ranks.

`GlobalTrees` builds one `LayerFoliage` per biome tree layer, and
`SceneDocumentScene` builds one for the selected Test-scene tree shape. Both retain
the source `TreeHandler`, the exact world transform used for the SDF stamp and
the impostor bake, the family and a seed. `GlobalTrees::publish` attaches the
nine global assets directly to the shared layers (they are app-owned, not
builder bindings); `SceneDocumentScene` still uses
`SceneContentBuilder::layerFoliage()`.
The stamp workers fill `LayerFoliage::cards` with the one shared card set for
that model and `LayerFoliage::transforms` with one transform per tree.
`MyApp::refreshTreeFoliageAssets` uploads those shared sets and transforms when
the asset is current and the builder settings are clean (the normal
content-ready path). It builds a template from the retained tree only when
`foliageSettingsDirty_` says the editor changed a builder value, when the
asset's `settingsHash` (`foliage::hashSettings()`) no longer matches the live
settings (the load-time race), or when an asset carries transforms without
cards (the Test builder). The rebuild stays on the render thread but is now the
editor-change path only. The upload is `FoliageRenderer::setForest()`.

## Rendering

`FoliageRenderer` is owned by `SceneRenderer`. It loads the three atlas PNGs
with `stb_image`, creates the array images/sampler/descriptor set and the
instanced quad pipeline, and draws inside the solid colour+depth scope after
the tree impostors. Cards are two-sided alpha cutouts: depth test and depth
write, no blending, so they composite with terrain like the SDF tree.

The leaf-card template is shared per tree model: one unit quad with 4 vertices
(`position.xy + uv`, 64 B) and 6 `uint32` indices (24 B) is created once, plus
one 80-byte local-space `FoliageInstance` set for each of the nine models
(13,472 cards total in the forest LOD). Each tree instance supplies a 48-byte
transform (position, scale, rotation); the renderer uploads the card sets once
and draws each set instanced over its trees
(`vkCmdDrawIndexed(6, cardCount × treeCount, 0, 0, 0)`). The shared card bytes
therefore grow with the number of models, not with the number of instances.
Different leaf types remain atlas array layers selected by `atlasCell`, not
separate geometry templates.

The vertex shader expands the shared unit quad around each world-space card and
applies two wind terms:

- a height/stiffness-based sway around the static branch SDF, and
- a per-card flutter driven by the live time, wind direction/strength and the
  card phase.

### Per-card LOD

Each shared card set is drawn instanced over its tree transforms; the LOD
happens per card in the vertex stage so dropped cards never rasterise (no extra
compute or indirect pipeline). `axisZCell.w` carries the packed cell + rank from
`src/core/settings/FoliageLeafType.hpp`; the shader extracts both. It computes the card's
projected height as a fraction of the viewport:

```
projectedHeight = 0.5 * size * abs(ubo.viewProjection[1][1]) / max(cameraDistance, 1e-3)
```

`|viewProjection[1][1]|` is `1/tan(fovY/2)`, so the metric is independent of
render resolution. Rank limits:

| Projected height | Rank limit | Cards kept from 16 |
|---|---|---|
| `>= 0.010` (~11 px at 1080p) | 16 | 16 |
| `>= 0.003` (~3 px at 1080p) | 8 | 8 |
| `< 0.003` | 4 | 4 |

The nearest and largest cards therefore keep every rank; a cluster in the
second ring loses the upper half and a far cluster keeps four cards. The LOD
uses the pre-fade card size (before the cull-range size fade), so the limit
cannot flicker while the card shrinks at the far edge. Ranks at or above the
limit take the same degenerate vertex as the cull-distance path.

At the cork benchmark camera (the audit's forest view), 34,835 of the 161,664
cards project large enough to keep all ranks; 41,901 survive at the 8-card
limit and 10,778 at the 4-card limit, so **74,150 cards (45.9%) are dropped
before rasterisation**, with the nearest crowns untouched. The 0.010/0.003 pair
is deliberately conservative: looser pairs such as 0.015/0.005 (56.9% dropped)
or 0.020/0.006 (61.5%) remove more cards but also thin larger mid-distance
crowns. The choice only changes fragments, not the shared card set, the card order or
the ranks.

### Build-time card LOD

The vertex LOD above never removes a card from the shared set, so the
near-crown layers stay dense. `FoliageSettings::cardLod`
(`src/core/settings/FoliageCardLod.hpp`) is the complementary CPU-side cap
added for the iteration-4 crown-overdraw item (T13): it decides which ranks the
builder emits at all. `buildTemplate()` applies the near tier once per model;
the per-card projected-height LOD still thins distant instances at draw time.
The forest builder reads two diagnostic overrides:

| Knob | Default | Effect |
|---|---|---|
| `VULKAN_FOLIAGE_CARD_RANKS` | unset = 16 | Global rank cap, 1..16. 8 keeps half of every cluster's cards, 4 a quarter. |
| `VULKAN_FOLIAGE_CARD_LOD` | unset = off | `<metres>[:<far ranks>]`. The near rank cap applies to the shared template; the far tier remains available to explicit `buildTree()` callers but cannot vary per instance of a shared model. |

The T13 decision is to keep the build-time cap opt-in: the runtime 16/8/4
projected-size LOD is already the default, and the p99 overdraw tail is the
near crowns that deliberately keep all 16 ranks. The measured evidence and the
visual gate are in the handbook performance chapter
([`quality/25-performance-method-and-measurements.tex`](../handbook/chapters/quality/25-performance-method-and-measurements.tex))
and [`../../models/tree/foliage/README.md`](../../models/tree/foliage/README.md).

Because one card set serves every instance of a model, the build-time distance
tier cannot differ between those instances; the runtime per-card projected-size
LOD is the distance control. The runtime impostor hand-off (`impostorDistance`)
is untouched and still owns the far range.

The cap is applied after the card's RNG draws, so the surviving vector is
exactly the uncapped vector minus whole ranks: same order, same centre, size,
tint and packed cell. With both knobs unset the policy is off, the builder emits
all 16 ranks and the card vector, counts and `hashSettings()` are identical to
the pre-LOD output. The env overlay is deliberately not written into
`settings.foliage`, so `LayerFoliage::settingsHash` still matches the live
settings and `MyApp` reuses the reduced worker-built vector instead of
rebuilding full cards. The Test builder and the editor rebuild do not apply the
env knob; they use the settings snapshot as before.

Expected effect (analytic, derived from the report's card breakdown; not
measured): the maximal replay ignores the vertex tiers and rasterises every
uploaded card, so a global cap of K ranks removes about (16 - K)/16 of the
count and should scale the maximal layer counts roughly proportionally. On the
cork map (max 62 / p90 21 / p99 35 over 161,664 cards, 10.47% coverage) K = 8
predicts near 31 / 10.5 / 17.5 and about 80,832 cards, K = 4 near 15.5 / 5.3 /
8.8 and about 40,416 cards. Coverage can shrink slightly where a crown
silhouette loses its last card.

The rendered frame is a different picture because the vertex tiers already
discard ranks >= 8 and >= 4 with distance: the report's cork breakdown is
34,835 near cards (all ranks drawn), 41,901 mid-ring survivors and 10,778
far-ring survivors. A cap of 8 therefore halves only the near ring, which is
exactly the dense near-crown layer the audit measured; the mid/far draw counts
are unchanged because those cards were already discarded by the vertex tiers.
A cap of 4 removes ranks 4..7 as well, so it halves the mid ring on top of the
near ring. Expect the 512 m-culled rendered count (13,080) to drop by roughly
the near-ring share, not by the global rank fraction. That near-ring reduction
is where the p99 win comes from; the maximal CSV stays the gate.

The gate is unchanged: dump the foliage overdraw data with
`VULKAN_DUMP_FOLIAGE` and compare the cork/crown card-count, percentile and
screenshot statistics against the uncapped run (workflow recorded in the
handbook performance chapter). `cullDistance` and the impostor hand-off are
untouched; the cap only changes how many cards exist to draw.

The fragment shader samples the sRGB colour layer, the tangent-space normal
layer and the packed params layer, applies the shared weather foliage tint and
a two-sided sun/ambient/back-light model. The branch SDF itself stays static;
only the cards move. The far impostor fragment shader applies the same model
(leaf albedo, back-light, hemisphere ambient and specular) to the shaded atlas,
and uses the solid-surface ambient factor for the captured trunk mask, so the
two LODs respond alike to sun and weather changes.

## Editor

`FoliageWidget` edits the shared `Settings::foliage` block and mirrors
draw-only values into the renderer immediately. Builder edits (density, size,
jitter, cards per cluster, leaf override, tint) fire the changed callback so
`MyApp` rebuilds the cards on the next frame. The panel also previews the six
atlas cells from the renderer's CPU down-sample, so it does not create a second
ImGui texture.

`ImpostorWidget` has a separate read-only tree section that previews the
procedural-tree impostor atlas owned by `TreeImpostorRenderer`.

## Budget

The app-global `GlobalTrees` service builds nine shared tree layers lazily when
Main adopts them; Lisbon/Madeira/Open World/Dynamic Materials build the same
nine assets as scene-local layers through `sceneforest::build` on their own
DEM or Open World's selected terrain heightmap (Classic fBM or Fibonacci
Curves; Dynamic Materials keeps Classic fBM). All three
reuse one `BiomeTreeCache`: the first forest loads the nine authored
`.vktree` `TreeHandler`s (with their `.vkfoliage` parameter documents) and bakes
their shared `LayerImpostorAtlas` data, and later scenes only create per-scene
billboard instances plus the per-layer card templates and transforms. Generator
fallback covers missing assets or species overrides. The cache now stores
immutable geometry and atlas artifacts separately from semantic material views;
card templates consume `BiomeTreeModel::foliageWindResponse` (passed as the
`FoliageSystem::buildTemplate`/`appendTree` wind-response override) so a
material-only view never reuses stale `windResponse` from a shared geometry
handler. The override is `std::optional<float>` defaulting to `std::nullopt`:
`std::nullopt` reads `tree.params.foliage.windResponse`; any supplied value,
including explicit `0.0f`, is an override and then follows the existing
`[0.1f, 4.0f]` clamp and stiffness formula (so explicit zero selects `0.1f`,
not the shared handler). Explicit non-finite overrides resolve to neutral
`1.0f` and never fall back to `tree.params`. Automatic tree placement/stamp builders validate one reusable
`TreeMaterialStampPlan` per unit, fail closed on unavailable non-empty bindings,
and forward procedural activation requests to the main/render-thread generator.
Each forest model now owns **one** local-space card set (its clusters ×
`cardsPerCluster`); every placed tree reuses that set, so the shared card
memory is independent of the number of trees. An enabled build-time card LOD
reduces the template, and the `[foliage] tree cards:` / per-unit `cards` fields
report the rendered count (shared cards × trees).
`FoliageSettings::cullDistance` (default 2500 m) shrinks cards at the edge so
the cutout disappears without a hard alpha pop; `MyApp` caps it at
`Settings::impostorDistance` so cards hand over to the billboards at the same
range as the real SDF tree.

A debug run with the 48-view atlas measures about **18–20 s** for the nine
global forest layers: **10–11.5 s** for the impostor bake phase and **5–6.5 s**
for the stamp phase, running concurrently on their own background build while
the Main content loads. Those stamp numbers were taken with the historical
six-slot default; the builder now starts up to one stamp worker per unit (the
nine units here, capped by the hardware thread count, so nine on this host) by
default and logs the measured per-unit wall time, busy time and effective
concurrency, so the next A/B is attributable. `VULKAN_TREE_STAMP_UNITS` still
caps the workers; `VULKAN_TREE_STAMP_UNITS=6` restores the historical cap as a
control. The bake uses a pitch-row quality tier:
rows 1 (22 degrees) and 3 (90 degrees, top-down) bake at the full 256 px
colour / 128 px shading resolution, while rows 0 and 2 bake at half resolution
(128 px) and the existing area
downsamplers replicate each cell into the fixed 256 px atlas tile. The atlas
dimensions, 12-level mip chain and renderer/shader ABI are unchanged, and the
off-axis silhouette coverage differs from the full bake by less than 0.1%.
`VULKAN_BAKE_FULL_QUALITY=1` forces all four rows to full resolution; the
pre-top-row control measured **9.9 s** bake on the same host. The `GlobalTrees`
split keeps the bake out of the octree stamp pools. The publish frame no longer
rebuilds the cards: it uploads the nine shared card templates and one compact
transform per tree, not a per-card world-space vector. The old 161,664-card
concatenate/upload timings are historical; the current upload is a few MiB of
card/tree data. The rebuild now only runs when `foliageSettingsDirty_` or a
`settingsHash` mismatch reports an editor change after the builder's snapshot,
or for the Test builder's transform-only asset. `MyApp` still drains the frame
slots before replacing the buffers; the build/drain/upload timers stay in the
`[foliage] tree cards:` log line, which also reports shared sets, tree
transforms and the rendered-card count.

On the GPU the card cost is view-dependent. At the Main benchmark camera the
whole forest adds about **0.35 ms** per frame; inside the cork grove the cards
added about **41.3 ms** to the solid pass before the card LOD. The per-card LOD
above drops the upper ranks as projected size falls, so the second ring draws
half the cards and the far ring a quarter; the near ring is unchanged. Nine
**3072×1024** impostor albedo atlases cost **144 MiB** of GPU images (plus the
CPU copies) and their **1536×512** shading atlases add about **27 MiB**.
`VULKAN_NO_FOLIAGE=1` is a headless draw-only gate for that A/B; it keeps the
branch SDF and the impostors and disables only the card draw.

## Generic SDF-model impostors

`src/world/layers/SdfModelImpostor` adds a reusable CPU baker for arbitrary solid `SignedDistanceFunction`/`CompositeBrushSdf` models, consumed generically by the `.vkscene` scene program (`SceneProgramScene` `impostors` definitions): `bakeSdfModelImpostorAtlas(function, boundsMin, boundsMax, linearAlbedo, seed, maxSteps, surfaceEpsilon, tileResolution)` orthographically sphere-traces each of the fixed 12 yaw x 4 pitch views, writes premultiplied linear albedo/coverage plus the complete mip chain (3072x1024 base + mips), and fills the 1536x512 (128 px cells) octahedral normal/AO shading atlas with a zero foliage mask so the existing `TreeImpostorRenderer` uses solid hard coverage and live lighting. It shares the existing `LayerImpostor`/`LayerImpostorAtlas`/`LayerImpostorInstance` contract and near/far hand-off; no second impostor renderer exists. The categorized `stadium-seats.vkmodel` program defines one shared `stadium-seat` composite impostor for the named id-25 `Seats` layer (positional index 3): its seat-row `repeat` emits the finite-repetition SDF for 6,000 real seats and 6,000 impostor instances, one shared atlas of 19,922,944 bytes, with `handoffDistance: 15` (`impostorDistance = 15 m`, near hand-off), unchanged placement hash `a4ea70222ff621a9`, and continuous contour-rainbow per-seat SDF HSV / impostor RGB tint. `stadium/football-stadium.vkmodel` additionally bakes one far-distance stadium billboard (`boundsMin [-320,-160,-320]`, `boundsMax [320,70,320]`, `tileResolution 32`, `maxSteps 28`, `handoffDistance 650`) bound to the `Opaque` layer using a base box plus the outer rounded bowl. The runner is covered by `scripts/test_scene_program.sh` (176 checks), `scripts/test_football_stadium_scene.sh` (98 checks), and `scripts/test_football_stadium_sdf.sh` (171 checks) which also covers the generic baker. Authored `.vktree` assets are covered by `docs/specs/tree-document.md` and `scripts/test_tree_documents.sh` (2071 checks).


## Botanical evolution additions (TreeDocument v3 / FoliageDocument v2)

`.vkfoliage` remains version 2 with the extended `FoliageParameters` fields
below. Tree wood/bark semantic material identity lives only in v3
`.vktree` `parameters.materials`; sidecar loading updates `parameters.foliage`
only and does not overwrite the six material slots.

The tree-owned foliage model was extended without changing the 80-byte
`FoliageInstance` card ABI, the six-cell leaf atlas families, the shared
template path or the impostor bake contract:

- `FoliageShape` adds `Compound`, `Serrated`, `Palmate`, `Cordate` and
  `Paddle` after the historical Round/Elliptic/Lanceolate/Lobed/Needle values.
- `FoliageParameters` adds morphology (`marginSerration`, `tipPointedness`,
  `leafCurvature`, `midribDepth`, `veinDensity`, `compoundLeaflets`),
  orientation/fill (`orientationTilt`, `clusterOverlap`,
  `leafAttachAngleDeg`, `innerDensity`, `outerDensity`, `sunDensity`,
  `shadowDensity`), a multi-tone palette (`youngColor`, `oldColor`, `sunColor`,
  `shadowColor`, `springColor`, `winterColor`, existing `autumnColor`) and
  seasonal density scales (`springDensityScale`, `autumnDensityScale`,
  `winterDensityScale`) plus `evergreen`. All defaults are neutral so legacy
  `TreePreset` foliage and v1 `.vkfoliage` documents behave compatibly.
- `FoliageCluster` stores evaluated `ageTint`, `sunTint`, `season`,
  `leafShape` and `color` (in addition to legacy `tint`/half extents).
  `TreeGenerator::adaptClusterForArchitecture` applies shape aspect factors,
  orientation tilt, droop, density weighting by inner/outer and sun/shadow,
  young/old/sun/shadow palette blending and seasonal tint; the preview uses
  explicit cluster color when present.
- Seasonal generation (`TreeSeason` Spring/Summer/Autumn/Winter): evergreen
  species retain a reduced winter canopy (`winterDensityScale`, at least 72%
  for evergreen profiles); deciduous species drop their clusters in winter
  (profiles may override winter density for marcescent/tropical taxa); spring
  uses the spring density/color; autumn applies the autumn palette/mix and
  `autumnDensityScale`. Seasonal selection is deterministic and affects only
  foliage/features, never branch topology.
- `FoliageDocument` is now `vulkan-foliage` v2 and serializes/validates the new
  fields while loading v1 documents with historical defaults.
- The runtime leaf-cluster builder `SdfVegetationSceneBuilder` and shared SDF
  vegetation shaders are owned by the app/stadium-pitch teams and remain
  unchanged here; they continue to consume the existing cluster geometry and
  primary/secondary palette. Extended fields are available to cards,
  previews, impostors, v2 documents and VK model metadata, with future runtime
  consumption coordinated by the main integrator.
