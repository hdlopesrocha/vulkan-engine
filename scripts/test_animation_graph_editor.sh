#!/usr/bin/env bash
# Animation Graph Editor tests.
#
# CPU-only by default:
#   * tests/animation_editor_api_test.cpp — registry schema coverage/defaults,
#     project new/save/load/unknown-field round-trip, engine validation
#     diagnostics, render-backend validation gating, status snapshot/video
#     availability contract.
#   * tests/web_animation_graph_test.mjs — pure Vue adapter/history/layout/
#     render-client tests via Node's built-in test runner.
# With --build: also run `npm run build` for the existing Vue app.
set -euo pipefail
SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/core/io/DocumentJson.cpp src/world/weather/VolumetricSunlightSettings.cpp"
cd "$(dirname "$0")/.."

RUN_BUILD=0
for arg in "$@"; do
    case "$arg" in
        --build) RUN_BUILD=1 ;;
        --cpu) RUN_BUILD=0 ;;
        *) echo "usage: $0 [--cpu|--build]" >&2; exit 2 ;;
    esac
done

mkdir -p logs/animation-graph
OUT_DIR="${TMPDIR:-/tmp}"
OUT_DIR="$OUT_DIR/opencode-animation-graph-tests"
mkdir -p "$OUT_DIR"

CORE_SRCS=(
    src/core/io/JsonWriter.cpp
    src/core/io/GeoJsonValue.cpp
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
    tests/animation_editor_api_test.cpp \
    "${CORE_SRCS[@]}" \
    src/geometry/sdf/composition/BrushEntryJson.cpp \
    src/geometry/sdf/composition/CompositeBrush.cpp \
    src/commands/animation/AnimationCommandFactory.cpp \
    src/server/Value.cpp \
    src/server/AgentApi.cpp \
    src/server/AnimationEditorApi.cpp \
    -o "$OUT_DIR/animation_editor_api_test"
"$OUT_DIR/animation_editor_api_test" | tee logs/animation-graph/editor_api_test.log

node --test tests/web_animation_graph_test.mjs | tee logs/animation-graph/web_animation_graph_test.log

if [ "$RUN_BUILD" = "1" ]; then
    if [ ! -d src/server/web/node_modules ]; then
        (cd src/server/web && npm ci)
    fi
    (cd src/server/web && npm run build) | tee logs/animation-graph/web_build.log
fi

echo "Animation Graph Editor tests passed."
