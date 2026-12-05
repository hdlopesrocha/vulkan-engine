#!/usr/bin/env bash
#
# Build the wide Lisbon terrain raster from the EU-DEM tiles in heightmaps/.
#
# The tiles are the Copernicus/GMES EU-DEM v1.1 subsets distributed by
# opendem.info: 50 km x 50 km, 2000x2000 pixels at 25 m, ETRS89-LAEA
# (EPSG:3035). They are read directly from the downloaded .zip archives through
# GDAL's /vsizip/ virtual filesystem, mosaicked, reprojected to UTM zone 29N
# (EPSG:32629) and cropped to the engine's Lisbon map.
#
# Output: heightmaps/lisbon/lisbon_wide.tif
#   Float32 metres, EPSG:32629, 125 m pixels, 320 x 400
#   easting 473600..513600, northing 4258000..4308000
#   sea and missing cells are a flat -200 m seabed so LisbonLoader's water
#   volume has depth below the y=0 surface.
#
# The app normally opens the zips directly through GDAL and warps them in
# memory; this GeoTIFF is the offline cache/fallback. The extent and pixel size
# must stay in sync with scenes/LisbonGeoreference.hpp.
#
# Requirements: gdal-bin and the GDAL Python bindings (`apt install
# python3-gdal`). The system interpreter is used because a locally installed
# python may not have the distro's osgeo module.
set -euo pipefail
cd "$(dirname "$0")/.."

for tool in gdalbuildvrt gdalwarp gdalinfo; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "error: '$tool' is required (apt install gdal-bin)" >&2
        exit 1
    fi
done

python_bin=""
for candidate in "${PYTHON:-}" /usr/bin/python3 python3; do
    if [ -n "$candidate" ] && "$candidate" -c "from osgeo import gdal" >/dev/null 2>&1; then
        python_bin="$candidate"
        break
    fi
done
if [ -z "$python_bin" ]; then
    echo "error: a python3 with the GDAL bindings is required (apt install python3-gdal)" >&2
    exit 1
fi

# Map extent and resolution (keep in sync with LisbonGeoreference.hpp).
min_x=473600
max_x=513600
min_y=4258000
max_y=4308000
pixel=125
sea_floor=-200

mkdir -p heightmaps/lisbon
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

tiles=()
shopt -s nullglob
for zip in heightmaps/N*.zip; do
    name=$(basename "$zip" .zip)
    entry="/vsizip/$(pwd)/$zip/$name/$name.tif"
    if gdalinfo "$entry" >/dev/null 2>&1; then
        tiles+=("$entry")
    else
        echo "warning: skipping unreadable tile $zip" >&2
    fi
done
shopt -u nullglob
if [ ${#tiles[@]} -eq 0 ]; then
    echo "error: no EU-DEM tiles found under heightmaps/*.zip" >&2
    exit 1
fi
echo "Mosaicking ${#tiles[@]} EU-DEM tiles ..."
gdalbuildvrt -q "$tmp/mosaic.vrt" "${tiles[@]}"

echo "Reprojecting to UTM 29N (${min_x}..${max_x}, ${min_y}..${max_y}, ${pixel} m) ..."
gdalwarp -q -overwrite \
    -t_srs EPSG:32629 \
    -te "$min_x" "$min_y" "$max_x" "$max_y" \
    -tr "$pixel" "$pixel" -r bilinear \
    -of GTiff -ot Float32 \
    -dstnodata -9999 -srcnodata -3.4028235e+38 \
    -co COMPRESS=DEFLATE -co PREDICTOR=3 \
    "$tmp/mosaic.vrt" "$tmp/lisbon_utm.tif"

# EU-DEM stores sea/river surfaces at 0 m and leaves offshore cells as nodata.
# Rewrite both to a flat seabed; use the array module so this script does not
# depend on numpy (the distro GDAL bindings may be built against numpy 1.x).
"$python_bin" - "$tmp/lisbon_utm.tif" "heightmaps/lisbon/lisbon_wide.tif" "$sea_floor" <<'PY'
import sys
from array import array
from osgeo import gdal

src = gdal.Open(sys.argv[1])
band = src.GetRasterBand(1)
width, height = src.RasterXSize, src.RasterYSize
values = array("f")
values.frombytes(band.ReadRaster(0, 0, width, height, buf_type=gdal.GDT_Float32))
sea_floor = float(sys.argv[3])
for i, value in enumerate(values):
    if value <= 0.0 or value < -1000.0:
        values[i] = sea_floor

out = gdal.GetDriverByName("GTiff").Create(
    sys.argv[2], width, height, 1, gdal.GDT_Float32,
    options=["COMPRESS=DEFLATE", "PREDICTOR=3"])
out.SetGeoTransform(src.GetGeoTransform())
out.SetProjection(src.GetProjection())
out.GetRasterBand(1).WriteRaster(0, 0, width, height, values.tobytes(),
                                 buf_type=gdal.GDT_Float32)
out.FlushCache()
print(f"Wrote {sys.argv[2]} ({width}x{height}, {width*height/1e6:.2f} Mpx)")
PY

gdalinfo -stats heightmaps/lisbon/lisbon_wide.tif | sed -n '1,8p;/Origin/p;/Pixel Size/p;/Minimum/p;/STATISTICS_MAXIMUM/p'
