#!/usr/bin/env bash
# CPU contract test for the 8 s stadium human-walk cinematic: merged
# football-stadium + human-character scene document, deterministic Animation
# Studio project, camera entrance/orbit/goal/roof-exit path, frame-synced
# CharacterGait walk tracks, branding banner and render settings.
# No Vulkan device, window or app build is required.
#
# Usage: scripts/test_stadium_human_walk.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/stadium-human-walk
OUT="${TMPDIR:-/tmp}/stadium_human_walk_test"
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
CORE_ANIMATION_SRCS=(
    src/core/io/JsonWriter.cpp
    src/core/io/GeoJsonValue.cpp
    src/core/animation/AnimationClock.cpp
    src/core/animation/AnimationValue.cpp
    src/core/animation/AnimationModifier.cpp
    src/core/animation/AnimationTrack.cpp
    src/core/character/CharacterBoneId.cpp
    src/core/character/CharacterRegion.cpp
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
)

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    $SETTINGS_DOC_SRCS \
    "${CORE_ANIMATION_SRCS[@]}" \
    tests/stadium_human_walk_test.cpp \
    src/app/controllers/StadiumHumanWalkProject.cpp \
    src/world/characters/HumanWalkAnimation.cpp \
    src/world/characters/CharacterGait.cpp \
    src/world/characters/CharacterPropertyChannels.cpp \
    src/core/character/CharacterSkeleton.cpp \
    src/core/character/SkeletalMorphology.cpp \
    src/core/character/CharacterGaitParameters.cpp \
    src/core/character/SkeletonPose.cpp \
    src/core/character/JointConstraint.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/Math.cpp \
    src/world/scenes/document/SceneDocumentCamera.cpp \
    src/world/scenes/document/SceneDocumentLight.cpp \
    src/world/scenes/document/SceneDocumentLayer.cpp \
    src/world/scenes/document/SceneDocument.cpp \
    src/world/scenes/document/SceneDocumentLibrary.cpp \
    src/world/scenes/document/GeoReferenceDocument.cpp \
    src/world/weather/document/ClimateHemisphere.cpp \
    src/world/weather/document/DailyCyclePhase.cpp \
    src/world/weather/document/DailyCycleSample.cpp \
    src/world/weather/document/MonthlyClimateSample.cpp \
    src/world/weather/document/WeatherAstronomyConfig.cpp \
    src/world/weather/document/WeatherAuroraConfig.cpp \
    src/world/weather/document/WeatherDistribution.cpp \
    src/world/weather/document/WeatherDocument.cpp \
    src/world/weather/document/WeatherDocumentLibrary.cpp \
    src/world/weather/document/WeatherDocumentMetadata.cpp \
    src/world/weather/document/WeatherEventDefinition.cpp \
    src/world/weather/document/WeatherEventType.cpp \
    src/world/weather/document/WeatherProfileReference.cpp \
    src/world/weather/document/WeatherSeasonPhaseType.cpp \
    src/world/weather/document/WeatherSeasonalPhase.cpp \
    src/world/weather/document/WeatherSimulationConfig.cpp \
    src/world/weather/document/WeatherSimulationProfile.cpp \
    src/world/weather/document/WeatherStateJson.cpp \
    src/world/weather/WeatherState.cpp \
    src/world/weather/WeatherSeason.cpp \
    src/world/weather/WeatherPreset.cpp \
    src/world/weather/NightSettings.cpp \
    src/world/weather/StarSettings.cpp \
    src/world/weather/MoonSettings.cpp \
    src/world/weather/AuroraSettings.cpp \
    src/world/weather/SnowSettings.cpp \
    src/world/weather/DustSettings.cpp \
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
    src/world/terrain/FibonacciTerrainParameters.cpp \
    -lz \
    -o "$OUT"

"$OUT" | tee logs/stadium-human-walk/cpu_test.log
