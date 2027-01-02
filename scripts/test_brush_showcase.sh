#!/usr/bin/env bash
# CPU contract test for the Brush Showcase cinematic: authored scene document,
# anatomical narration manifest/WAV assets, measured timeline, deterministic
# Animation Studio project/brush command log, preview tracks, timed caption
# overlays, audio/speech tracks, SRT generation, deterministic CPU replay and
# Maximum-preserving render settings. No Vulkan device or window needed.
#
# Usage: scripts/test_brush_showcase.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/brush-showcase
OUT="${TMPDIR:-/tmp}/brush_showcase_test"
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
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
    src/core/voice/WavCodec.cpp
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
SCENE_DOC_SRCS=(
    src/world/scenes/document/SceneDocumentCamera.cpp
    src/world/scenes/document/SceneDocumentLight.cpp
    src/world/scenes/document/SceneDocumentLayer.cpp
    src/world/scenes/document/SceneDocument.cpp
    src/world/scenes/document/SceneDocumentLibrary.cpp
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
)

g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -I. -Ithird_party \
    $SETTINGS_DOC_SRCS \
    "${CORE_ANIMATION_SRCS[@]}" \
    "${SCENE_DOC_SRCS[@]}" \
    tests/brush_showcase_test.cpp \
    src/app/controllers/BrushShowcaseProject.cpp \
    src/geometry/sdf/composition/BrushEntryJson.cpp \
    src/geometry/sdf/composition/CompositeBrush.cpp \
    src/geometry/sdf/composition/CompositeBrushCompiler.cpp \
    src/commands/animation/AnimationCommandFactory.cpp \
    -o "$OUT"

"$OUT" | tee logs/brush-showcase/cpu_test.log
