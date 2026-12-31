#!/usr/bin/env bash
# CPU-only Madeira foreground transactional stamping test runner.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/runtime_tree_test_common.sh
build_runtime_tree_test_common
BUILD_DIR="${TREE_ASSET_MIGRATION_BUILD_DIR}"
OBJ_DIR="$BUILD_DIR/madeira_tx_obj"
mkdir -p "$OBJ_DIR" logs/botanical-forest-madeira-transactional
export MADEIRA_TX_OBJ_DIR="$OBJ_DIR"
EXTRA_SRCS=(
    src/world/scenes/components/MadeiraCinematicScene.cpp
    src/world/scenes/MadeiraCinematicRiver.cpp
    src/world/scenes/document/GeoReferenceDocument.cpp
    src/geometry/sdf/primitives/SatelliteDistance.cpp
    src/geometry/geodata/UtmProjection.cpp
    src/core/io/FileReader.cpp
    src/core/math/RasterHeightFunction.cpp
    src/world/landmarks/infrastructure/OsmForestAreas.cpp
    src/world/landmarks/infrastructure/OsmWaterAreas.cpp
    src/geometry/brushes/brush/MadeiraBrush.cpp
    src/geometry/brushes/brush/NormalBrush.cpp
    src/geometry/brushes/brush/OsmBrush.cpp
    src/world/scenes/RiverSurfaceConfig.cpp
    src/world/scenes/InlandWaterStamp.cpp
    src/geometry/geodata/WaterMask.cpp
    src/geometry/brushes/brush/RiverPaintBrush.cpp
)
EXTRA_OBJS=()
for src in "${EXTRA_SRCS[@]}"; do
    obj="$OBJ_DIR/${src//\//_}.o"
    flags=()
    if [[ "$src" == "src/world/scenes/components/MadeiraCinematicScene.cpp" ]]; then
        flags=(-DMADEIRA_CINEMATIC_SCENE_TEST_SEAM)
    fi
    if [[ "$src" == "src/geometry/sdf/primitives/SatelliteDistance.cpp" ]]; then
        g++ -std=c++23 -O2 -ffunction-sections -fdata-sections -Wall -Wextra \
            -Wno-unused-parameter -Wno-unused-function -I. -Ithird_party \
            $(pkg-config --cflags gdal) -c "$src" -o "$obj"
    else
        g++ -std=c++23 -O2 -ffunction-sections -fdata-sections -Wall -Wextra \
            -Wno-unused-parameter -Wno-unused-function -I. -Ithird_party \
            "${flags[@]}" -c "$src" -o "$obj"
    fi
    EXTRA_OBJS+=("$obj")
done
TEST_OBJ="$BUILD_DIR/madeira_foreground_transaction_test.o"
TEST_BIN="$BUILD_DIR/madeira_foreground_transaction_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wshadow -Werror \
    -DMADEIRA_CINEMATIC_SCENE_TEST_SEAM \
    -isystem . -isystem third_party \
    -c tests/madeira_foreground_transaction_test.cpp -o "$TEST_OBJ"
g++ -std=c++23 -O2 "$TEST_OBJ" "${EXTRA_OBJS[@]}" \
    $TREE_RUNTIME_TEST_COMMON_OBJS \
    -Wl,--allow-multiple-definition -Wl,--gc-sections \
    $(pkg-config --libs gdal) -lstb -lz -lpthread -o "$TEST_BIN"
"$TEST_BIN" | tee logs/botanical-forest-madeira-transactional/madeira-foreground-transaction-test.log
