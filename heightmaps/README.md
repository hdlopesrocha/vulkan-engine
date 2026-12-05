# Heightmap assets

Real-world elevation rasters used by the satellite scene loaders. These are
terrain inputs, not material displacement maps: the `textures/<Pack>/HEIGHT.jpg`
maps belong to the texture packs (see [`textures/README.md`](../textures/README.md)),
while a raster here is decoded once and sampled as a world-space height field.

The Makefile copies the whole `heightmaps/` tree to `bin/heightmaps/` on every
build, so runtime paths are relative to `bin/` and the staged
`bin/scripts/build_lisbon_dem.sh` can regenerate the GeoTIFF from the zips.
The 16 EU-DEM source zips are the **primary runtime source**: the app opens
them one by one through GDAL's `/vsizip/` VFS, mosaics them and warps the
mosaic to the scene grid in memory. `lisbon/lisbon_wide.tif` is a committed
offline cache/fallback produced from the same zips.

## Layout

```text
heightmaps/
├── N*.zip                         primary EU-DEM v1.1 runtime tiles, 25 m, LAEA
└── lisbon/
    └── lisbon_wide.tif            optional cached/fallback grid, 320 x 400, UTM 29N, 125 m
```

## Lisbon (runtime zips + cached GeoTIFF)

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

The app reads the GeoTIFF through **libgdal** when the build detects it
(`pkg-config --exists gdal` → `HAVE_GDAL`); `math/RasterHeightFunction` converts
the Float32 metres to its internal 16-bit grid. Without GDAL the Lisbon loader
reports a clear error instead of stamping a flat plane.

### Provenance and licence

- **Source:** EU-DEM v1.1, produced using Copernicus data and information funded
  by the European Union — EU-DEM layers.
- **Access:** opendem.info 50 km LAEA subsets (`N185E265.zip` … `N205E275.zip`).
- **Licence:** free use with attribution; state that the data was adapted.

### Regeneration

```sh
sudo apt install gdal-bin python3-gdal
./scripts/build_lisbon_dem.sh
```

The engine performs the same operation at startup: `RasterHeightFunction` opens
each zip with GDAL `/vsizip/`, builds a VRT and warps it to UTM 29N at 125 m.
The script performs that pipeline offline, rewrites sea/nodata cells to −200 m
and writes `heightmaps/lisbon/lisbon_wide.tif` as a cache/fallback. The
extent/pixel size must match `scenes/LisbonGeoreference.hpp`; the UTM
coordinates of Cristo Rei and the bridge towers are in the same header.

## Runtime use

- `math/RasterHeightFunction` opens the EU-DEM zips one by one with GDAL
  `/vsizip/`, builds a VRT mosaic, warps it to the scene's UTM grid and reads
  the result. It can also open a single GeoTIFF (Float32/Float64 metres or
  UInt16 normalized) or fall back to `stb_image` for PNG assets.
- `sdf/primitives/SatelliteDistance` wraps that height function in the octree
  SDF (`HeightMap` + `HeightFieldSurface`); the field is infinite, so the scene
  clips it with the map box.
- `scenes/LisbonLoader.hpp` builds the terrain, water, the OSM road network and
  the five landmark layers at real scale. See [docs/lisbon.md](../docs/lisbon.md).

## Notes

- Keep the committed source zips: they are the reproducible input for the build script.
- The Lisbon loader prefers `heightmaps/N*.zip`; if no zip is readable it
  falls back to `lisbon/lisbon_wide.tif`. A missing or unreadable source leaves
  `RasterHeightFunction` with `isLoaded() == false` and a descriptive `error()`;
  the loader logs it and leaves the scene layers empty.
- Do not place these files under `textures/`: the material scanner expects the
  five-map pack layout there, and terrain rasters are decoded by their own path.
