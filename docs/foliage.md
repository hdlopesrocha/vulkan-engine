# Instanced tree foliage

Status: implemented in `foliage/`, `vulkan/renderer/foliage/`,
`shaders/renderer/foliage/`, `widgets/FoliageWidget.{hpp,cpp}`,
`utils/LayerFoliage.hpp`, `scenes/GlobalTrees.hpp`, `scenes/TestSceneLoader.hpp`
and `MyApp.cpp`.

The procedural trees already own a foliage-cluster description: `tree::TreeHandler`
exposes the clusters that `TreeGenerator` placed on the outer branches. The
instanced leaf-card pass turns those clusters into world-space cards, so the
same tree has:

- SDF branch capsules for the near raymarched mesh (no SDF leaf volumes),
- one impostor atlas for the far billboard hand-off, and
- instanced leaf cards that are the sole near representation of leaves and add
  their silhouette and motion at close range.

All three representations use the same generated tree and the same world
transform, so they line up without a separate placement pass.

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

The impostor bake in `utils/TreeImpostor.cpp` samples the same colour, normal and
params maps for its leaf cards, so the near cards and the far billboards share
the same leaf art and per-card tint. The cluster canopy supplies a macro normal
and the leaf normal map adds the leaf-scale orientation; both are captured with
a leaf/trunk mask and depth-based AO into a half-resolution shading atlas. The
runtime re-lights those inputs with the live sun instead of baking a fixed
light into the albedo.

## CPU builder

`foliage::FoliageSystem` is Vulkan-free and deterministic:

- `buildTree()` / `appendTree()` walk `tree.generator.foliage`; each selected
  cluster emits `cardsPerCluster` cards. `density` thins whole clusters.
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
  cards never reach the instance buffer (see "Build-time card LOD" below). The
  default keeps every card.
- `buildAll()` repeats the per-spot path into one flat vector; the static
  helpers are re-entrant, so scene loaders can build tree layers on parallel
  workers.
- The same settings/seed produce the same cards in the same order, including
  the ranks.

`GlobalTrees` builds one `LayerFoliage` per biome tree layer, and
`TestSceneLoader` builds one for the selected Test-scene tree shape. Both retain
the source `TreeHandler`, the exact world transform used for the SDF stamp and
the impostor bake, the family and a seed. `GlobalTrees::publish` attaches the
nine global assets directly to the shared layers (they are app-owned, not
loader bindings); `TestSceneLoader` still uses
`SceneLoaderCallback::layerFoliage()`.
The stamp workers also fill `LayerFoliage::instances` for the same transforms.
`MyApp::refreshTreeFoliageAssets` publishes those vectors verbatim when the
asset is current and the builder settings are clean (the normal content-ready
path). It walks the retained trees again only when `foliageSettingsDirty_` says
the editor changed a builder value, when the asset's `settingsHash`
(`foliage::hashSettings()`) no longer matches the live settings (the load-time
race), or when an asset carries transforms without cards (the Test loader).
The rebuild stays on the render thread but is now the editor-change path only.
The flat vector is uploaded through `FoliageRenderer::setInstances()`.

## Rendering

`FoliageRenderer` is owned by `SceneRenderer`. It loads the three atlas PNGs
with `stb_image`, creates the array images/sampler/descriptor set and the
instanced quad pipeline, and draws inside the solid colour+depth scope after
the tree impostors. Cards are two-sided alpha cutouts: depth test and depth
write, no blending, so they composite with terrain like the SDF tree.

The leaf-card template is shared by every tree and species: one unit quad with
4 vertices (`position.xy + uv`, 64 B) and 6 `uint32` indices (24 B) is created
once, and each card is an 80-byte instance (`FoliageInstance`) carrying its
world centre/frame, size, tint, packed atlas cell/rank, stiffness and wind
phase. `FoliageInstance` is byte-for-byte the vertex-shader instance layout, so
`setInstances()` uploads the CPU vector verbatim; no per-tree or per-species
vertex/index buffer exists. The whole scene's cards are one global instance
list, one indexed instanced draw (`vkCmdDrawIndexed(6, visibleCards, 0, 0, 0)`),
and the static geometry stays 88 B while only the instance buffer grows with
the tree/card count. Different leaf types are atlas array layers selected by
`atlasCell`, not separate geometry templates.

The vertex shader expands the shared unit quad around each world-space card and
applies two wind terms:

- a height/stiffness-based sway around the static branch SDF, and
- a per-card flutter driven by the live time, wind direction/strength and the
  card phase.

### Per-card LOD

The cards are all uploaded as one 161k-instance draw; the LOD happens in the
vertex stage so dropped cards never rasterise (no extra compute or indirect
pipeline). `axisZCell.w` carries the packed cell + rank from
`models/tree/foliage/FoliageLeafType.hpp`; the shader extracts both. It computes the card's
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
crowns. The choice only changes fragments, not the uploaded instance buffer,
the card order or the ranks.

### Build-time card LOD

The vertex LOD above never removes a card from the instance buffer, so the
near-crown layers stay dense. `FoliageSettings::cardLod`
(`models/tree/foliage/FoliageCardLod.hpp`) is the complementary CPU-side cap
added for the iteration-4 crown-overdraw item (T13): it decides which ranks the
builder emits at all. `sceneforest::build` passes each tree's trunk distance
from `BuildSettings::preferredCenter` (the loader camera for Lisbon/Madeira, the
Main map origin for the app-global forest) and reads two diagnostic overrides:

| Knob | Default | Effect |
|---|---|---|
| `VULKAN_FOLIAGE_CARD_RANKS` | unset = 16 | Global rank cap, 1..16. 8 keeps half of every cluster's cards, 4 a quarter. |
| `VULKAN_FOLIAGE_CARD_LOD` | unset = off | `<metres>[:<far ranks>]`. Trunks at or beyond the distance use the far cap; the bare distance implies 4 ranks, e.g. `VULKAN_FOLIAGE_CARD_LOD=250` or `VULKAN_FOLIAGE_CARD_LOD=250:6`. |

The T13 decision is to keep the build-time cap opt-in: the runtime 16/8/4
projected-size LOD is already the default, and the p99 overdraw tail is the
near crowns that deliberately keep all 16 ranks. The measured evidence and the
visual gate are in [`performance.tex`](performance.tex) T13 and
[`../models/tree/foliage/README.md`](../models/tree/foliage/README.md).

The distance is measured from the build view centre, not the live camera: Main
has no loader camera and uses its map origin, Lisbon/Madeira use their
`cameraPose().position` at load. A tree that was far at load therefore stays
capped when the player walks up to it, so a view-independent gate should use the
global cap, and a distance ring should sit well outside the content the default
camera keeps. The runtime impostor hand-off (`impostorDistance`) is untouched
and still owns the far range.

The cap is applied after the card's RNG draws, so the surviving vector is
exactly the uncapped vector minus whole ranks: same order, same centre, size,
tint and packed cell. With both knobs unset the policy is off, the builder emits
all 16 ranks and the card vector, counts and `hashSettings()` are identical to
the pre-LOD output. The env overlay is deliberately not written into
`settings.foliage`, so `LayerFoliage::settingsHash` still matches the live
settings and `MyApp` reuses the reduced worker-built vector instead of
rebuilding full cards. The Test loader and the editor rebuild do not apply the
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

The gate is unchanged: dump with `VULKAN_DUMP_FOLIAGE`, replay
`docs/renderdoc/tools/overdraw_heatmap.py --maximal` and compare the
`overdraw_cork.csv` percentiles, card count and cork screenshot against the
uncapped run. `cullDistance` and the impostor hand-off are untouched; the cap
only changes how many cards exist to draw.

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
Main/Open World adopts them; Lisbon/Madeira build the same nine assets as
scene-local layers through `sceneforest::build` on their own DEM. All three
reuse one `BiomeTreeCache`: the first forest generates the nine `TreeHandler`s
and bakes their shared `LayerImpostorAtlas` data, and later scenes only create
per-scene billboard/leaf-card instances. With the
default sixteen cards per cluster and the denser foliage clusters, the first
publish produces about **161,664 card instances** (10,104 clusters × 16) in one
instanced draw for the shared forest (a scene forest builds the same bottom-up
card vectors for its own layers). That count assumes the build-time card LOD is
off; an enabled cap reduces it and the `[foliage] tree cards:` / per-unit
`cards` fields report the reduced number.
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
rebuilds the cards: it
concatenates the nine worker-built `LayerFoliage::instances` vectors and
uploads them. On the debug binary that path measures **8–14 ms build** (the
concatenate), **0.1–0.2 ms drain** and **14–23 ms upload** for 161,664 cards,
versus the previous **316 ms** render-thread rebuild. The rebuild now only runs
when `foliageSettingsDirty_` or a `settingsHash` mismatch reports an editor
change after the loader's snapshot, or for the Test loader's transform-only
asset. `MyApp` still drains the frame slots before replacing the buffer; the
build/drain/upload timers stay in the `[foliage] tree cards:` log line, which
also reports how many layers were reused vs rebuilt.

On the GPU the card cost is view-dependent. At the Main benchmark camera the
whole forest adds about **0.35 ms** per frame; inside the cork grove the cards
added about **41.3 ms** to the solid pass before the card LOD. The per-card LOD
above drops the upper ranks as projected size falls, so the second ring draws
half the cards and the far ring a quarter; the near ring is unchanged. Nine
**3072×1024** impostor albedo atlases cost **144 MiB** of GPU images (plus the
CPU copies) and their **1536×512** shading atlases add about **27 MiB**.
`VULKAN_NO_FOLIAGE=1` is a headless draw-only gate for that A/B; it keeps the
branch SDF and the impostors and disables only the card draw.
