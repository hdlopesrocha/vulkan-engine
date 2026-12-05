# Lisbon satellite scene

`Lisbon` is the engine's real-world scene: a wide multi-tile EU-DEM elevation
raster around the Tagus estuary, the water volume, and two landmark layers
modelled from their documented architecture and placed at their real UTM
coordinates — the Sanctuary of Christ the King (Cristo Rei) and the Ponte 25 de
Abril suspension bridge.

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
heightmaps/N*.zip (EU-DEM v1.1, 50 km x 50 km, 25 m, ETRS89-LAEA)
        │  GDAL /vsizip/ mosaic + gdalwarp
        ▼
heightmaps/lisbon/lisbon_wide.tif
   Float32 metres, EPSG:32629, 125 m pixels, 320 x 400 (40 x 50 km)
        │  sea/nodata <= 0 m -> flat -200 m seabed
        │  libgdal (GDALOpen / RasterIO)
        ▼
math/RasterHeightFunction → sdf/primitives/SatelliteDistance
        │  intersect with the 40 x 50 km map box
        ▼
octree SDF terrain (LandBrush, TriplanarMappingPainter)
        │  map-box slab from the seabed to y = 0 (terrain occludes land)
        ▼
octree water layer (Tagus + Atlantic, y = 0 surface)
```

The raster extent, vertical range, landmark coordinates and regeneration
command are documented in [`heightmaps/README.md`](../heightmaps/README.md);
the shared constants live in `scenes/LisbonGeoreference.hpp`. The build script
uses libgdal for the mosaic/warp and the Python GDAL bindings for the seabed
rewrite; the app itself links libgdal when `pkg-config --exists gdal` and reads
the GeoTIFF through `RasterHeightFunction`.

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
raymarch node budget while the landmarks use their own finer SDF tiles.

## SDF construction

`SatelliteDistance` is an infinite heightfield SDF exposing
`HeightFieldSurface`; `LisbonLoader` intersects it with a finite box and stamps
it into layer 0 with the shared `LandBrush` / `TriplanarMappingPainter`.

Layer 1 is the water volume: a solid map-box slab from the −200 m seabed up to
the `y = 0` surface. The opaque terrain is above the slab wherever there is
land, so it occludes the water naturally, while the slab top is the visible
Tagus/Atlantic surface. Layer 2 stays the video layer.

## Landmark layers

`MyApp::prepareContentLoad` appends two Solid layers by name before a Lisbon
build starts:

| Layer | Geometry | Real placement |
|---|---|---|
| `Cristo Rei` | 25 m square four-arch pedestal, 82 m statue platform, 28 m Christ figure (28 m arm span) | UTM `485096.48, 4281126.50`, 113 m plateau, facing north over Lisbon |
| `Ponte 25 de Abril` | 2,277.64 m steel truss, 1,012.88 m main span, 190.47 m towers, 70 m clearance, 24.5 m deck, two cable pairs | Tower midpoint UTM `484693.04, 4282340.12`, bearing 355.2° (4.8° west of north) |

`LisbonLoader::setSceneLayers` receives the positional layer ids/names, finds
those two layers and stamps them. Both layers use no-op chunk collectors: their
near representation is the octree raymarch table, not chunk meshes. A
`LayerImpostor` baked from the same canonical primitives is attached through
`layerImpostors()` with `disableRealLayer`, so `MyApp` can hide the real root
beyond the per-asset hand-off radius (1.4 km for the statue, 7 km for the
bridge) and draw the far billboard instead. The billboard is static
(`sway = 0`) and its shading atlas has no foliage mask.

The statue geometry follows the SIPA/official dimensions: four hollow corner
piers, a 9 m cross-shaped slot, semicircular arches with a 75 m crown, a 79.3 m
terrace, a 2.7 m statue platform and the 28 m figure with a fluted tunic, open
hands (2 m), no crown or halo, a 1.89 m Sacred Heart and three lightning rods.
The bridge model uses the Structurae span chain (98.64 + 483.42 + 1,012.88 +
483.42 + 2 x 99.64 m), a 10.7 m Warren truss, 16 m between truss planes,
24.5 m deck, two cable pairs 3.70 m apart and International Orange paint.

## Camera

The scene opens north of the Cristo Rei cliff looking south-west across the
Tagus, with both landmarks in frame and an 80 km far plane so the full crop is
visible. An explicit `VULKAN_CAMERA` override still wins.

## Files

| File | Role |
|---|---|
| `scenes/LisbonLoader.hpp` | Terrain/water stamping, named landmark lookup, impostor baking and camera pose. |
| `scenes/LisbonGeoreference.hpp` | UTM extent, landmark coordinates, bridge bearing/dimensions and `utmToWorld`. |
| `scenes/CristoReiModel.hpp/.cpp` | Cristo Rei SDF composition and canonical impostor solids. |
| `scenes/Ponte25AbrilModel.hpp/.cpp` | Ponte 25 de Abril SDF composition and main-span impostor solids. |
| `sdf/primitives/SatelliteDistance.*` | Raster-backed heightfield SDF (`SignedDistanceFunction` + `HeightFieldSurface`). |
| `math/RasterHeightFunction.*` | GDAL GeoTIFF/PNG decode, world mapping, bilinear sampling and pixel footprint. |
| `heightmaps/lisbon/lisbon_wide.tif` | The 40 x 50 km Float32 GeoTIFF read at runtime. |
| `heightmaps/N*.zip` | Source EU-DEM tiles (25 m, LAEA) used by the build script. |
| `heightmaps/README.md` | Provenance, licence, encoding and regeneration. |
| `scripts/build_lisbon_dem.sh` | GDAL zip-mosaic/warp/seabed pipeline. |

See also [utils/README.md](../utils/README.md),
[sdf/primitives/README.md](../sdf/primitives/README.md),
[math/README.md](../math/README.md) and
[scenes/README.md](../scenes/README.md).
