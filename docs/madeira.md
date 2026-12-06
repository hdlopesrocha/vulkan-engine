# Madeira satellite scene

`Madeira` is the engine's Atlantic archipelago scene: the island of Madeira, the
Desertas and Porto Santo, built from three Copernicus GLO-30 DSM tiles and
surrounded by the Atlantic water volume. There are no roads or landmark layers:
the terrain and the ocean are the scene.

Start it from **File → Generate Scene → Madeira**, or headlessly:

```sh
VULKAN_GENERATE_SCENE=madeira VULKAN_BENCH_EXIT_AFTER=2 bin/app
# keep the procedural forest out for a clean terrain capture:
VULKAN_GENERATE_SCENE=madeira VULKAN_NO_TREES=1 bin/app
```

or with the agent API:

```sh
python3 scripts/agent_client.py cmd '{"cmd":"scene.generate","type":"madeira"}'
```

## Data pipeline

```text
heightmaps/madeira/N32W018.tif, N32W017.tif, N33W017.tif
   Copernicus DEM GLO-30, 30 m DSM, WGS 84, 1 x 1 degree COGs
        │  runtime libgdal: GDALOpen each tile one by one,
        │  GDALBuildVRT mosaic, GDALWarp to UTM zone 28N at 200 m
        ▼
in-memory 560 x 440 Float32 grid (112 x 88 km)
        │  sea/nodata <= 0 m -> flat -200 m seabed
        ▼
math/RasterHeightFunction → sdf/primitives/SatelliteDistance
        │  intersect with the 112 x 88 km map box
        ▼
octree SDF terrain (LandBrush, TriplanarMappingPainter)
        │  map-box slab from the seabed to y = 0
        ▼
octree water layer (Atlantic, y = 0 surface)
```

The published table is about 2.19M nodes across the terrain, water and nine
scene-local forest roots, with no pruning. The scene is deliberately not a
prebuilt wide GeoTIFF: `MadeiraLoader` passes
the three source tiles to `RasterHeightFunction`, which opens them one by one,
mosaics them in a VRT and performs the UTM 28N warp in memory. The files live in
[`heightmaps/madeira/`](../heightmaps/madeira/README.md); the reproducible
download is `scripts/fetch_madeira_dem.sh`.

## Georeference

| Property | Value |
|---|---|
| Scene origin | UTM 28N `(333000, 3626500)` |
| Crop | 112 km east-west x 88 km north-south |
| Target grid | 560 x 440 at 200 m |
| Projection | EPSG:32628 (UTM zone 28N) |
| Elevation range | -200 m … 2000 m (Pico Ruivo ≈1862 m) |
| Map root | 262,144 m power-of-two cube |

World units are metres; **+X is east, +Z is south, Y is elevation**. The crop
covers Madeira (`-17.27…-16.28 E`), the Desertas and Porto Santo
(`≈33.07 N`). The constants live in `scenes/MadeiraGeoreference.hpp`.

## Terrain and water

Layer 0 is the terrain SDF, clipped to the 112 x 88 km map box. Layer 1 is a
400 x 400 km Atlantic slab at 2 km leaves, from `-2000 m` up to the `y = 0`
surface, so the ocean reaches the far plane instead of ending at the terrain
crop; the terrain occludes it over the islands.

The DSM includes vegetation and buildings. At 200 m the difference from a
bare-earth DTM is small; Madeira is predominantly natural terrain.

## Forest

`MyApp` creates the nine scene-local biome layers (ids 3..11) before the
content build because `SceneType::sceneForest` is true for Madeira. After the
terrain, `MadeiraLoader` calls `sceneforest::build` with the same
`SatelliteDistance` used for the terrain, so the groves follow the real 200 m
GLO-30 DSM instead of the shared Main layout. The builder places 36 trees per
family (108 total) and creates the per-scene impostor/leaf-card instances from
the app-owned `BiomeTreeCache`, which holds the nine baked `TreeHandler`s and
shared `LayerImpostorAtlas` data. The first forest pays the one-time ~10–12 s
model/atlas build; a Madeira forest after Main/Lisbon drops from 26.3 s to
17.5 s on the measured host. The near SDF and far billboards hand off at
`Settings::impostorDistance`. The placement respects the `LandBrush` material
bands, so the groves stay on the lower, grass/shrub slopes and avoid the steep
rock and snow above the tree line. `VULKAN_TREES_PER_FAMILY` changes the
budget and `VULKAN_NO_TREES=1` skips the forest.

The nine forest roots are the trailing raymarch roots, so the per-frame
visibility pass trims the shader root count from 11 to 2 at the default
camera and removes the matching leaf-card tail. The billboards stay active
until the hand-off hysteresis restores the real trees and cards together. The
measured default frame is **0.729 s** at 1280x720, below the 0.75 s acceptance
target.

## Camera

The scene opens 18 km south of Funchal at 2.2 km altitude, looking north across
Madeira with Porto Santo in the distance. The far plane is 180 km so the whole
archipelago is visible and the ocean reaches the horizon.

## Files

| File | Role |
|---|---|
| `scenes/MadeiraLoader.hpp` | Terrain/water stamping, scene-forest build, tile discovery, impostor/foliage bindings and camera pose. |
| `scenes/BiomeForestBuilder.hpp/.cpp` | Shared scene-local forest placement, tree generation, impostor bake, SDF stamp and leaf-card build. |
| `scenes/MadeiraGeoreference.hpp` | UTM 28N centre, crop, grid, elevation range and `utmToWorld`. |
| `scenes/SceneTypeRegistry.cpp` | Registers the `madeira` scene type. |
| `heightmaps/madeira/N32W018.tif` | Copernicus GLO-30 tile, western Madeira. |
| `heightmaps/madeira/N32W017.tif` | Copernicus GLO-30 tile, central/eastern Madeira and Desertas. |
| `heightmaps/madeira/N33W017.tif` | Copernicus GLO-30 tile, Porto Santo. |
| `heightmaps/madeira/README.md` | Provenance, checksums and regeneration. |
| `scripts/fetch_madeira_dem.sh` | Reproducible tile download and checksum check. |

See also [heightmaps/README.md](../heightmaps/README.md),
[math/README.md](../math/README.md),
[sdf/primitives/README.md](../sdf/primitives/README.md) and
[scenes/README.md](../scenes/README.md).
