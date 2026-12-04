# Heightmap assets

Real-world elevation rasters used by the satellite scene loaders. These are
terrain inputs, not material displacement maps: the `textures/<Pack>/HEIGHT.jpg`
maps belong to the texture packs (see [`textures/README.md`](../textures/README.md)),
while a raster here is decoded once by `math/RasterHeightFunction` and sampled
as a world-space height field.

The Makefile copies the whole `heightmaps/` tree to `bin/heightmaps/` on every
build (the same phony staging pass that copies `textures/`), so runtime paths
are relative to `bin/`.

## Layout

```text
heightmaps/
└── lisbon/
    └── lisbon_30m.png    500x500, 16-bit grayscale, 30 m/pixel
```

## Lisbon (`lisbon/lisbon_30m.png`)

| Property | Value |
|---|---|
| Source | Copernicus DEM GLO-30, tile `Copernicus_DSM_COG_10_N38_00_W010_00_DEM` |
| Source grid | WGS 84, 1 arc-second (3600x3600 covering 38–39°N, 9–10°W) |
| Reprojection | UTM zone 29N (EPSG:32629), bilinear, 30 m pixels |
| Crop | easting 480391–495391, northing 4278470–4293470 (15 km × 15 km) |
| Image | 500×500, single-channel 16-bit PNG, 248,882 bytes |
| Vertical encoding | pixel 0 = −20 m, pixel 65535 = +230 m, linear in between |
| Sea treatment | DEM cells at or below 0 m are written as a flat −5 m seabed |
| Orientation | row 0 is the north edge; +X is east, +Z is south |
| SHA-256 | `30942850e05f4d369614a98fda28e5f44821fd1ff78df96fed69f2cde3f80a93` |

The crop is centred on Lisbon (`38.7223°N, 9.1393°W`) and spans the city, the
Tagus estuary and the south bank. The source tile was reprojected to the local
metric UTM grid before cropping so one pixel is exactly 30 m on both axes; that
ground sample is what `SatelliteDistance::tileSize()` reports to the scene.

Elevation is recovered at runtime as:

```text
elevation_metres = -20 + (pixel / 65535) * 250
```

The Copernicus DEM stores open sea and the Tagus surface at exactly 0 m. The
generation script rewrites those cells to a flat **−5 m seabed** so the water
layer has real depth below its `y = 0` plane; the coastline and all land
elevations above 0 m are unchanged. `scenes/LisbonLoader.hpp` passes the same
`−20..230` range to `sdf/primitives/SatelliteDistance`, so the image and the
scene constants must change together if the crop is regenerated with a
different vertical range.

### Provenance and licence

- **Source:** Copernicus DEM GLO-30, © DLR e.V. 2010–2014 and © Airbus Defence
  and Space GmbH 2014–2018, provided under COPERNICUS by the European Union and
  ESA; all rights reserved.
- **Access:** AWS Open Data, `copernicus-dem-30m.s3.amazonaws.com`.
- **Licence:** free, worldwide, royalty-free and non-exclusive use with
  attribution. The attribution above must accompany redistributed data.

### Regeneration

```sh
sudo apt install gdal-bin python3-gdal   # only needed to regenerate assets
./scripts/download_lisbon_heightmap.sh
```

The script downloads the 1° Copernicus tile, warps it to UTM 29N at 30 m,
crops the 15 km square, lowers sub-sea-level cells to −5 m and writes the
normalized 16-bit PNG. The deterministic sha256 above is the expected result
for the listed crop and range.

## Runtime use

- `math/RasterHeightFunction` decodes the PNG with `stb_image` (`stbi_load_16`),
  samples it bilinearly in world metres and reports the pixel footprint.
- `sdf/primitives/SatelliteDistance` wraps that height function in the octree
  SDF (`HeightMap` + `HeightFieldSurface`); the field is infinite, so the scene
  clips it with a box.
- `scenes/LisbonLoader.hpp` builds the scene at real scale, uses the raster's
  `tileSize()` (30 m) as the octree leaf size, and fills the transparent layer
  with the sea/river volume above the −5 m seabed. See
  [docs/lisbon.md](../docs/lisbon.md).

## Notes

- Keep these rasters 16-bit. An 8-bit image quantizes 250 m into 256 steps
  (about 1 m per level), which is coarser than the DEM itself.
- A missing or unreadable image leaves `RasterHeightFunction` with
  `isLoaded() == false` and a descriptive `error()`; the Lisbon loader logs it
  and leaves the scene layers empty instead of stamping a flat plane.
- Do not place these files under `textures/`: the material scanner expects the
  five-map pack layout there, and the terrain rasters are decoded by their own
  path.
