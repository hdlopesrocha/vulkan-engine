#!/usr/bin/env bash
#
# Regenerate heightmaps/lisbon/lisbon_30m.png from the Copernicus GLO-30 DEM.
#
# Source: Copernicus DEM GLO-30, tile N38 W010 (1 degree, 3600x3600, 1" grid).
#   https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_N38_00_W010_00_DEM/Copernicus_DSM_COG_10_N38_00_W010_00_DEM.tif
# Credit: © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018
#   provided under COPERNICUS by the European Union and ESA; all rights reserved.
# Licence: free, worldwide, royalty-free, non-exclusive use with attribution.
#
# The crop is 15 km x 15 km centred on Lisbon, reprojected from WGS 84 to
# UTM 29N (EPSG:32629) on the DEM's native 30 m grid. Cells at or below sea
# level become a flat -5 m seabed so the water layer has real depth; the rest
# of the height is encoded linearly into the 16-bit grayscale PNG
# (-20..230 m -> 0..65535). LisbonLoader maps the same range back to metres;
# the 30 m pixel is the scene's tileSize.
#
# Requirements: curl, GDAL command-line tools and the GDAL Python bindings
# (`sudo apt install gdal-bin python3-gdal`).
set -euo pipefail
cd "$(dirname "$0")/.."

for tool in curl gdalwarp gdal_translate; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "error: '$tool' is required to regenerate the Lisbon heightmap" >&2
        exit 1
    fi
done

python_bin=""
for candidate in "${PYTHON:-python3}" /usr/bin/python3; do
    if "$candidate" -c "from osgeo import gdal" >/dev/null 2>&1; then
        python_bin="$candidate"
        break
    fi
done
if [ -z "$python_bin" ]; then
    echo "error: a python3 with the GDAL bindings is required (apt install python3-gdal)" >&2
    exit 1
fi

url="https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_N38_00_W010_00_DEM/Copernicus_DSM_COG_10_N38_00_W010_00_DEM.tif"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

echo "Downloading $(basename "$url") ..."
curl -fSL --retry 3 --max-time 300 -o "$tmp/dem.tif" "$url"

# UTM 29N, 500x500 pixels at 30 m: 15 km square centred on Lisbon.
gdalwarp -overwrite -q \
    -t_srs EPSG:32629 \
    -te 480391 4278470 495391 4293470 \
    -tr 30 30 -r bilinear \
    -of GTiff -ot Float32 -co COMPRESS=DEFLATE \
    "$tmp/dem.tif" "$tmp/lisbon_utm.tif"

# The Copernicus DEM stores sea and river surfaces at 0 m. Lower those cells
# to a flat -5 m seabed so LisbonLoader's water volume has depth below the
# y = 0 water plane; land elevations are untouched.
"$python_bin" - "$tmp/lisbon_utm.tif" "$tmp/lisbon_sea_utm.tif" <<'PY'
import sys
from array import array
from osgeo import gdal

src = gdal.Open(sys.argv[1])
band = src.GetRasterBand(1)
width, height = src.RasterXSize, src.RasterYSize
values = array("f")
values.frombytes(band.ReadRaster(0, 0, width, height, buf_type=gdal.GDT_Float32))
for i, value in enumerate(values):
    if value <= 0.0:
        values[i] = -5.0
out = gdal.GetDriverByName("GTiff").Create(sys.argv[2], width, height, 1, gdal.GDT_Float32)
out.SetGeoTransform(src.GetGeoTransform())
out.SetProjection(src.GetProjection())
out.GetRasterBand(1).WriteRaster(0, 0, width, height, values.tobytes(),
                                 buf_type=gdal.GDT_Float32)
out.FlushCache()
PY

mkdir -p heightmaps/lisbon
# Normalized 16-bit grayscale: 0 = -20 m, 65535 = 230 m.
gdal_translate -q -a_nodata none -ot UInt16 -scale -20 230 0 65535 \
    -of PNG "$tmp/lisbon_sea_utm.tif" heightmaps/lisbon/lisbon_30m.png

echo "Wrote heightmaps/lisbon/lisbon_30m.png ($(wc -c < heightmaps/lisbon/lisbon_30m.png) bytes)"
