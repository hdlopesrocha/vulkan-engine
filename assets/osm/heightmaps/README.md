# Heightmap assets

Real-world elevation rasters used by the satellite scene loaders. These are
terrain inputs, not material displacement maps: the `assets/textures/<Pack>/HEIGHT.jpg`
maps belong to the texture packs (see [`assets/textures/README.md`](../../assets/textures/README.md)),
while a raster here is decoded once and sampled as a world-space height field.

The Makefile copies the whole `assets/osm/` tree to `bin/assets/osm/` on every build, so
runtime paths are relative to `bin/`.
The 16 EU-DEM source zips are the **only** Lisbon source: the app opens them one
by one through GDAL's `/vsizip/` VFS, mosaics them and warps the mosaic to the
scene grid in memory. There is no prebuilt wide GeoTIFF.

## Layout

```text
assets/osm/heightmaps/
├── lisbon/
│   └── N*.zip                     EU-DEM v1.1 runtime tiles, 25 m, LAEA
└── madeira/
    ├── N32W018.tif                Copernicus GLO-30 DSM, western Madeira
    ├── N32W017.tif                Copernicus GLO-30 DSM, central/eastern Madeira
    ├── N33W017.tif                Copernicus GLO-30 DSM, Porto Santo
    └── README.md                  Madeira provenance and regeneration
```

## Lisbon (runtime zips)

| Property | Value |
|---|---|
| Source | EU-DEM v1.1 (Copernicus/GMES) 50 km x 50 km subsets from opendem.info |
| Source grid | ETRS89-LAEA (EPSG:3035), 25 m, 2000 x 2000 per tile |
| Mosaic | 16 tiles read directly from the zips with GDAL `/vsizip/` |
| Reprojection | UTM zone 29N (EPSG:32629), bilinear, 125 m |
| Crop | easting 473600–513600, northing 4258000–4308000 (40 x 50 km) |
| Image | 320 x 400, Float32 metres, DEFLATE + predictor 3 |
| Sea treatment | cells at or below 0 m and nodata are a flat −200 m seabed |
| Vertical range | −200 m … ~479 m (loader maps −200…600 m) |
| Orientation | row 0 is the north edge; +X is east, +Z is south |

The crop is centred on UTM `(493600, 4283000)` and contains Lisbon, the Tagus
estuary, Almada/Pragal, Setúbal and Montijo. The zipped EU-DEM set starts at
LAEA E=2,650,000, so the western Atlantic coast (Cascais/Sintra) is outside the
available tiles; the crop is shifted east to stay fully covered.

The app reads the zips through **libgdal** when the build detects it
(`pkg-config --exists gdal` → `HAVE_GDAL`); `math/RasterHeightFunction` converts
the warped Float32 metres to its internal 16-bit grid. Without GDAL the Lisbon
loader reports a clear error instead of stamping a flat plane.

### Provenance and licence

- **Source:** EU-DEM v1.1, produced using Copernicus data and information funded
  by the European Union — EU-DEM layers.
- **Access:** opendem.info 50 km LAEA subsets (`lisbon/N185E265.zip` … `lisbon/N205E275.zip`).
- **Licence:** free use with attribution; state that the data was adapted.

### Regeneration

The committed zips are the reproducible input; there is no offline build step.
At startup `RasterHeightFunction` opens each `lisbon/N*.zip` with GDAL `/vsizip/`, builds a
VRT and warps it to UTM 29N at 125 m, rewriting sea/nodata cells to −200 m. The
extent/pixel size must match `scenes/LisbonGeoreference.hpp`; the UTM
coordinates of Cristo Rei and the bridge towers are in the same header.

## Madeira (`madeira/`)

Three Copernicus DEM GLO-30 DSM tiles (30 m, WGS 84, 1 x 1 degree COGs)
cover Madeira (`N32W018`, `N32W017`) and Porto Santo (`N33W017`). The engine
opens them one by one with GDAL, mosaics the VRT and warps the result to UTM
zone 28N at 200 m for the 112 x 88 km `Madeira` scene. No wide raster is
generated; see [`madeira/README.md`](madeira/README.md) and
[`docs/specs/madeira.md`](../../../docs/specs/madeira.md).

The tiles are downloaded by `scripts/fetch_madeira_dem.sh`, which also verifies
their SHA-256 checksums.

## Runtime use

- `math/RasterHeightFunction` opens the EU-DEM zips one by one with GDAL
  `/vsizip/`, builds a VRT mosaic, warps it to the scene's UTM grid and reads
  the result. It can also open a single GeoTIFF (Float32/Float64 metres or
  UInt16 normalized) or fall back to `stb_image` for PNG assets.
- `sdf/primitives/SatelliteDistance` wraps that height function in the octree
  SDF (`HeightMap` + `HeightFieldSurface`); the field is infinite, so the scene
  clips it with the map box.
- `scenes/LisbonLoader.hpp` builds the terrain, water and
  the five landmark layers at real scale. There is no GeoTIFF fallback: the zips
are the only source, so a missing zip set fails the load with a clear message.
See [docs/specs/lisbon.md](../../../docs/specs/lisbon.md).

## Notes

- Keep the committed source zips: they are the only Lisbon terrain input.
- A missing or unreadable zip set leaves `RasterHeightFunction` with
  `isLoaded() == false` and a descriptive `error()`; the loader logs it and
  leaves the scene layers empty.
- Do not place these files under `assets/textures/`: the material scanner expects the
  five-map pack layout there, and terrain rasters are decoded by their own path.
