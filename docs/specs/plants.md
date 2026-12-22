# Desert plant system

The desert plant system populates a distinct **Desert** biome with cacti and
varied Fibonacci-patterned plants. It reuses the biome-tree technique end to
end — one generated model per (family, generation), one whole-plant capsule
union stamped per instance, one shared leaf-card template per layer, one baked
12×4 impostor atlas per layer and per-placement billboard instances — so the
existing `TreeImpostorRenderer`, `FoliageRenderer`, Layer Render/Impostor gates,
raymarch table and grass-sampling exclusions all work without a new renderer.

Start it from **File → Generate Scene → Desert**, **File → Scene Tabs → New
Desert Tab**, or headlessly:

```sh
VULKAN_DESERT_SCENE=1 bin/app
VULKAN_GENERATE_SCENE=desert VULKAN_BENCH_EXIT_AFTER=4 bin/app
```

`VULKAN_NO_PLANTS=1` skips the plant population (terrain and rocks remain);
`VULKAN_PLANTS_PER_LAYER=<0..64>` overrides the default 10 instances per layer
(`VULKAN_PLANT_BAKE_UNITS=<1..8>` bounds the cache bake workers).

## Plant catalogue and Fibonacci patterns

The catalogue lives in [`src/world/plants/`](../../models/plants/README.md). The
golden angle is `2π(1 − 1/φ) = π(3 − √5) ≈ 137.5078°`; successive organs placed
at consecutive multiples of it never align.

| Family | Fibonacci pattern | Young / mature | Height (m) | Cards |
|---|---|---|---|---|
| Saguaro Cactus | 8/13 spiral ribs around the trunk, 21/34 spiral spines, 0/2 curved arms | 8/13 ribs, 21/34 spines, 0/2 arms | 3.0 / 5.2 | none (solid ribs/spines/arms) |
| Spiral Agave | 13/21 leaves at golden-angle azimuths, inner upright → outer splayed | 13 / 21 leaves | 1.4 / 2.2 | none (solid leaf capsules) |
| Flowering Yucca | 21/34 sword leaves in a golden-angle rosette; 13/21 flower clusters on a golden-angle spiral spike | 21 / 34 leaves, 13 / 21 clusters | 2.2 / 3.8 | Pine leaf cells, cream tint |
| Desert Sunflower | 13/21 flower clusters on a Fibonacci/Vogel disc (radius `√((i+0.5)/N)`); 8/13 leaves spiralling up the stem | 13 / 21 disc clusters, 8 / 13 stem leaves | 1.2 / 2.0 | Cork-oak leaf cells, golden tint |

Each plant is generated deterministically by `plantbiome::generatePlant()` as a
species-neutral `tree::TreeHandler`: standalone capsules are two-tree nodes
(root at `a` with parent `-1`, tip at `b` parented to it) so
`TreeHandler::segments()`, `TreeGeometry`, `applyToOctree`,
`FoliageSystem` and `treeimpostor::bakeAtlas` all operate on it unchanged.
The near SDF uses the green `Abstract_Organic_004` material (index 82). Models
are normalized to the origin/+Y and scaled to world metres by
`worldHeight / atlas.canonicalHeight`; `params.meshMinSize = 0.35 m` keeps thin
leaves and spines representable in the plant octrees.

## Desert biome scene

`DesertBiome` (`scenes/components/DesertBiome.hpp/.cpp`) generates:

- a 1.6 km square dune heightfield (`DesertDuneSurface`: low-frequency Perlin
  dunes with a flatter central showcase basin), clipped to a 1,600 × 256 ×
  1,600 m map box and stamped with `SimpleBrush(8)` (`Sand_007`);
- nine `RockChopDistanceEffect` ellipsoid outcrops placed on a Fibonacci disc
  and stamped with `SimpleBrush(15)` (`Canyon_Rock_001`);
- eight scene-local plant layers, created by `MyApp::ensureDesertPlantLayers`
  with the reserved ids **17..24** (after the Lisbon landmark range 12..16 and
  before no other scene-local group), named
  `"Saguaro Cactus - Young"` … `"Desert Sunflower - Mature"`.

The plant layers are ordinary Solid layers in the scene layer list (they appear
as rows in the Layers widget with independent Render/Impostor checkboxes).
`MyApp::removeDesertPlantLayers` drops stale ones when the same tab is
regenerated as another scene type; saved bundles that keep the plant layer
names reload them with their reserved ids through
`plantbiome::plantLayerIndexForName()`.

## Instances and impostors

The exact same instance/impostor technique used by the biome trees is applied
per plant layer:

1. **Shared model cache** — `PlantCache` (`scenes/PlantCache.hpp/.cpp`)
   generates the eight `TreeHandler` plants once and bakes their 12×4 albedo +
   half-resolution shading `LayerImpostorAtlas` with the plant overload
   `treeimpostor::bakeAtlas(handler, seed, stemColor, foliageTint, leafCellBase)`
   (explicit leaf-atlas cell-pair base 0/2/4 instead of a tree family). The
   default four bake workers finish all eight in about 1 s and are shared by
   every Desert scene load.
2. **Placement** — `DesertBiome` places 10 spots per layer (two golden-angle
   showcase rings in the view ahead of the camera plus a Fibonacci-disc scatter
   over the map), rejecting spots inside rock exclusion radii, on slopes steeper
   than `normal.y < 0.86`, outside the height band, or closer than 13 m to an
   existing plant. Each layer logs
   `[DesertPlants] <layer>: N instances, ... capsules, ... clusters, <pattern>, height <m> m`
   and the total `[DesertPlants] 80 instances across 4 families x 2 generations`.
3. **Stamp** — every spot becomes a `treeimpostor::Spot` / `LayerImpostorInstance`;
   one uniform `Transformation` per instance is applied to the model once with
   `TreeHandler::applyToOctree` into the layer's octree (one whole-plant union
   per instance, material 82). The same transforms are stored on `LayerFoliage`.
4. **Impostors** — each layer gets one `LayerImpostor` sharing the cached
   `LayerImpostorAtlas` with its own instance list and `impostorDistance = 65 m`.
   `TreeImpostorRenderer` uploads the eight atlases; `MyApp::updateTreeRealLayer`
   handles near/far hand-off and trailing-root/card trimming generically for
   every impostor layer, so no tree-specific family gate applies to plants.
5. **Leaf cards** — `LayerFoliage` carries the layer's `foliage::TreeFamily`
   cell pair, a per-layer `tint` (cream for yucca, golden for sunflower), one
   shared local-space card template built by `FoliageSystem::buildTemplate`,
   and the exact instance transforms. `FoliageRenderer` skips the empty card
   sets of cacti/agave and draws the yucca/sunflower cards; the baked impostors
   use the same leaf cells and tint.

## Integration points

- `scene::kDesertType = "desert"` in `SceneTypeRegistry::builtins()` creates a
  `DesertBiome` with `globalForest = false`, `sceneForest = false` and the
  warm `Desert Sun` light preset; `LoadOptions::plantCache` shares the app-owned
  `PlantCache`.
- `MyApp` creates `plantCache_`, adds the plant layers for `desert` in
  `prepareContentLoad`, cleans them up on type change, and exposes
  `VULKAN_DESERT_SCENE` / `VULKAN_GENERATE_SCENE=desert`.
- `src/app/controllers/VegetationSampler` skips `isPlantLayer(root.layerId)` roots alongside the
  tree roots so the grass sampler never seeds blades from plant capsules.
- `LocalScene::load` restores the reserved plant layer ids by matching the
  eight layer names; `SceneContentBuilder::layerImpostors()` /
  `layerFoliage()` attach the baked assets after the content build.

## Validation and files

- `scripts/test_plants.sh` — CPU-only test of the Fibonacci helpers, catalogue,
  deterministic generation, capsule geometry and an octree stamp
  (`tests/plant_test.cpp`, currently 246 checks).
- `scripts/test_desert.sh` — headless integration test: validation-clean run,
  eight cached models, 80 instances, eight octree layers, eight impostor
  atlases and uploaded leaf cards; saves `logs/desert/desert.png`.
- `src/world/plants/README.md`, `src/world/plants/API.md`, `src/world/scenes/README.md`,
  `src/world/scenes/API.md`, `src/core/io/API.md` (plant `bakeAtlas` overload and
  `LayerFoliage::tint`), `tests/README.md`, `scripts/README.md`.
