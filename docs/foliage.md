# Instanced tree foliage

Status: implemented in `foliage/`, `vulkan/renderer/foliage/`,
`shaders/renderer/foliage/`, `widgets/FoliageWidget.{hpp,cpp}`,
`utils/LayerFoliage.hpp`, `utils/MainSceneLoader.hpp`,
`utils/TestSceneLoader.hpp` and `MyApp.cpp`.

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
`textures/foliage/source/Leaf001..Leaf003` and writes
`textures/foliage/atlas/leaf_atlas_{color,normal,params}.png`:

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
- `buildAll()` repeats the per-spot path into one flat vector; the static
  helpers are re-entrant, so scene loaders can build tree layers on parallel
  workers.
- The same settings/seed produce the same cards in the same order.

`MainSceneLoader` builds one `LayerFoliage` per tree layer, and
`TestSceneLoader` builds one for the selected Test-scene tree shape. Both retain
the source `TreeHandler`, the exact world transform used for the SDF stamp and
the impostor bake, the family and a seed. `Layer::foliage()` exposes it, and
`SceneLoaderCallback::layerFoliage()` attaches it after the content build.
`MyApp` rebuilds the flat card vector when the asset or the editor settings
change, then uploads it through `FoliageRenderer::setInstances()`.

## Rendering

`FoliageRenderer` is owned by `SceneRenderer`. It loads the three atlas PNGs
with `stb_image`, creates the array images/sampler/descriptor set and the
instanced quad pipeline, and draws inside the solid colour+depth scope after
the tree impostors. Cards are two-sided alpha cutouts: depth test and depth
write, no blending, so they composite with terrain like the SDF tree.

The vertex shader expands a unit quad around each world-space card and applies
two wind terms:

- a height/stiffness-based sway around the static branch SDF, and
- a per-card flutter driven by the live time, wind direction/strength and the
  card phase.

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

The Main scene builds nine tree layers. With the default sixteen cards per
cluster and the denser foliage clusters, the first load publishes about
**161,664 card instances** (10,104 clusters × 16) in one instanced draw. The
CPU card vector is rebuilt only when a layer asset or a builder setting
changes; `MyApp` drains the frame slots before replacing the buffer.
`FoliageSettings::cullDistance` (default 2500 m) shrinks cards at the edge so
the cutout disappears without a hard alpha pop; `MyApp` caps it at
`Settings::impostorDistance` so cards hand over to the billboards at the same
range as the real SDF tree.

A debug Main build measures **21.4–22.8 s** total load and **13.7–14.5 s** for
the nine forest layers: **8.7–9.2 s** for the 36-view impostor bake phase
(**8.3 s** with the `VULKAN_BAKE_VIEW_WORKERS=8` diagnostic), **5.2 s** for the
stamp phase, and about **0.32 s** on the render thread for the flat card
rebuild. The bake is the dominant new CPU cost; the `MainSceneLoader` split
keeps it out of the octree stamp pools. The render-thread rebuild is currently
duplicated work: the stamp phase already fills `LayerFoliage::instances`, but
`MyApp::refreshTreeFoliageAssets` rebuilds the same cards from the layer trees.
The performance audit tracks the removal as N1 in `docs/performance.tex`.

On the GPU the card cost is view-dependent. At the Main benchmark camera the
whole forest adds about **0.35 ms** per frame; inside the cork grove the cards
add about **41.3 ms** to the solid pass (227.28 ms frame with cards, 185.98 ms
with cards disabled, 119.61 ms with no trees). Nine **3072×768** impostor
albedo atlases cost **108 MiB** of GPU images (plus the CPU copies) and their
**1536×384** shading atlases add about **20 MiB**
(`VULKAN_NO_FOLIAGE=1` is a headless draw-only gate for that A/B; it keeps the
branch SDF and the impostors and disables only the card draw).
