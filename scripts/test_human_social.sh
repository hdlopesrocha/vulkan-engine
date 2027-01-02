#!/usr/bin/env bash
# CPU contract tests for the multi-character human social interaction,
# nonverbal communication, gaze, gesture, facial expression, conversation,
# group, physical greeting, event reaction and deterministic replay upgrade.
# No Vulkan device or window.
#
# Usage: scripts/test_human_social.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/human-social-interaction-upgrade/tests
BUILD_DIR="${TMPDIR:-/tmp}/human_social_test_build"
FLAGS="-std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party"
mkdir -p "$BUILD_DIR"

if [ ! -f "$BUILD_DIR/flags.txt" ] || [ "$(cat "$BUILD_DIR/flags.txt")" != "$FLAGS" ]; then
    rm -rf "$BUILD_DIR"
    mkdir -p "$BUILD_DIR/obj"
    printf '%s\n' "$FLAGS" > "$BUILD_DIR/flags.txt"
fi

CORE_ANIM_SRCS=(
    src/core/animation/AnimationClock.cpp
    src/core/animation/AnimationValue.cpp
    src/core/animation/AnimationModifier.cpp
    src/core/animation/AnimationTrack.cpp
    src/core/animation/AnimationPropertyRegistry.cpp
    src/core/animation/AnimationSequence.cpp
    src/core/animation/OverlayLayer.cpp
    src/core/animation/OverlayLayerType.cpp
    src/core/animation/CameraPresetFactory.cpp
    src/core/animation/AnimationProject.cpp
    src/core/animation/PlanetaryCameraTrajectory.cpp
    src/core/animation/PlanetaryTrajectoryKey.cpp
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
)
WORLD_CHARACTER_SRCS=(
    src/world/characters/CharacterInstance.cpp
    src/world/characters/CharacterContactPhase.cpp
    src/world/characters/CharacterContactRegion.cpp
    src/world/characters/CharacterFootContactState.cpp
    src/world/characters/CharacterGaitPhase.cpp
    src/world/characters/CharacterGraspFamily.cpp
    src/world/characters/CharacterGroundSurface.cpp
    src/world/characters/CharacterInteractionAction.cpp
    src/world/characters/CharacterInteractionAffordance.cpp
    src/world/characters/CharacterInteractionController.cpp
    src/world/characters/CharacterInteractionEnvironment.cpp
    src/world/characters/CharacterInteractionIntent.cpp
    src/world/characters/CharacterInteractionObject.cpp
    src/world/characters/CharacterInteractionObjectRole.cpp
    src/world/characters/CharacterInteractionRuntime.cpp
    src/world/characters/CharacterLocomotionController.cpp
    src/world/characters/CharacterLocomotionRuntime.cpp
    src/world/characters/CharacterLocomotionIk.cpp
    src/world/characters/CharacterLocomotionIntent.cpp
    src/world/characters/CharacterLocomotionMode.cpp
    src/world/characters/CharacterPropertyChannels.cpp
    src/world/characters/CharacterUpperBodyGesture.cpp
    src/world/characters/HumanEnvironmentInteractionValidationProject.cpp
    src/world/characters/HumanSocialInteractionValidationProject.cpp
)
MAPFILE="$BUILD_DIR/sources.txt"
{
    ls src/core/character/*.cpp
    ls src/core/voice/*.cpp
    ls src/geometry/character/*.cpp
    ls src/geometry/physics/SdfLocalGeometry.cpp
    ls src/geometry/physics/SdfGeometryLibrary.cpp
    ls src/geometry/physics/SdfCollisionDetector.cpp
    ls src/geometry/physics/SdfRigidBody.cpp
    ls src/geometry/physics/SdfBroadPhase.cpp
    ls src/geometry/physics/SdfContactSolver.cpp
    ls src/geometry/physics/SdfBrickWallSdf.cpp
    printf '%s\n' "${WORLD_CHARACTER_SRCS[@]}"
    ls src/world/characters/CharacterSocial*.cpp
    printf '%s\n' src/world/characters/CharacterSpeechRuntime.cpp
    printf '%s\n' "${CORE_ANIM_SRCS[@]}"
    ls src/core/settings/document/*.cpp
    printf '%s\n' \
        src/world/weather/VolumetricSunlightSettings.cpp \
        src/core/settings/SdfWallDestructionSettings.cpp \
        src/core/settings/SdfMasonryWallDestructionSettings.cpp \
        src/core/settings/MatrixSphereSettings.cpp \
        src/core/io/DocumentJson.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/Math.cpp \
        src/core/io/GeoJsonValue.cpp \
        src/core/io/JsonWriter.cpp \
        src/app/controllers/HumanCharacterStudioController.cpp \
        src/world/scenes/document/SceneDocument.cpp \
        src/world/scenes/document/SceneDocumentCamera.cpp \
        src/world/scenes/document/SceneDocumentLight.cpp \
        src/world/scenes/document/SceneDocumentLayer.cpp \
        src/world/scenes/document/SceneDocumentLibrary.cpp \
        src/world/scenes/document/GeoReferenceDocument.cpp \
        src/world/weather/WeatherSystem.cpp \
        src/world/weather/AtmosphereScaleMode.cpp \
        src/world/weather/CloudDynamicsSettings.cpp \
        src/world/weather/CloudMorphologyProfile.cpp \
        src/world/weather/CloudMorphologySettings.cpp \
        src/world/weather/WeatherEvolution.cpp \
        src/world/weather/WeatherEvolutionMode.cpp \
        src/world/weather/WeatherEvolutionSettings.cpp \
        src/world/weather/WeatherEvolutionStage.cpp \
        src/world/weather/WeatherLabModel.cpp \
        src/world/weather/WeatherRegion.cpp \
        src/world/weather/WeatherRegionType.cpp \
        src/world/weather/WeatherScenario.cpp \
        src/world/weather/WaterProfiles.cpp \
        src/world/weather/PrecipitationKind.cpp \
        src/world/weather/PrecipitationSettings.cpp \
        src/world/weather/SurfaceWaterSettings.cpp \
        src/world/weather/WeatherSimulation.cpp \
        src/world/weather/SolarCalculator.cpp \
        src/world/weather/WeatherState.cpp \
        src/world/weather/WeatherPreset.cpp \
        src/world/weather/WeatherSeason.cpp \
        src/world/weather/WeatherTimeOfDay.cpp \
        src/world/weather/SnowSettings.cpp \
        src/world/weather/DustSettings.cpp \
        src/world/weather/StarSettings.cpp \
        src/world/weather/NightSettings.cpp \
        src/world/weather/MoonSettings.cpp \
        src/world/weather/AuroraSettings.cpp \
        src/world/scenes/OpenWorldTerrainSettings.cpp \
    src/world/wildlife/WildlifeConfig.cpp \
    src/world/environment/SurfaceFormationConfig.cpp \
    src/world/worldgen/WorldGenesisConfig.cpp \
    src/world/worldgen/WorldGenerationQuality.cpp \
    src/world/worldgen/WorldGenerationConfig.cpp \
    src/world/insects/InsectEcologyConfig.cpp \
    src/world/ecology/EcologicalEvolutionConfig.cpp \
    src/world/hydrology/HydrologyEvolutionConfig.cpp \
    src/world/hydrology/HydrologyLandscapePreset.cpp \
    src/world/geotime/GeologicalTime.cpp \
    src/world/geotime/GeologicalEventType.cpp \
    src/world/geotime/GeologicalSpatialInfluence.cpp \
    src/world/geotime/GeologicalEvent.cpp \
    src/world/geotime/GeologicalTimelineConfig.cpp \
    src/world/geotime/GeologicalRockType.cpp \
    src/world/geotime/GeologicalPreset.cpp \
    src/world/ecosystem/EcosystemConfig.cpp \
    src/world/ecosystem/EcosystemPreset.cpp \
    src/world/erosion/ErosionConfig.cpp \
    src/world/climate/ClimateConfig.cpp \
    src/world/climate/ClimatePreset.cpp \
    src/world/climate/ClimateSeason.cpp \
    src/world/climate/ClimateWeatherState.cpp \
    src/world/climate/ClimateWeatherModifiers.cpp \
    src/world/hydrology/HydrologyConfig.cpp \
    src/world/hydrology/HydrologyFlowAlgorithm.cpp \
    src/world/hydrology/HydrologyDepressionMode.cpp \
    src/world/hydrology/HydrologyFlowDirection.cpp \
    src/world/hydrology/HydrologyChannelClass.cpp \
    src/world/hydrology/HydrologyLakeClass.cpp \
    src/world/hydrology/HydrologyWetnessClass.cpp \
    src/world/linear/LinearFeatureType.cpp \
    src/world/linear/LinearFeatureSurface.cpp \
    src/world/linear/LinearFeatureStyle.cpp \
    src/world/linear/LinearFeature.cpp \
    src/world/linear/LinearFeatureConfig.cpp \
    src/world/linear/LinearRouteRequest.cpp \
        src/world/vegetation/VegetationDensityConfig.cpp \
        src/world/environment/EnvironmentFieldConfig.cpp \
        src/world/environment/GeologicalFormationConfig.cpp \
        src/world/scenes/OpenWorldTerrainConfig.cpp \
        src/world/terrain/FibonacciTerrainParameters.cpp
    ls src/world/weather/document/*.cpp
    ls src/world/lighting/*.cpp
} | sort -u > "$MAPFILE"

compile_one() {
    local src="$1"
    local obj="$BUILD_DIR/obj/$(printf '%s' "$src" | tr '/' '_').o"
    if [ ! -f "$obj" ] || [ "$src" -nt "$obj" ]; then
        g++ $FLAGS -c "$src" -o "$obj"
    fi
}
export BUILD_DIR FLAGS
export -f compile_one
JOBS="${JOBS:-$(nproc 2>/dev/null || echo 4)}"
xargs -P "$JOBS" -n 1 -d '\n' bash -c 'compile_one "$1"' _ < "$MAPFILE"

OBJS=()
while IFS= read -r src; do
    OBJS+=("$BUILD_DIR/obj/$(printf '%s' "$src" | tr '/' '_').o")
done < "$MAPFILE"
ar rcs "$BUILD_DIR/libsocial_test.a" "${OBJS[@]}"

g++ $FLAGS tests/human_social_test.cpp "$BUILD_DIR/libsocial_test.a" \
    -o "$BUILD_DIR/human_social_test"
"$BUILD_DIR/human_social_test" | tee logs/human-social-interaction-upgrade/tests/human_social_test.log

g++ $FLAGS tests/human_social_studio_test.cpp "$BUILD_DIR/libsocial_test.a" \
    -o "$BUILD_DIR/human_social_studio_test"
"$BUILD_DIR/human_social_studio_test" | tee logs/human-social-interaction-upgrade/tests/human_social_studio_test.log
