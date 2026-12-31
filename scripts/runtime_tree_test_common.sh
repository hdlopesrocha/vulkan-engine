#!/usr/bin/env bash
# Shared CPU-only object cache for runtime tree cache/forest/validation tests.
# Reuses the Task 28 tree/document/botanical object cache and adds the runtime
# cache/builder/validation sources that are not part of the migration tool.
build_runtime_tree_test_common() {
    cd "$(dirname "${BASH_SOURCE[0]}")/.."
    source scripts/build_tree_asset_migration_common.sh
    build_tree_asset_migration_common

    local build_dir="$TREE_ASSET_MIGRATION_BUILD_DIR"
    local obj_dir="$build_dir/runtime_obj"
    mkdir -p "$obj_dir"
    local jobs="${TREE_RUNTIME_TEST_JOBS:-8}"
    local sources=(
        src/world/trees/TreeImpostor.cpp
        src/geometry/octree/raymarch/OctreeRaymarchTable.cpp
        src/world/scenes/BiomeTreeCache.cpp
        src/world/scenes/BiomeForestBuilder.cpp
        src/world/scenes/components/TreeLabValidationScene.cpp
        src/render/gpu/resources/procedural/ProceduralMaterialActivation.cpp
        src/world/scenes/BiomeForestBuildSettings.cpp
        src/geometry/geodata/ForestMask.cpp
        src/world/ecology/EcologicalRenderSnapshot.cpp
        src/world/ecosystem/EcosystemField.cpp
        src/world/linear/LinearFeatureNetwork.cpp
        src/world/vegetation/ForestConfiguration.cpp
        src/world/vegetation/MaterialVegetationContext.cpp
        src/world/vegetation/VegetationDensityField.cpp
        src/world/vegetation/VegetationDistribution.cpp
        src/world/vegetation/VegetationLayer.cpp
        src/world/vegetation/VegetationProfile.cpp
        src/world/environment/EnvironmentalField.cpp
        src/world/environment/SurfaceFormationField.cpp
        src/world/climate/ClimateField.cpp
        src/world/ecosystem/EcosystemSpeciesProfile.cpp
        src/world/linear/LinearFeatureCurve.cpp
        src/world/linear/LinearFeatureVerticalProfile.cpp
        src/geometry/materials/MaterialMixEvaluator.cpp
        src/geometry/materials/MaterialMixLibrary.cpp
        src/world/environment/GeologicalFormation.cpp
        src/world/hydrology/HydrologyField.cpp
    )
    local todo=()
    for src in "${sources[@]}"; do
        local obj="$obj_dir/${src//\//_}.o"
        if [[ ! -f "$obj" || "$src" -nt "$obj" ]]; then
            todo+=("$src")
        fi
    done
    if ((${#todo[@]} > 0)); then
        echo "=== compiling ${#todo[@]} runtime tree test object(s) ===" >&2
        export TREE_RUNTIME_TEST_OBJ_DIR="$obj_dir"
        printf '%s\0' "${todo[@]}" | xargs -0 -P "$jobs" -n 1 bash -c '
            src="$1"
            obj="$TREE_RUNTIME_TEST_OBJ_DIR/${src//\//_}.o"
            extra=()
            if [[ "$src" == "src/world/scenes/BiomeForestBuilder.cpp" ]]; then
                extra=(-DBIOME_FOREST_BUILDER_TEST_SEAM)
            elif [[ "$src" == "src/world/scenes/BiomeTreeCache.cpp" ]]; then
                extra=(-DBIOME_TREE_CACHE_TEST_SEAM)
            fi
            g++ -std=c++23 -O2 -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -I. -Ithird_party "${extra[@]}" -c "$src" -o "$obj"
        ' _
    fi
    local extra=()
    for src in "${sources[@]}"; do
        extra+=("$obj_dir/${src//\//_}.o")
    done
    TREE_RUNTIME_TEST_COMMON_OBJS="$TREE_ASSET_MIGRATION_COMMON_OBJS ${extra[*]}"
    export TREE_RUNTIME_TEST_COMMON_OBJS
}
