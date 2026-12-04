#!/bin/sh
# Rebuild the leaf-card atlas from the CC0 AmbientCG source maps.
#
# Sources (1K PNG, CC0): textures/foliage/source/Leaf001..Leaf003
# Outputs:               textures/foliage/atlas/leaf_atlas_{color,normal,params}.png
#
# The source sheets each contain two leaves. Each half is cropped to its alpha
# bounds, resized to a 460 px leaf inside a 512 px cell, and packed into the
# 4x2 atlas. Cells 0-5 are populated; 6-7 stay transparent/flat.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$ROOT"
command -v convert >/dev/null 2>&1 || {
    echo "ImageMagick convert is required (apt install imagemagick)" >&2
    exit 1
}

SRC=textures/foliage/source
OUT=textures/foliage/atlas
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$OUT"

idx=0
for id in Leaf001 Leaf002 Leaf003; do
    base=$SRC/$id
    bbox=$(convert "$base/COLOR.png" -format '%@' info:)
    geom=${bbox#*+}
    wh=${bbox%%+*}
    W=${wh%x*}; H=${wh#*x}; X=${geom%%+*}; Y=${geom##*+}
    half=$((W / 2))
    for side in left right; do
        if [ "$side" = left ]; then sx=$X; sw=$half; else sx=$((X + half)); sw=$((W - half)); fi
        raw=$TMP/${id}_${side}_raw.png
        convert "$base/COLOR.png" -crop ${sw}x${H}+${sx}+${Y} +repage "$raw"
        lb=$(convert "$raw" -format '%@' info:)
        lg=${lb#*+}; lw=${lb%%+*}; lh=${lw#*x}
        lw=${lw%x*}; lx=${lg%%+*}; ly=${lg##*+}
        convert "$raw" -crop ${lw}x${lh}+${lx}+${ly} +repage \
            -resize 460x460 -background none -gravity center -extent 512x512 \
            "$TMP/${id}_${side}_color.png"
        convert "$base/NORMAL.png" -crop ${sw}x${H}+${sx}+${Y} +repage \
            -crop ${lw}x${lh}+${lx}+${ly} +repage \
            -resize 460x460 -background '#8080ff' -gravity center -extent 512x512 \
            "$TMP/${id}_${side}_normal.png"
        convert "$base/AO.png" "$base/ROUGHNESS.png" "$base/OPACITY.png" \
            -crop ${sw}x${H}+${sx}+${Y} +repage \
            -crop ${lw}x${lh}+${lx}+${ly} +repage \
            -resize 460x460 -background white -gravity center -extent 512x512 \
            -channel R,G,B -combine "$TMP/${id}_${side}_params.png"
        idx=$((idx + 1))
    done
done

convert -size 2048x1024 xc:none "$TMP/color.png"
convert -size 2048x1024 xc:'#8080ff' "$TMP/normal.png"
convert -size 2048x1024 xc:'#ffffffff' "$TMP/params.png"
i=0
for id in Leaf001 Leaf002 Leaf003; do
    for side in left right; do
        x=$(((i % 4) * 512)); y=$(((i / 4) * 512))
        convert "$TMP/color.png" "$TMP/${id}_${side}_color.png" -geometry +${x}+${y} -composite "$TMP/color.png"
        convert "$TMP/normal.png" "$TMP/${id}_${side}_normal.png" -geometry +${x}+${y} -composite "$TMP/normal.png"
        convert "$TMP/params.png" "$TMP/${id}_${side}_params.png" -geometry +${x}+${y} -composite "$TMP/params.png"
        i=$((i + 1))
    done
done

cp "$TMP/color.png" "$OUT/leaf_atlas_color.png"
cp "$TMP/normal.png" "$OUT/leaf_atlas_normal.png"
cp "$TMP/params.png" "$OUT/leaf_atlas_params.png"
identify "$OUT/leaf_atlas_color.png" "$OUT/leaf_atlas_normal.png" "$OUT/leaf_atlas_params.png"
