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

The impostor bake in `utils/TreeImpostor.cpp` samples the same three maps for
its leaf cards, so the near cards and the far billboards share the same leaf
art.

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
only the cards move.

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
cluster and the denser foliage clusters, the first load publishes about 162k
card instances in one instanced draw. The CPU card vector is rebuilt only
when a layer asset or a builder setting changes; `MyApp` drains the frame slots
before replacing the buffer. `FoliageSettings::cullDistance` (default 2500 m)
shrinks cards at the edge so the cutout disappears without a hard alpha pop;
`MyApp` caps it at `Settings::impostorDistance` so cards hand over to the
billboards at the same range as the real SDF tree.

`MainSceneLoader` separates generation/impostor baking from SDF stamping into
two worker phases. The bake is CPU-bound and runs four view workers per layer;
letting it overlap the per-octree stamp pools caused a 4-6x oversubscription
slowdown. With the split, a debug Main build measures about 19 s total load
(about 10 s for the nine forest layers, including the 36-view atlas bakes and
the 162k cards); a release build is substantially faster. The card build itself
is a small fraction of that; the atlas bake is the dominant new cost.
