# Lisbon satellite scene

`Lisbon` is the engine's real-world scene: a wide multi-tile EU-DEM elevation
raster around the Tagus estuary, the water volume, the OpenStreetMap main
highways cut into the terrain, a scene-local biome forest placed on the real
DEM, and five landmark layers modelled from their documented architecture and
placed at their real UTM coordinates — the Sanctuary of Christ the King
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
heightmaps/N*.zip (16 EU-DEM v1.1 tiles, 50 km x 50 km, 25 m, ETRS89-LAEA)
        │  runtime libgdal: GDALOpen each tile through /vsizip/,
        │  GDALBuildVRT mosaic, GDALWarp to UTM 29N at 125 m
        ▼
in-memory 320 x 400 Float32 grid (40 x 50 km)
        │  sea/nodata <= 0 m -> flat -200 m seabed
        ▼
math/RasterHeightFunction → sdf/primitives/SatelliteDistance
        │  intersect with the 40 x 50 km map box
        ▼
octree SDF terrain (LandBrush, TriplanarMappingPainter)
        │  OSM roads: additive asphalt bench (models/infrastructure/LisbonRoads)
        │  map-box slab from the seabed to y = 0 (terrain occludes land)
        ▼
octree water layer (Tagus + Atlantic, y = 0 surface)

heightmaps/lisbon/lisbon_wide.tif is optional: scripts/build_lisbon_dem.sh
generates the same grid as an offline cache/fallback.

OpenStreetMap Overpass (motorway/trunk/primary + links)
        │  scripts/fetch_lisbon_roads.py (bbox + UTM crop)
        ▼
roads/lisbon_highways.geojson   (ODbL, staged to bin/roads/)
```

The raster extent, vertical range, landmark coordinates and regeneration
command are documented in [`heightmaps/README.md`](../heightmaps/README.md);
the shared constants live in `scenes/LisbonGeoreference.hpp`. The app links
libgdal when `pkg-config --exists gdal`, opens the 16 staged zips one by one,
builds a VRT mosaic and warps it to the scene grid at startup. The committed
GeoTIFF is only a fallback when the zips are unavailable; the offline script
uses the same zips and the Python GDAL bindings for the seabed rewrite.

## Units, extent and tile size

World units are **metres**. The scene origin is UTM 29N
`(493600, 4283000)`, +X is east, +Z is south and Y is elevation. The crop spans
20 km west/east and 25 km south/north, i.e. **40 x 50 km** (2,000 km²), about
8.9x the old 15 x 15 km crop. It reaches the Tagus mouth, Almada/Pragal,
Setúbal, Montijo and the hills north of Lisbon; the zipped EU-DEM set does not
extend far enough west for Cascais/Sintra, so the crop is shifted east.

The target grid is 125 m. `RasterHeightFunction::minimumCellSize()` returns the
raster footprint, `SatelliteDistance::tileSize()` exposes it, and
`LisbonLoader` uses that value for `Octree::apply`, the normal step and the
water bias. The source EU-DEM is 25 m; 125 m keeps the wider map inside the
raymarch node budget while the landmarks and roads use their own finer SDF
tiles.

## SDF construction

`SatelliteDistance` is an infinite heightfield SDF exposing
`HeightFieldSurface`; `LisbonLoader` intersects it with a finite box and stamps
it into layer 0 with the shared `LandBrush` / `TriplanarMappingPainter`.

Layer 1 is the water volume: a solid map-box slab from the −200 m seabed up to
the `y = 0` surface. The opaque terrain is above the slab wherever there is
land, so it occludes the water naturally, while the slab top is the visible
Tagus/Atlantic surface. Layer 2 stays the video layer.

## Roads

`LisbonLoader` loads `roads/lisbon_highways.geojson` through `LisbonRoads` and
stamps the network into the same opaque terrain layer, so roads add no octree
root and no raymarch-table slot. The GeoJSON is a standard FeatureCollection of
LineStrings produced by `scripts/fetch_lisbon_roads.py` from OpenStreetMap
(© OpenStreetMap contributors, ODbL); the extract keeps motorway/trunk/primary
and their `_link` ramps clipped to the scene crop. The file's provenance,
ODbL attribution, current per-class counts and the regeneration command are in
[`roads/README.md`](../roads/README.md).

Real carriageway widths come from the class defaults widened by the OSM
`lanes` tag (capped at 44 m); the stamped bench adds a 4 m shoulder on each
side.

| Class | Base width | Lane width | Shoulder |
|---|---:|---:|---:|
| motorway | 28 m | 3.6 m | 2.5 m |
| trunk | 24 m | 3.5 m | 2.0 m |
| primary | 20 m | 3.4 m | 1.5 m |
| motorway_link | 12 m | 3.3 m | 1.0 m |
| trunk_link | 11 m | 3.3 m | 1.0 m |
| primary_link | 10 m | 3.2 m | 0.8 m |

`width = max(base, lanes * lane + 2 * shoulder)`. The OSM lane count therefore
only widens roads that carry more lanes than the class baseline assumes.

Stamping is one **additive bench pass** per tile group: a prism from the road
surface down 30 m, 16 m leaves for motorway/trunk and their ramps, 32 m for the
longer primary network. The 125 m DEM terrain is still four to eight times
coarser. Before stamping, each polyline point samples a 3×3 neighbourhood at
the bench half-width and keeps the maximum DEM height, then smooths that
envelope along the run and adds 0.8 m. The bench top therefore clears the
coarse terrain across its whole width: roads become local plateaus /
embankments instead of thin ribbons that would be buried at the edges or leave
sliver holes. The 16/32 m leaves cannot resolve a separate thin paint cap, so
the prism itself carries `Asphalt_001`; its top face is the road plus
shoulders. Tunnels and bridges stay in the source with their OSM tags but are
not stamped: a tunnel has no visible surface, and a DEM-following deck would
sink into the Tagus. Their approach roads still connect, and the Ponte 25 de
Abril crossing has its own landmark layer.

Counts from the checked-in extract: 9,668 source ways (60,576 points), 8,500
stamped ways / 44,301 segments / 1,333.3 km / 27.85 km² of corridor; 143
tunnel and 816 bridge ways are skipped. By class (stamped/source): motorway
823/1,053, trunk 955/1,199, primary 4,617/5,021, motorway_link 794/918,
trunk_link 808/930, primary_link 503/547. The road pass adds about 341k
raymarch nodes in the wide scene (no-tree table 1.87M → 2.21M; with the global
tree layers 2.43M of the 3.15M cap), so it fits with ~0.7M nodes of headroom.
`VULKAN_LISBON_ROADS=0` disables the network and
`VULKAN_LISBON_ROAD_TILE` / `VULKAN_LISBON_ROAD_MINOR_TILE` (8–128 m) override
the two leaves for A/B runs.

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

`LisbonLoader::setSceneLayers` receives the positional layer ids/names, finds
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
cell reads ~76 m; the loader seats it at 82 m so the stamped bedrock plinth
reaches the coarse terrain while the courtyard stays near the documented
hilltop. The aqueduct crosses the Alcântara valley, so after the road pass the loader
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

`MyApp` creates the nine scene-local biome layers (ids 3..11) before the
content build because `SceneType::sceneForest` is true for Lisbon. The loader
then calls `sceneforest::build` with the same `SatelliteDistance` that stamped
the terrain, so the groves are placed on the real 125 m DEM instead of the
shared Main layout. The nine tree models and impostor atlases come from the
app-owned `BiomeTreeCache`: the first forest (Main, Lisbon or Madeira) builds
them once, and later scenes only create instance lists and stamp the SDF. On
the measured Renoir host Lisbon's forest drops from 25.4 s (full bake) to
16.2 s when the cache is warm. Each layer keeps its own `LayerImpostor`
instances and `LayerFoliage` cards over the shared atlas; the near SDF stays
resident and the billboard takes over at `Settings::impostorDistance`. The
default budget is 36 trees per family (108 total) across three groves per
family; `VULKAN_TREES_PER_FAMILY` changes it and `VULKAN_NO_TREES=1` skips the
forest entirely. The cache build and stamp phase use the bounded
`VULKAN_TREE_BAKE_UNITS` / `VULKAN_TREE_STAMP_UNITS` slots.

The nine forest layers are appended after the five landmarks (ids stay 3..11),
so their roots form a contiguous tail. At the default camera the per-frame
visibility pass hides that tail and trims the shader root count from 16 to 6
(and the leaf-card instance count with it); the billboards own the distance
until the 1.10/1.30 hand-off hysteresis brings the real trees and cards back.
The measured default frame is now **0.999--1.004 s** at 1280x720, at the 1.0 s
acceptance target, with no real/card/billboard gap before the impostor distance.

## Raymarch budget

Terrain, water, the five landmark layers and the nine forest layers are
sixteen raymarch roots, exactly the shader's `RM_MAX_ROOTS = 16`; roads share
the terrain root. A scene-forest Lisbon build publishes about 2.40M nodes,
below the raised `OctreeRaymarchRenderer::NODE_CAP = 3,145,728`.

## Camera

The scene opens north of the Cristo Rei cliff looking south-west across the
Tagus, with both western landmarks in frame and an 80 km far plane so the full
crop is visible. An explicit `VULKAN_CAMERA` override still wins.

## Files

| File | Role |
|---|---|
| `scenes/LisbonLoader.hpp` | Terrain/water/aqueduct-cut/road stamping, named landmark lookup, scene-forest build, impostor/foliage bindings and camera pose. |
| `scenes/BiomeForestBuilder.hpp/.cpp` | Shared scene-local forest placement, tree generation, impostor bake, SDF stamp and leaf-card build. |
| `scenes/LisbonGeoreference.hpp` | UTM extent, landmark coordinates/yaw, bridge bearing/dimensions and `utmToWorld`. |
| `models/statues/CristoReiModel.hpp/.cpp` | Cristo Rei SDF composition and canonical impostor solids. |
| `models/infrastructure/Ponte25AbrilModel.hpp/.cpp` | Ponte 25 de Abril SDF composition and main-span impostor solids. |
| `models/buildings/CasteloSaoJorgeModel.hpp/.cpp` | Castelo de São Jorge plan, walls/towers, timber structures and impostor solids. |
| `models/infrastructure/AquedutoAguasLivresModel.hpp/.cpp` | Aqueduto das Águas Livres arcade composition and impostor solids. |
| `models/statues/PadraoDescobrimentosModel.hpp/.cpp` | Padrão dos Descobrimentos composition, figures, compass rose and impostor solids. |
| `models/infrastructure/LisbonRoads.hpp/.cpp` | GeoJSON road reader, projection and additive asphalt-bench stamper. |
| `models/infrastructure/HighwayClass.hpp` | OSM highway class enum used by the road reader. |
| `roads/lisbon_highways.geojson` | OSM extract loaded at runtime (ODbL). |
| `roads/README.md` | Extract provenance, licence, format, counts and regeneration. |
| `scripts/fetch_lisbon_roads.py` | Reproducible Overpass download and crop pipeline. |
| `sdf/primitives/SatelliteDistance.*` | Raster-backed heightfield SDF (`SignedDistanceFunction` + `HeightFieldSurface`). |
| `sdf/primitives/CrenellatedWallDistanceFunction.*` | Crenellated curtain-wall primitive used by the castle. |
| `math/RasterHeightFunction.*` | GDAL `/vsizip/` tile mosaic + warp, GeoTIFF/PNG decode, world mapping, bilinear sampling and pixel footprint. |
| `heightmaps/lisbon/lisbon_wide.tif` | Optional cached/fallback 40 x 50 km Float32 GeoTIFF; the runtime default is the zip mosaic. |
| `heightmaps/N*.zip` | Primary runtime EU-DEM source tiles (25 m, LAEA), opened one by one through GDAL `/vsizip/`. |
| `heightmaps/README.md` | Provenance, licence, encoding and regeneration. |
| `scripts/build_lisbon_dem.sh` | Offline GDAL zip-mosaic/warp/seabed pipeline for the cached GeoTIFF. |

See also [models/README.md](../models/README.md),
[utils/README.md](../utils/README.md),
[sdf/primitives/README.md](../sdf/primitives/README.md),
[math/README.md](../math/README.md) and
[scenes/README.md](../scenes/README.md).
