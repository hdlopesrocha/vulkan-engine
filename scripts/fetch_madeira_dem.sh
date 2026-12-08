#!/usr/bin/env bash
# Download the Copernicus GLO-30 DSM tiles covering Madeira, the Desertas and
# Porto Santo. The engine warps these tiles to UTM 28N at runtime, so no
# prebuilt GeoTIFF is required.
#
# Data: Copernicus DEM GLO-30, © ESA / Copernicus, free use with attribution.
set -euo pipefail
cd "$(dirname "$0")/.."

out="assets/osm/heightmaps/madeira"
base="https://copernicus-dem-30m.s3.amazonaws.com"
mkdir -p "$out"

# Short names used by the loader; source object names are the full COG names.
tiles=(
    "N32W018:Copernicus_DSM_COG_10_N32_00_W018_00_DEM"
    "N32W017:Copernicus_DSM_COG_10_N32_00_W017_00_DEM"
    "N33W017:Copernicus_DSM_COG_10_N33_00_W017_00_DEM"
)

for entry in "${tiles[@]}"; do
    name="${entry%%:*}"
    object="${entry#*:}"
    target="$out/$name.tif"
    if [ -s "$target" ]; then
        echo "already present: $target"
        continue
    fi
    tmp="$target.part"
    echo "downloading $object ..."
    curl -fSL --retry 3 --max-time 180 -o "$tmp" \
        "$base/$object/$object.tif"
    mv "$tmp" "$target"
done

echo "verifying checksums ..."
(
    cd "$out"
    sha256sum -c <<'EOF'
62ef2f9c14116014768877ffa5479c46523918551fac879fd0e48b34048d5f57  N32W017.tif
ce78a823717337b5e6b3bcc0c6cdd485327fb7ab885eb6ba52e02f4249075d9a  N32W018.tif
956b42f076703e3b566f9e0c06b8133c4212884c5ac3d2d6dcd4a6a67514c955  N33W017.tif
EOF
)

if command -v gdalinfo >/dev/null 2>&1; then
    gdalinfo "$out/N32W017.tif" | sed -n '1,6p;/Pixel Size/p'
fi
echo "Madeira DEM tiles ready under $out/"
