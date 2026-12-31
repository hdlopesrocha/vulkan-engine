#!/usr/bin/env bash
# Shared CPU-only build helper for the tree asset migration tool and tests.
# Compiles the common translation units into a parallel object cache under
# TMPDIR so the thin CLI and the test executable reuse the same objects.

build_tree_asset_migration_common() {
    local build_dir="${TMPDIR:-/tmp}/tree_asset_migration_build"
    local obj_dir="$build_dir/obj"
    local stamp="$build_dir/stamp"
    local jobs="${TREE_ASSET_MIGRATION_JOBS:-8}"
    mkdir -p "$obj_dir"

    local sdf_srcs octree_srcs terrain_srcs math_srcs geom_srcs settings_doc_srcs memory_srcs
    mapfile -t sdf_srcs < <(find src/geometry/sdf -name '*.cpp' ! -name 'SatelliteDistance.cpp' | sort)
    mapfile -t octree_srcs < <(find src/geometry/octree -maxdepth 1 -name '*.cpp' | sort)
    mapfile -t terrain_srcs < <(find src/geometry/octree/terrain -maxdepth 1 -name '*.cpp' | sort)
    mapfile -t math_srcs < <(find src/core/math -maxdepth 1 -name '*.cpp' ! -name 'RasterHeightFunction.cpp' | sort)
    mapfile -t geom_srcs < <(find src/core/math/geometry -maxdepth 1 -name '*.cpp' | sort)
    mapfile -t settings_doc_srcs < <(find src/core/settings/document -name '*.cpp' | sort)
    mapfile -t memory_srcs < <(find src/core/memory -maxdepth 1 -name '*.cpp' | sort)

    local sources=(
        src/world/trees/document/TreeAssetBindingMigration.cpp
        src/world/trees/document/FoliageDocument.cpp
        src/world/trees/document/TreeDocument.cpp
        src/world/trees/document/TreeDocumentLibrary.cpp
        src/world/landmarks/document/ModelDocument.cpp
        src/world/landmarks/document/ModelDocumentLibrary.cpp
        src/world/trees/TreeGeometry.cpp
        src/world/trees/TreeHandler.cpp
        src/world/trees/TreeMaterialStampPlan.cpp
        src/world/trees/TreeMaterialSlot.cpp
        src/world/trees/TreeMaterialBrush.cpp
        src/world/botanical/BotanicalMaterialMode.cpp
        src/world/botanical/BotanicalMaterialDomain.cpp
        src/world/botanical/BotanicalProceduralBase.cpp
        src/world/botanical/BotanicalLegacyImageLayer.cpp
        src/world/botanical/BotanicalMaterialBinding.cpp
        src/world/botanical/BotanicalMaterialCatalog.cpp
        src/world/botanical/BotanicalBarkCatalog.cpp
        src/world/botanical/BotanicalBarkModel.cpp
        src/world/botanical/BotanicalBarkProfile.cpp
        src/world/botanical/BotanicalWoodProfile.cpp
        src/geometry/procedural/ProceduralTextureCatalog.cpp
        src/geometry/procedural/ProceduralTextureDocument.cpp
        src/geometry/procedural/ProceduralTextureFamily.cpp
        src/geometry/procedural/ProceduralTextureSettings.cpp
        src/geometry/procedural/ProceduralCompositionTechnique.cpp
        src/geometry/procedural/ProceduralDisplacementEncoding.cpp
        src/geometry/procedural/ProceduralSdfBounds.cpp
        src/geometry/procedural/ProceduralCoordinateSpace.cpp
        src/geometry/procedural/StadiumMaterialProfiles.cpp
        src/geometry/materials/TextureSetDocument.cpp
        src/world/trees/TreeGenerator.cpp
        src/world/trees/AttractorField.cpp
        src/world/trees/TreeGrowthEnvironment.cpp
        src/world/trees/TreeSpatialGrid.cpp
        src/world/trees/TreeGenerationConfig.cpp
        src/world/trees/foliage/FoliageSystem.cpp
        src/world/trees/species/TreeAgeProfile.cpp
        src/world/trees/species/TreeSpeciesRegistry.cpp
        src/world/trees/species/TreeSpeciesPresets.cpp
        src/world/trees/TreeParametersValidator.cpp
        src/world/trees/TreeParameters.cpp
        src/world/botanical/BotanicalBarkMaterial.cpp
        src/world/trees/TreeExportStats.cpp
        src/world/trees/TreeValidationCatalog.cpp
        src/core/io/DocumentJson.cpp
        src/core/io/GeoJsonValue.cpp
        src/core/io/JsonWriter.cpp
        src/core/io/FileReader.cpp
        src/core/math/Math.cpp
        src/world/scenes/document/SceneDocumentCamera.cpp
        src/world/scenes/document/SceneDocumentLight.cpp
        src/world/scenes/document/SceneDocumentLayer.cpp
        src/world/scenes/document/SceneDocument.cpp
        src/world/scenes/OpenWorldTerrainSettings.cpp
        src/world/wildlife/WildlifeConfig.cpp
        src/world/environment/SurfaceFormationConfig.cpp
        src/world/worldgen/WorldGenesisConfig.cpp
        src/world/worldgen/WorldGenerationQuality.cpp
        src/world/worldgen/WorldGenerationConfig.cpp
        src/world/insects/InsectEcologyConfig.cpp
        src/world/ecology/EcologicalEvolutionConfig.cpp
        src/world/hydrology/HydrologyEvolutionConfig.cpp
        src/world/hydrology/HydrologyLandscapePreset.cpp
        src/world/hydrology/HydrologyConfig.cpp
        src/world/hydrology/HydrologyFlowAlgorithm.cpp
        src/world/hydrology/HydrologyDepressionMode.cpp
        src/world/hydrology/HydrologyFlowDirection.cpp
        src/world/hydrology/HydrologyChannelClass.cpp
        src/world/hydrology/HydrologyLakeClass.cpp
        src/world/hydrology/HydrologyWetnessClass.cpp
        src/world/geotime/GeologicalTime.cpp
        src/world/geotime/GeologicalEventType.cpp
        src/world/geotime/GeologicalSpatialInfluence.cpp
        src/world/geotime/GeologicalEvent.cpp
        src/world/geotime/GeologicalTimelineConfig.cpp
        src/world/geotime/GeologicalPreset.cpp
        src/world/geotime/GeologicalRockType.cpp
        src/world/ecosystem/EcosystemConfig.cpp
        src/world/ecosystem/EcosystemPreset.cpp
        src/world/erosion/ErosionConfig.cpp
        src/world/climate/ClimateConfig.cpp
        src/world/climate/ClimatePreset.cpp
        src/world/climate/ClimateSeason.cpp
        src/world/climate/ClimateWeatherState.cpp
        src/world/climate/ClimateWeatherModifiers.cpp
        src/world/linear/LinearFeatureType.cpp
        src/world/linear/LinearFeatureSurface.cpp
        src/world/linear/LinearFeatureStyle.cpp
        src/world/linear/LinearFeature.cpp
        src/world/linear/LinearFeatureConfig.cpp
        src/world/linear/LinearRouteRequest.cpp
        src/world/vegetation/VegetationDensityConfig.cpp
        src/world/environment/EnvironmentFieldConfig.cpp
        src/world/environment/GeologicalFormationConfig.cpp
        src/world/scenes/OpenWorldTerrainConfig.cpp
        src/world/terrain/FibonacciTerrainParameters.cpp
        src/world/weather/VolumetricSunlightSettings.cpp
        src/world/weather/document/ClimateHemisphere.cpp
        src/world/weather/document/DailyCyclePhase.cpp
        src/world/weather/document/DailyCycleSample.cpp
        src/world/weather/document/MonthlyClimateSample.cpp
        src/world/weather/document/WeatherAstronomyConfig.cpp
        src/world/weather/document/WeatherAuroraConfig.cpp
        src/world/weather/document/WeatherDistribution.cpp
        src/world/weather/document/WeatherDocument.cpp
        src/world/weather/document/WeatherDocumentLibrary.cpp
        src/world/weather/document/WeatherDocumentMetadata.cpp
        src/world/weather/document/WeatherEventDefinition.cpp
        src/world/weather/document/WeatherEventType.cpp
        src/world/weather/document/WeatherProfileReference.cpp
        src/world/weather/document/WeatherSeasonPhaseType.cpp
        src/world/weather/document/WeatherSeasonalPhase.cpp
        src/world/weather/document/WeatherSimulationConfig.cpp
        src/world/weather/document/WeatherSimulationProfile.cpp
        src/world/weather/document/WeatherStateJson.cpp
        src/world/weather/WeatherState.cpp
        src/world/weather/WeatherSeason.cpp
        src/world/weather/WeatherPreset.cpp
        src/world/weather/NightSettings.cpp
        src/world/weather/StarSettings.cpp
        src/world/weather/MoonSettings.cpp
        src/world/weather/AuroraSettings.cpp
        src/world/weather/SnowSettings.cpp
        src/world/weather/DustSettings.cpp
        src/geometry/brushes/brush/SimpleBrush.cpp
        src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.cpp
        src/core/animation/AnimationAsset.cpp
        src/core/animation/AnimationAssetManifest.cpp
        src/core/animation/AnimationJson.cpp
    )
    sources+=("${settings_doc_srcs[@]}" "${memory_srcs[@]}" "${sdf_srcs[@]}" "${octree_srcs[@]}" "${terrain_srcs[@]}" "${math_srcs[@]}" "${geom_srcs[@]}")

    if [[ -f "$stamp" ]]; then
        if find src -name '*.hpp' -newer "$stamp" -print -quit | grep -q .; then
            rm -rf "$obj_dir"
            mkdir -p "$obj_dir"
        fi
    fi

    local todo=()
    for src in "${sources[@]}"; do
        local obj="$obj_dir/${src//\//_}.o"
        if [[ ! -f "$obj" || "$src" -nt "$obj" ]]; then
            todo+=("$src")
        fi
    done
    if ((${#todo[@]} > 0)); then
        echo "=== compiling ${#todo[@]} tree asset migration object(s) ($jobs jobs) ===" >&2
        export TREE_ASSET_MIGRATION_OBJ_DIR="$obj_dir"
        printf '%s\0' "${todo[@]}" | xargs -0 -P "$jobs" -n 1 bash -c '
            src="$1"
            obj="$TREE_ASSET_MIGRATION_OBJ_DIR/${src//\//_}.o"
            g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -I. -Ithird_party -c "$src" -o "$obj"
        ' _
    fi
    touch "$stamp"

    local objs=()
    for src in "${sources[@]}"; do
        objs+=("$obj_dir/${src//\//_}.o")
    done
    TREE_ASSET_MIGRATION_BUILD_DIR="$build_dir"
    TREE_ASSET_MIGRATION_COMMON_OBJS="${objs[*]}"
    export TREE_ASSET_MIGRATION_BUILD_DIR TREE_ASSET_MIGRATION_COMMON_OBJS
}
