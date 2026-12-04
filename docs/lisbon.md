# Lisbon satellite scene

`Lisbon` is the engine's real-world terrain scene: a 15 km square of the Lisbon
region rebuilt from a satellite-derived elevation raster. It uses the same
heightfield SDF path as Main and Open World, but the height source is a
downloaded Digital Elevation Model instead of procedural noise.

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
Copernicus GLO-30 tile N38 W010 (1" geographic)
        │  gdalwarp: EPSG:32629, -tr 30 30, bilinear
        ▼
500 × 500 UTM raster, 30 m pixels (15 km × 15 km)
        │  sea/river cells <= 0 m -> flat -5 m seabed
        │  gdal_translate: scale -20..230 m to 0..65535
        ▼
heightmaps/lisbon/lisbon_30m.png (16-bit grayscale)
        │  stb_image_16 + bilinear sampling
        ▼
math/RasterHeightFunction  →  sdf/primitives/SatelliteDistance
        │  intersect with the map box
        ▼
octree SDF terrain (LandBrush, TriplanarMappingPainter)
        │  difference with the opaque terrain
        ▼
octree water layer (Tagus + Atlantic, y = 0 surface)
```

The image, crop bounds, vertical range, licence and regeneration command are
documented in [`heightmaps/README.md`](../heightmaps/README.md). The scene
constants live in `scenes/LisbonLoader.hpp`; change them together with the
heightmap if the crop is regenerated.

## Units and tile size

World units are **metres**, matching the rest of the engine. The crop is
pre-warped to the metric UTM 29N grid, so the raster's two pixel axes are 30 m.
`RasterHeightFunction::minimumCellSize()` returns the coarsest pixel footprint
(max of the two axes), and `SatelliteDistance::tileSize()` exposes it directly:

```text
tileSize = max(pixelWidth, pixelHeight) = 30 m
```

`LisbonLoader` uses that value for `Octree::apply`'s `minSize`, for the
`HeightMap` normal step and for the box clip bias. One octree leaf therefore
covers exactly one DEM cell: the tessellation never samples below the
downloaded image's resolution, and never wastes nodes oversampling it.

The raster maps onto a 15,000 m × 15,000 m box centred at the world origin:
+X is east, +Z is south and Y is elevation in metres. The image's north row is
the box's minimum-Z edge. Terrain is clipped vertically to `-100..800 m`, well
outside Lisbon's `~0..217 m` range.

## SDF construction

`SatelliteDistance` is an infinite heightfield SDF, exactly like
`HeightMapDistanceFunction`: it exposes `HeightFieldSurface`, so the octree
caches one height/normal column per `(x, z)` and evaluates the cheap Y term per
corner. `LisbonLoader` intersects it with a finite `BoxDistanceFunction` for the
map extent, then stamps it into layer 0 with `AddSignedDistanceOperation` and
the shared `LandBrush` / `TriplanarMappingPainter`.

The transparent layer (layer 1) holds the water volume. The generation script
rewrites the DEM's sea and river cells (at or below 0 m) to a flat −5 m seabed,
so `OctreeDifferenceFunction` can fill the map box from the seabed up to the
`y = 0` water plane while subtracting the opaque terrain. That produces an exact
shoreline and a shallow Tagus/Atlantic with real depth beneath the water
surface. Layer 2 stays empty for video materials.

## Camera

The scene opens high over the Tagus estuary, looking north across the city,
with a 40 km far plane so the whole 15 km map is visible. An explicit
`VULKAN_CAMERA` override still wins, as it does for every procedural scene.

## Files

| File | Role |
|---|---|
| `scenes/LisbonLoader.hpp` | Scene loader: crop constants, `SatelliteDistance` setup, box clip, tile size, water volume and camera pose. |
| `sdf/primitives/SatelliteDistance.*` | Raster-backed heightfield SDF (`SignedDistanceFunction` + `HeightFieldSurface`). |
| `math/RasterHeightFunction.*` | 16-bit PNG decode, world mapping, bilinear sampling and pixel footprint. |
| `heightmaps/lisbon/lisbon_30m.png` | The downloaded/normalized elevation raster. |
| `heightmaps/README.md` | Provenance, licence, encoding and regeneration. |
| `scripts/download_lisbon_heightmap.sh` | Reproducible download/warp/crop/seabed/encode pipeline (asset-time only; GDAL and its Python bindings are not runtime dependencies). |

See also [utils/README.md](../utils/README.md),
[sdf/primitives/README.md](../sdf/primitives/README.md),
[math/README.md](../math/README.md) and
[scenes/README.md](../scenes/README.md).
