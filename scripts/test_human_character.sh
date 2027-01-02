#!/usr/bin/env bash
# CPU contract test for the Human Character Studio foundation: stable ids,
# skeleton/joints, shared geometry templates/COW, conservative SDF evaluation,
# deterministic walking gait and the native four-second Animation Studio project.
# No Vulkan device or window.
#
# Usage: scripts/test_human_character.sh
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p logs/human-character
OUT="${TMPDIR:-/tmp}/human_character_test"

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
    src/core/animation/LunarBodyReference.cpp
    src/core/animation/EarthBodyReference.cpp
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
)

SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/human_character_test.cpp \
    src/core/character/*.cpp \
    src/core/voice/*.cpp \
    src/geometry/character/*.cpp \
    src/world/characters/*.cpp \
    src/geometry/physics/SdfLocalGeometry.cpp \
    src/geometry/physics/SdfGeometryLibrary.cpp \
    src/geometry/physics/SdfCollisionDetector.cpp \
    src/geometry/physics/SdfRigidBody.cpp \
    src/geometry/physics/SdfBroadPhase.cpp \
    src/geometry/physics/SdfContactSolver.cpp \
    src/geometry/physics/SdfBrickWallSdf.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/settings/SdfWallDestructionSettings.cpp \
    src/core/settings/SdfMasonryWallDestructionSettings.cpp \
    src/core/settings/MatrixSphereSettings.cpp \
    $SETTINGS_DOC_SRCS \
    "${CORE_ANIM_SRCS[@]}" \
    -o "$OUT"
"$OUT" | tee logs/human-character/human_character_test.log
