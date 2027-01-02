#!/usr/bin/env bash
# CPU + shader-static acceptance suite for TASK 04: Earth spherical atmosphere,
# volumetric procedural clouds, deterministic weather, camera-relative
# precision and Animation Lab seek/playback determinism. No Vulkan device.
#
# Usage: scripts/test_earth_atmosphere_clouds.sh
set -euo pipefail
cd "$(dirname "$0")/.."

LOG_DIR="${EARTH_ATMOSPHERE_LOG_DIR:-logs/earth-atmosphere-volumetric-clouds}"
mkdir -p "$LOG_DIR"

OUT="${TMPDIR:-/tmp}/opencode/earth_atmosphere_clouds_test"
mkdir -p "$(dirname "$OUT")"

CORE_ANIMATION_SRCS=(
    src/core/io/JsonWriter.cpp
    src/core/io/GeoJsonValue.cpp
    src/core/io/DocumentJson.cpp
    src/core/animation/AnimationClock.cpp
    src/core/animation/AnimationValue.cpp
    src/core/animation/AnimationModifier.cpp
    src/core/animation/AnimationTrack.cpp
    src/core/character/CharacterBoneId.cpp
    src/core/character/FacialAction.cpp
    src/core/character/FacialExpression.cpp
    src/core/animation/AnimationPropertyRegistry.cpp
    src/core/animation/AnimationSequence.cpp
    src/core/animation/OverlayLayer.cpp
    src/core/animation/OverlayLayerType.cpp
    src/core/animation/CameraPresetFactory.cpp
    src/core/animation/AnimationProject.cpp
    src/core/animation/PlanetaryCameraTrajectory.cpp
    src/core/animation/PlanetaryTrajectoryKey.cpp
    src/core/animation/LunarBodyReference.cpp
    src/core/animation/EarthBodyReference.cpp
    src/core/planetary/CelestialBodyState.cpp
    src/core/planetary/PlanetaryBodyId.cpp
    src/core/planetary/PlanetaryFrameSystem.cpp
    src/core/planetary/PlanetaryGeodeticCoordinate.cpp
    src/core/planetary/PlanetaryReferenceFrame.cpp
    src/core/planetary/PlanetaryRenderOrigin.cpp
    src/core/planetary/PlanetaryRigidTransform.cpp
    src/core/animation/AnimationJson.cpp
    src/core/animation/AnimationCommandStatus.cpp
    src/core/animation/AnimationRecordingMode.cpp
    src/core/animation/AnimationExtrapolationMode.cpp
    src/core/animation/AnimationCommand.cpp
    src/core/animation/AnimationAsset.cpp
    src/core/animation/AnimationAssetManifest.cpp
    src/core/animation/AnimationSceneRecipe.cpp
    src/core/animation/AnimationSimulationConfig.cpp
    src/core/animation/AnimationSimulationState.cpp
    src/core/animation/AnimationSimulationRuntime.cpp
    src/core/animation/AnimationCommandLog.cpp
    src/core/animation/AnimationCommandRegistry.cpp
    src/core/animation/AnimationCpuSceneHost.cpp
    src/core/animation/AnimationLogicalCheckpoint.cpp
    src/core/animation/AnimationCommandRuntime.cpp
    src/core/voice/VoiceExpression.cpp
    src/core/voice/SpeechTimingJson.cpp
    src/core/voice/SpeechClipEventType.cpp
    src/core/voice/SpeechTiming.cpp
    src/core/voice/Phoneme.cpp
    src/core/voice/Viseme.cpp
    src/core/voice/SpeechAlignmentSource.cpp
    src/core/settings/SdfWallDestructionSettings.cpp
    src/core/settings/SdfMasonryWallDestructionSettings.cpp
    src/core/settings/MatrixSphereSettings.cpp
    src/geometry/sdf/composition/BrushEntryJson.cpp
    src/geometry/sdf/composition/CompositeBrush.cpp
    src/commands/animation/AnimationCommandFactory.cpp
    src/core/commands/CommandManager.cpp
    src/core/events/EventManager.cpp
    src/app/commands/CommandRouter.cpp
)

WEATHER_SRCS=(
    src/world/weather/WeatherSystem.cpp
    src/world/weather/AtmosphereScaleMode.cpp
    src/world/weather/CloudDynamicsSettings.cpp
    src/world/weather/CloudMorphologyProfile.cpp
    src/world/weather/CloudMorphologySettings.cpp
    src/world/weather/WeatherEvolution.cpp
    src/world/weather/WeatherEvolutionMode.cpp
    src/world/weather/WeatherEvolutionSettings.cpp
    src/world/weather/WeatherEvolutionStage.cpp
    src/world/weather/WeatherLabModel.cpp
    src/world/weather/WeatherRegion.cpp
    src/world/weather/WeatherRegionType.cpp
    src/world/weather/WeatherScenario.cpp
    src/world/weather/WaterProfiles.cpp
    src/world/weather/PrecipitationKind.cpp
    src/world/weather/PrecipitationSettings.cpp
    src/world/weather/SurfaceWaterSettings.cpp
    src/world/weather/WeatherSimulation.cpp
    src/world/weather/SolarCalculator.cpp
    src/world/weather/WeatherState.cpp
    src/world/weather/WeatherPreset.cpp
    src/world/weather/WeatherSeason.cpp
    src/world/weather/WeatherTimeOfDay.cpp
    src/world/weather/SnowSettings.cpp
    src/world/weather/DustSettings.cpp
    src/world/weather/StarSettings.cpp
    src/world/weather/NightSettings.cpp
    src/world/weather/MoonSettings.cpp
    src/world/weather/MoonRuntime.cpp
    src/world/weather/AuroraSettings.cpp
    src/world/weather/AtmosphericSdfSettings.cpp
    src/world/lighting/LightCollection.cpp
    src/world/lighting/Light.cpp
    src/world/lighting/DirectionalLight.cpp
    src/world/lighting/PointLight.cpp
)

WEATHER_DOC_SRCS="$(find src/world/weather/document -name '*.cpp' | sort)"
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"

echo "=== building Earth atmosphere/clouds CPU test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter \
    -I. -Ithird_party \
    tests/earth_atmosphere_clouds_test.cpp \
    src/world/planetary/EarthWeatherState.cpp \
    src/world/planetary/EarthWeatherProfile.cpp \
    src/world/planetary/EarthAtmosphereFrame.cpp \
    src/world/planetary/EarthAtmosphereModel.cpp \
    src/world/planetary/EarthCloudModel.cpp \
    src/world/planetary/EarthTerrainParameters.cpp \
    src/world/planetary/EarthTerrainSdf.cpp \
    src/world/planetary/EarthGlobalRepresentation.cpp \
    src/world/planetary/EarthPlanetaryBody.cpp \
    src/geometry/sdf/core/SDF.cpp \
    src/geometry/sdf/primitives/BoxDistanceFunction.cpp \
    src/geometry/sdf/operations/MultiUnionDistanceFunction.cpp \
    src/geometry/octree/residency/ChunkStoreManifest.cpp \
    src/geometry/octree/residency/ChunkError.cpp \
    src/geometry/octree/residency/ChunkKey.cpp \
    src/core/math/Math.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/geometry/Ray.cpp \
    src/core/math/geometry/Transformation.cpp \
    "${WEATHER_SRCS[@]}" \
    $WEATHER_DOC_SRCS \
    $SETTINGS_DOC_SRCS \
    "${CORE_ANIMATION_SRCS[@]}" \
    -lstb -lz -lpthread \
    -o "$OUT"

"$OUT" 2>&1 | tee "$LOG_DIR/earth_atmosphere_clouds_test.log"

if command -v glslc >/dev/null 2>&1; then
    echo "=== static: Earth shader compilation + spirv-val ==="
    mkdir -p "$LOG_DIR/shaders"
    SPV="$LOG_DIR/shaders/EarthGlobe.frag.spv"
    glslc --target-env=vulkan1.3 -Ishaders/includes -Ishaders \
        shaders/renderer/earth/EarthGlobe.frag -o "$SPV"
    if command -v spirv-val >/dev/null 2>&1; then
        spirv-val --target-env vulkan1.3 "$SPV"
    fi
    echo "  OK shaders/renderer/earth/EarthGlobe.frag -> $SPV"
fi

echo "PASS: Earth atmosphere/clouds CPU/static checks"
