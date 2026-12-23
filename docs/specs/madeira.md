# Madeira satellite scene

`Madeira` is the engine's Atlantic archipelago scene: the island of Madeira, the
Desertas and Porto Santo, built from three Copernicus GLO-30 DSM tiles, the
Atlantic water volume and a scene-local biome forest placed inside the mapped
OpenStreetMap woodland, dense where the OSM cover is dense.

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
assets/osm/heightmaps/madeira/N32W018.tif, N32W017.tif, N33W017.tif
   Copernicus DEM GLO-30, 30 m DSM, WGS 84, 1 x 1 degree COGs
        │  runtime libgdal: GDALOpen each tile one by one,
        │  GDALBuildVRT mosaic, GDALWarp to UTM zone 28N at 200 m
        ▼
in-memory 560 x 440 Float32 grid (112 x 88 km)
        │  sea/nodata <= 0 m -> flat -200 m seabed
        ▼
src/core/math/RasterHeightFunction → src/geometry/sdf/primitives/SatelliteDistance
        │  intersect with the 112 x 88 km map box
        ▼
octree SDF terrain (MadeiraBrush -> OSM woodland, LandBrush fallback)
        │  map-box slab from the seabed to y = 0
        ▼
octree water layer (Atlantic, y = 0 surface)

OpenStreetMap Overpass (landuse=forest / natural=wood)
        │  scripts/fetch_osm_forest.py --site madeira (bbox + UTM 28N crop + multipolygons)
        ▼
assets/osm/forest/madeira_forest.geojson (ODbL, staged to bin/assets/osm/forest/)

OpenStreetMap Overpass (reservoirs/lakes + river/stream/levada centrelines)
        │  scripts/fetch_osm_water.py --site madeira
        ▼
assets/osm/water/madeira_water.geojson (ODbL, staged to bin/assets/osm/water/)
        │  OsmWaterAreas: DEM filter > 1 m, UTM 28N, 100 m union mask
        ▼
InlandWaterStamp::stampInlandWater: reservoir lake prisms in the transparent layer
        │  (SimpleBrush(1), 8 m tiles, highest shore fill, 28 m boost)
InlandWaterStamp::paintInlandRivers: rivers/levadas painted into the opaque terrain
        │  (PaintSignedDistanceOperation, 8 m tiles, material/HSV only;
        │   RiverPaintBrush preserves terrain material + reserved HSV marker)
        ▼
RiverSurface.glsl: flowing 3D water texture over the terrain surface
           (downhill flow from geomN.xz advected with sky.windTime)
```

A scene-forest build publishes about 3.26M nodes across the terrain, water and
nine scene-local forest roots, with no pruning (77.7% of the 4.19M table cap). The scene is deliberately not a
prebuilt wide GeoTIFF: `MadeiraTerrain` passes
the three source tiles to `RasterHeightFunction`, which opens them one by one,
mosaics them in a VRT and performs the UTM 28N warp in memory. The files live in
[`assets/osm/heightmaps/madeira/`](../../assets/osm/heightmaps/madeira/README.md); the reproducible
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
(`≈33.07 N`). The crop georeference, elevation ranges and Atlantic ocean-slab parameters live in `assets/geo/madeira.vkgeo`, referenced by `madeira.vkscene` `sceneConfiguration.georeference`.

## Terrain and water

Layer 0 is the terrain SDF, clipped to the 112 x 88 km map box. Layer 1 is a
400 x 400 km Atlantic slab at 2 km leaves, from `-2000 m` up to the `y = 0`
surface, so the ocean reaches the far plane instead of ending at the terrain
crop; the terrain occludes it over the islands.

The DSM includes vegetation and buildings. At 200 m the difference from a
bare-earth DTM is small; Madeira is predominantly natural terrain.

Inland water is loaded from `assets/osm/water/madeira_water.geojson`: the
reservoirs and lakes plus the island's river, stream and levada/canal
centrelines are projected to UTM 28N, filtered to features above 1 m DEM
height and union-filled into a 100 m `WaterMask` for coverage stats.
Representation is split by feature type:

- **Lakes/reservoirs** stay thin transparent water prisms: `stampInlandWater()`
  in `src/world/scenes/InlandWaterStamp` stamps each ring into the **transparent**
  layer on 8 m tiles with `SimpleBrush(1)`, filled to the highest sampled shore.
  Each edge gets the 28 m visibility radius boost (4 m base + 24 m extra;
  `VULKAN_OSM_WATER_RADIUS=<metres>` overrides it). Lakes are never cut out of
  the opaque terrain.
- **Rivers/streams/levadas** are no longer carved or represented as transparent
  water-layer SDF ribbons. After the terrain stamp, `paintInlandRivers()` paints
  each centreline longer than 500 m into the **opaque terrain octree** with
  `PaintSignedDistanceOperation`: the operation leaves every stored SDF value
  bit-identical (no geometry change) and repaints only the touched terrain
  nodes at the `riverPaint.tile` lattice (default 8 m). The OSM polyline is
  resampled every 10 m, widened to at least `riverPaint.width` (default 48 m;
  wider OSM `width` tags win) and swept as a vertical ribbon slab that covers
  the terrain surface across the corridor. `RiverPaintBrush` delegates the
  material index to `MadeiraBrush`, preserving the laurisilva/plantation Forest
  Floor material or the `LAND_BRUSH_INDEX` classifier fallback, and writes the
  reserved marker HSV `(-720, 4, 4)` outside the valid authored HSV range.
- `shaders/includes/octree/RiverSurface.glsl` detects that marker in the solid
  shading hook and composites a continuous 3D procedural water texture over the
  already-sampled terrain material/texture (preserving base detail in shallow
  water and wet banks): anisotropic Perlin/fBm flow bands and ripples are
  advected downstream with `sky.windTime` along `normalize(geomN.xz)` (which
  points downhill for a heightfield), flow speed scales with slope, steep
  reaches add foam/whitewater, and roughness/reflection strength feed the
  existing lighting, shadow, GI and Fresnel reflection paths. No UV tiling,
  seams, geometry carving or water-pass river slab is involved.
- `sceneConfiguration.riverPaint` in `madeira.vkscene` configures
  `{enabled, width, flowSpeed, waterColor, foam, wetness, tile}` (defaults
  `true, 48, 2.4, [0.045,0.095,0.115], 1, 1, 8`). `VULKAN_NO_INLAND_WATER`
  (non-zero first character) skips both lake stamping and river painting for
  load-time A/B runs; `sceneConfiguration.riverPaint.enabled=false` skips only
  river painting.

## Forest

The same mask paints the terrain: `MadeiraBrush` paints the **Forest Floor
Material Group** on every node whose centre falls inside mapped woodland
(`Forest_Floor_004`, `Ground_Forest_002` and `Ground_Forest_003` picked per node
from a hash of the cube centre, so the woods show all of the group's variations
and its group mixer instead of one repeating pack) and returns the
`LAND_BRUSH_INDEX` sentinel everywhere else, so the per-vertex LandBrush
classifier still paints the island's height/slope biomes outside the woods. Without the extract (or with an empty one) the brush paints no override
and the scene renders exactly as with LandBrush.

`MyApp` creates the nine scene-local biome layers (ids 3..11) before the
content build because `SceneType::sceneForest` is true for Madeira. After the
terrain, `MadeiraTerrain` loads `assets/osm/forest/madeira_forest.geojson` through
`OsmForestAreas`: the 749 mapped `landuse=forest` / `natural=wood` areas
(~160 km²) are projected to UTM 28N and rasterized into a 100 m `ForestMask`.
That mask is handed to `sceneforest::build` as `BuildSettings::forestMask`, so

- only coarse cells and final trunks inside mapped woodland are accepted,
- the grass-material gate is replaced by a land/slope gate, because the
  laurisilva sits on steep slopes the material gate classifies as rock,
- the mapped woodland is covered by a **full-density scatter**: every eligible
  64 m cell produces one jittered candidate, the three family passes split the
  cells with a deterministic hash so together they cover each cell exactly once,
  and candidates are visited in hash order so a capped budget spreads over the
  whole region instead of filling the grid row by row, and
- the authored total budget is 13,100 trees per family (39,300 instances;
  logged as `[MadeiraForest] <n> instances across 3 families x 3 generations`;
  the mapped cover decides the exact count), clamped by
  `sceneforest::memorySafeTreesPerFamily()` to a host-memory-safe budget and
  the measured 15,000-tree complete-render ceiling before the build starts.
  The guard logs `[forest] memory guard` when it lowers the request;
  `VULKAN_TREES_PER_FAMILY` overrides the authored value and bypasses the
  guard for density measurements.

The scatter therefore follows the real north-slope laurisilva and the island's
plantations rather than a noise field, while the DEM supplies the terrain and
the billboards/cards follow the same near/far hand-off as the other scenes. The
thirty-six-per-family default (108 instances) remains the shared default used by
Main. `VULKAN_NO_TREES=1` skips the forest entirely.

The nine forest roots are the trailing raymarch roots, so the per-frame
visibility pass trims the shader root count at the default camera. At the
15,000-instance default the scene's terrain + water table is 5.36M nodes /
73 % of the 7.34M cap before the forest SDF attaches; the forest stamp takes
about 16 minutes and the final capped table is 7.34M nodes (100 %, 13.96M
pruned surface children). See
the handbook vegetation/forest chapter
[`21-vegetation-trees-foliage.tex`](../handbook/chapters/world/21-vegetation-trees-foliage.tex)
for the measured scaling, the node/memory/card walls and the options to raise
the ceiling.

## Camera

The scene opens 18 km south of Funchal at 2.2 km altitude, looking north across
Madeira with Porto Santo in the distance. The far plane is 180 km so the whole
archipelago is visible and the ocean reaches the horizon.

## Files

| File | Role |
|---|---|
| `src/world/scenes/components/MadeiraTerrain.hpp` | Terrain/water stamping, OSM wood/water masks, lake stamping and opaque-terrain river painting, scene-forest build, tile discovery, impostor/foliage bindings and camera pose. |
| `scenes/BiomeForestBuilder.hpp/.cpp` | Shared scene-local forest placement, tree generation, impostor bake, SDF stamp and leaf-card build. |
| `assets/scenes/madeira.vkscene` | UTM 28N centre/crop/grid/elevation/ocean/forest configuration and `.vksettings` paths. |
| `src/app/scenes/SceneTypeRegistry.cpp` | Registers the `madeira` scene type. |
| `models/infrastructure/OsmForestAreas.hpp/.cpp` | Woodland polygon reader and `ForestMask` rasterizer. |
| `models/infrastructure/OsmWaterAreas.hpp/.cpp` | Lake/river reader, DEM filter and union `WaterMask` rasterizer; `forEachLake` feeds transparent lake prisms and `forEachRiver` feeds painted terrain rivers. |
| `scenes/InlandWaterStamp.hpp/.cpp` | `stampInlandWater`: lake-only transparent water prisms on 8 m tiles (`SimpleBrush(1)`, highest shore sample, 28 m lake boost via `VULKAN_OSM_WATER_RADIUS`). `paintInlandRivers`: material-only `PaintSignedDistanceOperation` river paint into the opaque terrain at 8 m tiles (min width 48 m, 10 m resampling, >500 m rivers) with `RiverPaintBrush` preserving the terrain material and writing the reserved HSV marker; no geometry carve. |
| `scenes/RiverSurfaceConfig.hpp/.cpp` | CPU configuration/constants/marker helpers and downhill-flow math for painted rivers; parses/serializes `sceneConfiguration.riverPaint`. |
| `geometry/brushes/brush/RiverPaintBrush.hpp/.cpp` | Opaque-terrain river brush: delegates the material index to `LisbonBrush`/`MadeiraBrush`/`LandBrush` and writes the `(-720, 4, 4)` HSV marker. |
| `shaders/includes/octree/RiverSurface.glsl` | Procedural flowing-water surface helper (3D advected flow bands/ripples/foam over base terrain shading, downhill from `geomN.xz`); hook in `shaders/includes/octree/API.md`. |
| `tests/river_surface_test.cpp`, `scripts/test_river_surface.sh` | CPU contract test for lake/river separation, paint-only geometry invariance, marker/brush preservation, flow math, config round-trip and shader source/compile checks. |
| `assets/osm/forest/madeira_forest.geojson` | OSM woodland extract loaded at runtime (ODbL). |
| `assets/osm/water/madeira_water.geojson` | OSM lake/reservoir/riverbank and river/stream/canal extract loaded at runtime (ODbL). |
| `assets/osm/heightmaps/madeira/N32W018.tif` | Copernicus GLO-30 tile, western Madeira. |
| `assets/osm/heightmaps/madeira/N32W017.tif` | Copernicus GLO-30 tile, central/eastern Madeira and Desertas. |
| `assets/osm/heightmaps/madeira/N33W017.tif` | Copernicus GLO-30 tile, Porto Santo. |
| `assets/osm/heightmaps/madeira/README.md` | Provenance, checksums and regeneration. |
| `scripts/fetch_madeira_dem.sh` | Reproducible tile download and checksum check. |
| `scripts/fetch_osm_forest.py --site madeira` | Reproducible Overpass download, crop and multipolygon assembly for the woodland extract. |
| `scripts/fetch_osm_water.py --site madeira` | Reproducible Overpass download, crop and conversion for the inland-water extract. |

Headless benchmark matrices may set `VULKAN_NO_INLAND_WATER=1` to skip the
CPU-heavy OSM inland-water lake stamping and river painting (735 inland-water
bodies on Madeira) while keeping the identical default scene when unset; the
skip is recorded in the load log.

See also [assets/osm/heightmaps/README.md](../../assets/osm/heightmaps/README.md),
[assets/osm/forest/README.md](../../assets/osm/forest/README.md),
[src/core/math/README.md](../../math/README.md),
[src/geometry/sdf/primitives/README.md](../../sdf/primitives/README.md) and
[src/world/scenes/README.md](../../scenes/README.md).
