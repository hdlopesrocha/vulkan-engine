# Madeira elevation data

Copernicus DEM GLO-30 surface tiles covering the Madeira archipelago:
Madeira, the Desertas and Porto Santo. The engine opens these three GeoTIFFs
one by one through GDAL, mosaics them into a VRT and warps the result to
UTM zone 28N at 200 m at runtime; no prebuilt wide raster is required.

**Scene:** [`docs/specs/madeira.md`](../../../../docs/specs/madeira.md)

## Source

| Property | Value |
|---|---|
| Dataset | Copernicus DEM GLO-30 (DSM, 30 m) |
| Provider | ESA / Copernicus, distributed through AWS Open Data |
| Tiles | `N32W018`, `N32W017`, `N33W017` |
| Coverage | 32–34 N, 18–16 W |
| Source CRS | WGS 84, 1 arc-second (≈30 m) |
| Source type | Float32 metres, COG, DEFLATE |
| Licence | free use with attribution; state that the data was adapted |

The DSM includes vegetation and buildings. Madeira is predominantly natural
terrain, so the difference from a bare-earth DTM is small at the 200 m scene
resolution.

### Attribution

> Generated using Copernicus DEM GLO-30 data © ESA / Copernicus.

## Files

| File | Coverage |
|---|---|
| `N32W018.tif` | 32–33 N, 18–17 W (western Madeira) |
| `N32W017.tif` | 32–33 N, 17–16 W (central/eastern Madeira, Desertas) |
| `N33W017.tif` | 33–34 N, 17–16 W (Porto Santo) |

Checksums:

```text
62ef2f9c14116014768877ffa5479c46523918551fac879fd0e48b34048d5f57  N32W017.tif
ce78a823717337b5e6b3bcc0c6cdd485327fb7ab885eb6ba52e02f4249075d9a  N32W018.tif
956b42f076703e3b566f9e0c06b8133c4212884c5ac3d2d6dcd4a6a67514c955  N33W017.tif
```

## Regeneration

```sh
./scripts/fetch_madeira_dem.sh
```

The script downloads only missing tiles, verifies the checksums and prints the
GDAL georeference. The Makefile stages the whole `assets/osm/heightmaps/` tree to
`bin/assets/osm/heightmaps/`, so the loader finds `bin/assets/osm/heightmaps/madeira/*.tif` when the
app runs from `bin/`.
