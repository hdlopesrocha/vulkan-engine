# Lisbon satellite scene

`Lisbon` is the engine's real-world scene: a wide multi-tile EU-DEM elevation
raster around the Tagus estuary, the water volume, a scene-local biome forest
placed on the real DEM, and five landmark layers modelled from their documented
architecture and placed at their real UTM coordinates — the Sanctuary of Christ the King
(Cristo Rei), the Ponte 25 de Abril suspension bridge, the Castelo de São
Jorge, the Aqueduto das Águas Livres and the Padrão dos Descobrimentos.

Start it from **File → Generate Scene → Lisbon**, with the headless shortcut

```sh
VULKAN_LISBON=1 make run-debug
# or, for a self-exiting capture:
VULKAN_GENERATE_SCENE=lisbon VULKAN_BENCH_EXIT_AFTER=2 bin/app
```

or with the agent API:

```sh
python3 scripts/agent_client.py cmd '{"cmd":"scene.generate","type":"lisbon"}'
```

## Data pipeline

```text
assets/osm/heightmaps/lisbon/N*.zip (16 EU-DEM v1.1 tiles, 50 km x 50 km, 25 m, ETRS89-LAEA)
        │  runtime libgdal: GDALOpen each tile through /vsizip/,
        │  GDALBuildVRT mosaic, GDALWarp to UTM 29N at 125 m
        ▼
in-memory 320 x 400 Float32 grid (40 x 50 km)
        │  sea/nodata <= 0 m -> flat -200 m seabed
        ▼
src/core/math/RasterHeightFunction → src/geometry/sdf/primitives/SatelliteDistance
        │  intersect with the 40 x 50 km map box
        ▼
octree SDF terrain (LisbonBrush -> OSM woodland, LandBrush fallback)
        │  map-box slab from the seabed to y = 0 (terrain occludes land)
        ▼
octree water layer (Tagus + Atlantic, y = 0 surface)

OpenStreetMap Overpass (landuse=forest / natural=wood)
        │  scripts/fetch_osm_forest.py --site lisbon
        ▼
assets/osm/forest/lisbon_forest.geojson (ODbL, staged to bin/assets/osm/forest/)

OpenStreetMap Overpass (lakes/reservoirs/riverbanks + river/stream/canal)
        │  scripts/fetch_osm_water.py --site lisbon
        ▼
assets/osm/water/lisbon_water.geojson (ODbL, staged to bin/assets/osm/water/)
        │  OsmWaterAreas: DEM filter > 1 m, UTM 29N, 100 m union mask
        ▼
InlandWaterStamp::stampInlandWater: lake prisms in the transparent layer
        │  (SimpleBrush(1), 8 m tiles, highest shore fill, 28 m boost)
InlandWaterStamp::paintInlandRivers: rivers painted into the opaque terrain
        │  (PaintSignedDistanceOperation, 8 m tiles, material/HSV only;
        │   RiverPaintBrush preserves terrain material + reserved HSV marker)
        ▼
RiverSurface.glsl: flowing 3D water texture over the terrain surface
           (downhill flow from geomN.xz advected with sky.windTime)
```

The raster extent, vertical range, landmark coordinates and regeneration
command are documented in [`assets/osm/heightmaps/README.md`](../../assets/osm/heightmaps/README.md);
the crop georeference lives in `assets/geo/lisbon.vkgeo` (referenced by `lisbon.vkscene` `sceneConfiguration.georeference`) and landmark placement data lives in `assets/scenes/lisbon.vkscene` `sceneConfiguration.models` entries. The app links
libgdal when `pkg-config --exists gdal`, opens the 16 staged zips one by one,
builds a VRT mosaic and warps it to the scene grid at startup. The zips are the
only terrain source: there is no prebuilt wide GeoTIFF.

## Units, extent and tile size

World units are **metres**. The scene origin is UTM 29N
`(493600, 4283000)`, +X is east, +Z is south and Y is elevation. The crop spans
20 km west/east and 25 km south/north, i.e. **40 x 50 km** (2,000 km²), about
8.9x the old 15 x 15 km crop. It reaches the Tagus mouth, Almada/Pragal,
Setúbal, Montijo and the hills north of Lisbon; the zipped EU-DEM set does not
extend far enough west for Cascais/Sintra, so the crop is shifted east.

The target grid is 125 m. `RasterHeightFunction::minimumCellSize()` returns the
raster footprint, `SatelliteDistance::tileSize()` exposes it, and
`LisbonTerrain` uses that value for `Octree::apply`, the normal step and the
water bias. The source EU-DEM is 25 m; 125 m keeps the wider map inside the
raymarch node budget while the landmarks use their own finer SDF tiles.

## SDF construction

`SatelliteDistance` is an infinite heightfield SDF exposing
`HeightFieldSurface`; `LisbonTerrain` intersects it with a finite box and stamps
it into layer 0 with `LisbonBrush` (OSM woodland override, LandBrush fallback) and the `TriplanarMappingPainter`.

Layer 1 is the water volume: a solid map-box slab from the −200 m seabed up to
the `y = 0` surface. The opaque terrain is above the slab wherever there is
land, so it occludes the water naturally, while the slab top is the visible
Tagus/Atlantic surface. Layer 2 stays the video layer.

Inland water comes from `assets/osm/water/lisbon_water.geojson`: `OsmWaterAreas`
projects the lake/reservoir/riverbank polygons and the river/stream/canal
centrelines, drops features at or below 1 m DEM height (the Tagus estuary and
the Atlantic stay on the sea slab) and union-fills them into a 100 m
`WaterMask` for coverage stats. Representation is split by feature type:

- **Lakes/reservoirs** stay thin transparent water prisms: `stampInlandWater()`
  in `src/world/scenes/InlandWaterStamp` stamps each ring into the **transparent**
  layer on 8 m tiles with `SimpleBrush(1)`, filled to the highest sampled shore.
  Each edge gets the 28 m visibility radius boost (4 m base + 24 m extra;
  `VULKAN_OSM_WATER_RADIUS=<metres>` overrides it). Lakes are never cut out of
  the opaque terrain.
- **Rivers/streams/canals** are no longer carved or represented as transparent
  water-layer SDF ribbons. After the terrain stamp (and after the aqueduct
  valley cut), `paintInlandRivers()` paints each centreline longer than 500 m
  into the **opaque terrain octree** with `PaintSignedDistanceOperation`:
  the operation leaves every stored SDF value bit-identical (no geometry change)
  and repaints only the touched terrain nodes at the `riverPaint.tile` lattice
  (default 8 m). The OSM polyline is resampled every 10 m, widened to at least
  `riverPaint.width` (default 48 m; wider OSM `width` tags win) and swept as a
  vertical ribbon slab that covers the terrain surface across the corridor.
  `RiverPaintBrush` delegates the material index to `LisbonBrush`, preserving
  the woodland Forest Floor material or the `LAND_BRUSH_INDEX` classifier
  fallback, and writes the reserved marker HSV `(-720, 4, 4)` outside the valid
  authored HSV range.
- `shaders/includes/octree/RiverSurface.glsl` detects that marker in the solid
  shading hook and composites a continuous 3D procedural water texture over the
  already-sampled terrain material/texture (preserving base detail in shallow
  water and wet banks): anisotropic Perlin/fBm flow bands and ripples are
  advected downstream with `sky.windTime` along `normalize(geomN.xz)` (which
  points downhill for a heightfield), flow speed scales with slope, steep
  reaches add foam/whitewater, and roughness/reflection strength feed the
  existing lighting, shadow, GI and Fresnel reflection paths. No UV tiling,
  seams, geometry carving or water-pass river slab is involved.
- `sceneConfiguration.riverPaint` in `lisbon.vkscene` configures
  `{enabled, width, flowSpeed, waterColor, foam, wetness, tile}` (defaults
  `true, 48, 2.4, [0.045,0.095,0.115], 1, 1, 8`). `VULKAN_NO_INLAND_WATER`
  (non-zero first character) skips both lake stamping and river painting for
  load-time A/B runs; `sceneConfiguration.riverPaint.enabled=false` skips only
  river painting.

## Landmark layers

`MyApp::prepareContentLoad` appends five Solid layers by name before a Lisbon
build starts:

| Layer | Geometry | Real placement |
|---|---|---|
| `Cristo Rei` | 25 m square four-arch pedestal, 82 m statue platform, 28 m Christ figure (28 m arm span) | UTM `485096.48, 4281126.50`, 113 m plateau, facing north over Lisbon |
| `Ponte 25 de Abril` | 2,277.64 m steel truss, 1,012.88 m main span, 190.47 m towers, 70 m clearance, 24.5 m deck, two cable pairs | Tower midpoint UTM `484693.04, 4282340.12`, bearing 355.2° (4.8° west of north) |
| `Castelo de São Jorge` | 80.5 x 78.7 m mapped castelejo, 8 m wall-walk, 2 m curtain walls, 10 wall turrets + gatehouse keep + central tower, barbican/dry moat, timber hoardings and roofs | Main Gateway threshold UTM `488400.53, 4285002.79`, yaw 0 (plan already OSM-aligned) |
| `Aqueduto das Águas Livres` | documented 941 m / 35-arch arcade; modelled 384.86 m, 13-arch slice around the Arco Grande (28.86 m span, 65.29 m to the walkway), gallery, water channel and lanterns | Arco Grande over Avenida Calouste Gulbenkian, UTM `485277, 4286717`, arcade bearing 316°, yaw 2.339 rad |
| `Padrão dos Descobrimentos` | 46 x 20 m ship-prow ensemble, 52 m roof terrace, 33 figures (Henry 9 m, 32 lateral figures 7 m), sails, north facade and 50 m compass rose | Belém waterfront UTM `482109.8, 4282796.6`, prow bearing 165°, yaw 4.974188 rad; quay apron at +5 m because the 125 m DEM cell is water |

`LisbonTerrain::setSceneLayers` receives the positional layer ids/names, finds
those five layers and stamps them. All landmark layers use no-op chunk
collectors: their near representation is the octree raymarch table, not chunk
meshes. A `LayerImpostor` baked from the same canonical primitives is attached
through `layerImpostors()`; both Render and Impostor gates start on, so `MyApp`
can switch between the real raymarch root and the per-asset hand-off radius
(1.4 km Cristo Rei, 7 km bridge, 2.5 km castle, 5 km aqueduct, 2 km Padrão).
All five use the shared Render/Impostor gate pair: both on gives the automatic
near/far hand-off, Render off + Impostor on keeps the billboard at every
distance, and Render on + Impostor off keeps the real SDF at every distance.
The billboards are static (`sway = 0`) and have no foliage mask.

The castle is shown "like new" as a working 14th-century royal fortress:
Gothic curtain walls and towers, timber hoardings, stairs and roofs, an
interpretative garrison/service interior, and the barbican/moat. Its 125 m DEM
cell reads ~76 m; the builder seats it at 82 m so the stamped bedrock plinth
reaches the coarse terrain while the courtyard stays near the documented
hilltop. The aqueduct crosses the Alcântara valley, so the builder
cuts a shallow trench along the real arcade (floor at 55 m). The coarse DEM
ridge and the avenue bench would otherwise bury the Arco Grande; the 55 m floor
exposes the arch spring/crown while the lowest piers stay buried, as they are
under the modern avenue. The Padrão includes an estimated quay
apron at plaza level because the DEM cell there is open water.

The statue geometry follows the SIPA/official dimensions: four hollow corner
piers, a 9 m cross-shaped slot, semicircular arches with a 75 m crown, a 79.3 m
terrace, a 2.7 m statue platform and the 28 m figure with a fluted tunic, open
hands (2 m), no crown or halo, a 1.89 m Sacred Heart and three lightning rods.
The bridge model uses the Structurae span chain (98.64 + 483.42 + 1,012.88 +
483.42 + 2 x 99.64 m), a 10.7 m Warren truss, 16 m between truss planes,
24.5 m deck, two cable pairs 3.70 m apart and International Orange paint. The
aqueduct model uses the documented 941 m / 35-arch arcade (21 semicircular,
14 pointed) and the Arco Grande plaque dimensions, sampled as a 13-arch slice
on the straight first OSM segment. The Padrão uses the 52 m roof/terrace
height (OSM/PT infobox) rather than the 1960 sheet's 56 m, which includes the
~4–5 m quay plaza.

## Forest

The same 100 m mask paints the terrain: `LisbonBrush` paints the **Forest
Floor Material Group** on every node whose centre falls inside mapped woodland
(`Ground_Forest_003`, `Ground_Forest_002` and `Forest_Floor_004` picked per node
from a hash of the cube centre, so the woods show all of the group's variations
and its group mixer instead of one repeating pack) and returns the
`LAND_BRUSH_INDEX` sentinel everywhere else, so the per-vertex LandBrush
classifier still paints height, slope and biome outside the woods. A
missing or empty extract simply means "no OSM override" — the whole scene then
renders exactly as with LandBrush.

`MyApp` creates the nine scene-local biome layers (ids 3..11) before the
content build because `SceneType::sceneForest` is true for Lisbon. The builder
then calls `sceneforest::build` with the same `SatelliteDistance` that stamped
the terrain, and with `BuildSettings::forestMask` pointing at the 100 m
`ForestMask` built from `assets/osm/forest/lisbon_forest.geojson` (4,023 mapped
`landuse=forest` / `natural=wood` areas, ~252 km²). Placement is restricted to
mapped woodland and the grass-material gate becomes a land/slope gate. The
mapped woodland is covered by a **full-density scatter**: every eligible 64 m
cell produces one jittered candidate, the three family passes split the cells
with a deterministic hash so together they cover each cell exactly once, and a
capped budget is spread over the whole region by visiting the cells in hash
order. The nine tree models and impostor atlases come from the app-owned
`BiomeTreeCache`: the first forest (Main, Lisbon or Madeira) loads the nine
authored `.vktree` assets once (referenced `.vkfoliage` documents and the
`.vkmodel` tree documents listed by the scenes), and later scenes only create
instance lists and stamp the SDF. On the measured
Renoir host Lisbon's forest drops from 25.4 s (full bake) to 16.2 s when the
cache is warm. Each layer keeps its own `LayerImpostor` instances and
`LayerFoliage` cards over the shared atlas; the near SDF stays resident and the
billboard takes over at `Settings::impostorDistance`. The authored default requests
13,100 trees per family (39,300 total); `sceneforest::memorySafeTreesPerFamily()`
caps it to a host-memory-safe budget (and to the measured 15,000-tree complete
render ceiling) before the build starts, logging `[forest] memory guard` when it
does so. `VULKAN_TREES_PER_FAMILY` overrides the authored value and bypasses the
guard for density measurements; `VULKAN_TREE_MEMORY_BUDGET_MB` and
`VULKAN_TREE_MEMORY_GUARD=0` tune/disable the guard. `VULKAN_NO_TREES=1` skips
the forest entirely. The cache build and stamp phase
use the bounded `VULKAN_TREE_BAKE_UNITS` / `VULKAN_TREE_STAMP_UNITS` slots.
The handbook vegetation/forest chapter
[`21-vegetation-trees-foliage.tex`](../handbook/chapters/world/21-vegetation-trees-foliage.tex)
covers why the stamp,
the raymarch node cap and the leaf-card set -- not the placement -- decide how
far this budget can go.

The nine forest layers are appended after the five landmarks (ids stay 3..11),
so their roots form a contiguous tail. At the default camera the per-frame
visibility pass hides that tail and trims the shader root count from 16 to 6
(and the leaf-card instance count with it); the billboards own the distance
until the 1.10/1.30 hand-off hysteresis brings the real trees and cards back.
The measured default frame is now **0.999--1.004 s** at 1280x720, at the 1.0 s
acceptance target, with no real/card/billboard gap before the impostor distance.

## Raymarch budget

Terrain, water, the five landmark layers and the nine forest layers are
sixteen raymarch roots; the shader's `RM_MAX_ROOTS` is now 32 (T7), so the
scene sits at 50% root headroom. A
scene-forest Lisbon build publishes about 2.1M nodes, well below the current
`OctreeRaymarchRenderer::NODE_CAP = 7,340,032`.

## Camera

The scene opens north of the Cristo Rei cliff looking south-west across the
Tagus, with both western landmarks in frame and an 80 km far plane so the full
crop is visible. An explicit `VULKAN_CAMERA` override still wins.

## Files

| File | Role |
|---|---|
| `src/world/scenes/components/LisbonTerrain.hpp` | Terrain/water/aqueduct-cut stamping, OSM wood/water masks, lake stamping and opaque-terrain river painting, named landmark lookup, scene-forest build, impostor/foliage bindings and camera pose. |
| `scenes/BiomeForestBuilder.hpp/.cpp` | Shared scene-local forest placement, tree generation, impostor bake, SDF stamp and leaf-card build. |
| `assets/scenes/lisbon.vkscene` | UTM crop, raster/OSM paths, landmark placements/yaw/seeds/tints/hand-offs and document directories via `.vksettings`. |
| `assets/models/landmarks/cristo-rei.vkmodel` | Cristo Rei `.vkmodel` operations, materials and canonical impostor solids. |
| `assets/models/landmarks/ponte-25-abril.vkmodel` | Ponte 25 de Abril `.vkmodel` operations/graphs and main-span impostor solids. |
| `assets/models/landmarks/castelo-sao-jorge.vkmodel` | Castelo de São Jorge `.vkmodel` walls/towers/timber/interior operations and impostor solids. |
| `assets/models/landmarks/aqueduto-aguas-livres.vkmodel` | Aqueduto das Águas Livres `.vkmodel` arcade composition and impostor solids. |
| `assets/models/landmarks/padrao-descobrimentos.vkmodel` | Padrão dos Descobrimentos `.vkmodel` figures, compass rose and impostor solids. |
| `sdf/primitives/SatelliteDistance.*` | Raster-backed heightfield SDF (`SignedDistanceFunction` + `HeightFieldSurface`). |
| `sdf/primitives/CrenellatedWallDistanceFunction.*` | Crenellated curtain-wall primitive used by the castle. |
| `math/RasterHeightFunction.*` | GDAL `/vsizip/` tile mosaic + warp, GeoTIFF/PNG decode, world mapping, bilinear sampling and pixel footprint. |
| `assets/osm/heightmaps/lisbon/N*.zip` | Runtime EU-DEM source tiles (25 m, LAEA), opened one by one through GDAL `/vsizip/`. |
| `models/infrastructure/OsmForestAreas.hpp/.cpp` | Woodland polygon reader and `ForestMask` rasterizer. |
| `models/infrastructure/OsmWaterAreas.hpp/.cpp` | Lake/river reader, DEM filter and union `WaterMask` rasterizer; `forEachLake` feeds transparent lake prisms and `forEachRiver` feeds painted terrain rivers. |
| `scenes/InlandWaterStamp.hpp/.cpp` | `stampInlandWater`: lake-only transparent water prisms on 8 m tiles (`SimpleBrush(1)`, highest shore sample, 28 m lake boost via `VULKAN_OSM_WATER_RADIUS`). `paintInlandRivers`: material-only `PaintSignedDistanceOperation` river paint into the opaque terrain at 8 m tiles (min width 48 m, 10 m resampling, >500 m rivers) with `RiverPaintBrush` preserving the terrain material and writing the reserved HSV marker; no geometry carve. |
| `scenes/RiverSurfaceConfig.hpp/.cpp` | CPU configuration/constants/marker helpers and downhill-flow math for painted rivers; parses/serializes `sceneConfiguration.riverPaint`. |
| `geometry/brushes/brush/RiverPaintBrush.hpp/.cpp` | Opaque-terrain river brush: delegates the material index to `LisbonBrush`/`MadeiraBrush`/`LandBrush` and writes the `(-720, 4, 4)` HSV marker. |
| `shaders/includes/octree/RiverSurface.glsl` | Procedural flowing-water surface helper (3D advected flow bands/ripples/foam over base terrain shading, downhill from `geomN.xz`); hook in `shaders/includes/octree/API.md`. |
| `tests/river_surface_test.cpp`, `scripts/test_river_surface.sh` | CPU contract test for lake/river separation, paint-only geometry invariance, marker/brush preservation, flow math, config round-trip and shader source/compile checks. |
| `assets/osm/forest/lisbon_forest.geojson` | OSM woodland extract loaded at runtime (ODbL). |
| `assets/osm/water/lisbon_water.geojson` | OSM lake/reservoir/riverbank and river/stream/canal extract loaded at runtime (ODbL). |
| `assets/osm/heightmaps/README.md` | Provenance, licence, encoding and regeneration. |
| `scripts/fetch_osm_forest.py` | Reproducible Overpass download, crop and multipolygon assembly for the woodland extracts. |
| `scripts/fetch_osm_water.py` | Reproducible Overpass download, crop and conversion for the inland-water extracts. |

Headless benchmark matrices may set `VULKAN_NO_INLAND_WATER=1` to skip the
CPU-heavy OSM inland-water lake stamping and river painting (877 inland-water
bodies on Lisbon) while keeping the identical default scene when unset; the
skip is recorded in the load log.

See also [src/world/README.md](../../models/README.md),
[src/core/io/README.md](../../utils/README.md),
[src/geometry/sdf/primitives/README.md](../../sdf/primitives/README.md),
[src/core/math/README.md](../../math/README.md) and
[src/world/scenes/README.md](../../scenes/README.md).
