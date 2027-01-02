#!/usr/bin/env bash
# CPU contract test for the Phase 10 ClothesLabShowcaseProject builder.
# No Vulkan device/window required.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/clothes-lab
OUT="${TMPDIR:-/tmp}/clothes_lab_showcase_project_test"
ANIMATION_SRCS=(
    src/core/animation/AnimationClock.cpp
    src/core/animation/AnimationValue.cpp
    src/core/animation/AnimationModifier.cpp
    src/core/animation/AnimationTrack.cpp
    src/core/animation/AnimationSequence.cpp
    src/core/animation/OverlayLayer.cpp
    src/core/animation/OverlayLayerType.cpp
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
    src/core/animation/AnimationPropertyRegistry.cpp
    src/core/animation/CameraPresetFactory.cpp
    src/core/io/JsonWriter.cpp
    src/core/io/GeoJsonValue.cpp
    src/core/io/DocumentJson.cpp
    src/core/character/CharacterBoneId.cpp
    src/core/character/CharacterRegion.cpp
    src/core/character/CharacterSkeleton.cpp
    src/core/character/SkeletalMorphology.cpp
    src/core/character/JointConstraint.cpp
    src/core/character/SkeletonPose.cpp
    src/core/character/BodyProportions.cpp
    src/core/character/GeometryTemplateKey.cpp
    src/core/character/FacialAction.cpp
    src/core/character/FacialExpression.cpp
    src/core/character/PosePresetCatalogue.cpp
    src/core/character/HandParameters.cpp
    src/core/character/FingerParameters.cpp
    src/core/character/CharacterGaitParameters.cpp
    src/core/character/FacialParameters.cpp
    src/core/voice/VoiceExpression.cpp
    src/core/voice/SpeechTiming.cpp
    src/core/voice/Phoneme.cpp
    src/core/voice/Viseme.cpp
    src/core/voice/SpeechAlignmentSource.cpp
    src/core/voice/SpeechClipEventType.cpp
    src/core/voice/SpeechTimingJson.cpp
    src/core/voice/WavCodec.cpp
    src/core/settings/SdfWallDestructionSettings.cpp
    src/core/settings/SdfMasonryWallDestructionSettings.cpp
    src/core/settings/MatrixSphereSettings.cpp
    src/world/characters/CharacterGait.cpp
    src/app/controllers/ClothesLabShowcaseProject.cpp
)
SETTINGS_DOC_SRCS=( $(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp )
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/clothes_lab_showcase_project_test.cpp \
    "${ANIMATION_SRCS[@]}" \
    "${SETTINGS_DOC_SRCS[@]}" \
    -o "$OUT" 2>&1 | tee logs/clothes-lab/showcase_project_compile.log
"$OUT" | tee logs/clothes-lab/clothes_lab_showcase_project_test.log
