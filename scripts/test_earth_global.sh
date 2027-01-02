#!/usr/bin/env bash
# CPU acceptance suite for TASK 03: persistent global Earth representation,
# deterministic procedural Earth SDF terrain, global-to-local octree
# refinement/continuity, persistent body identity independent of camera and
# planetary transforms, existing ChunkResidencyManager disk paging and
# predictive trajectory loading, Animation Lab Earth references and the
# mandatory complete-planet-with-zero-detailed-chunks check.
# No Vulkan device or window is used.
#
# Usage: scripts/test_earth_global.sh
set -euo pipefail
cd "$(dirname "$0")/.."

LOG_DIR="${EARTH_GLOBAL_LOG_DIR:-logs/earth-global-planetary-representation}"
mkdir -p "$LOG_DIR"
OUT="${TMPDIR:-/tmp}/opencode/earth_global_test"
mkdir -p "$(dirname "$OUT")"

CORE_ANIMATION_SRCS=(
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

SETTINGS_DOC_SRCS="$(find src/core/settings/document -name '*.cpp' | sort) src/world/weather/VolumetricSunlightSettings.cpp"

echo "=== building Earth global test ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter \
    -I. -Ithird_party \
    $SETTINGS_DOC_SRCS \
    src/core/io/DocumentJson.cpp \
    tests/earth_global_test.cpp \
    src/world/planetary/EarthTerrainParameters.cpp \
    src/world/planetary/EarthTerrainSdf.cpp \
    src/world/planetary/EarthTerrainRegionSdf.cpp \
    src/world/planetary/EarthGlobalRepresentation.cpp \
    src/world/planetary/EarthPlanetaryBody.cpp \
    src/world/planetary/EarthLodSettings.cpp \
    src/world/planetary/EarthLodPolicy.cpp \
    src/world/planetary/EarthRefinementPlanner.cpp \
    src/world/planetary/EarthTerrainOctree.cpp \
    src/world/planetary/EarthQuiescenceGate.cpp \
    src/world/planetary/EarthChunkResidency.cpp \
    src/world/planetary/MoonTerrainParameters.cpp \
    src/world/planetary/MoonTerrainSdf.cpp \
    src/world/planetary/MoonTerrainRegionSdf.cpp \
    src/world/planetary/MoonLodSettings.cpp \
    src/world/planetary/MoonLodPolicy.cpp \
    src/world/planetary/MoonTerrainOctree.cpp \
    src/world/planetary/MoonChunkResidency.cpp \
    src/world/planetary/MoonQuiescenceGate.cpp \
    src/world/planetary/MoonToEarthJourney.cpp \
    "${CORE_ANIMATION_SRCS[@]}" \
    src/world/weather/MoonRuntime.cpp \
    src/world/weather/MoonSettings.cpp \
    src/geometry/octree/residency/*.cpp \
    src/geometry/octree/compression/*.cpp \
    src/geometry/octree/compression/gpu_types/*.cpp \
    src/geometry/sdf/core/SDF.cpp \
    src/geometry/sdf/primitives/BoxDistanceFunction.cpp \
    src/geometry/sdf/operations/MultiUnionDistanceFunction.cpp \
    src/core/memory/MemoryCategory.cpp \
    src/core/memory/MemorySubsystem.cpp \
    src/core/memory/MemoryRegionId.cpp \
    src/core/memory/MemoryPressureLevel.cpp \
    src/core/memory/MemoryAllocationOutcome.cpp \
    src/core/memory/MemoryRequestPriority.cpp \
    src/core/memory/HostMemoryInfo.cpp \
    src/core/memory/MemoryBudgetConfig.cpp \
    src/core/memory/MemoryAccounting.cpp \
    src/core/memory/MemoryReservation.cpp \
    src/core/memory/GpuMemoryAccounting.cpp \
    src/core/memory/MemoryRegionResidency.cpp \
    src/core/memory/MemoryBudgetController.cpp \
    src/core/memory/MemoryDiagnostics.cpp \
    src/geometry/octree/Octree.cpp \
    src/geometry/octree/OctreeAllocator.cpp \
    src/geometry/octree/OctreeFile.cpp \
    src/geometry/octree/OctreeNodeFile.cpp \
    src/geometry/octree/ChildBlock.cpp \
    src/geometry/octree/NodeOperationResult.cpp \
    src/geometry/octree/OctreeNode.cpp \
    src/geometry/octree/OctreeNodePayload.cpp \
    src/geometry/octree/OctreeNodePayloadPool.cpp \
    src/geometry/octree/OctreeNodePayloadAnalysis.cpp \
    src/geometry/octree/OctreeNodeData.cpp \
    src/geometry/octree/OctreeNodeFrame.cpp \
    src/geometry/octree/ShapeArgs.cpp \
    src/geometry/octree/Simplifier.cpp \
    src/geometry/octree/ThreadPool.cpp \
    src/core/math/BrushPainter.cpp \
    src/core/math/TextureCoordPainter.cpp \
    src/core/math/Camera.cpp \
    src/core/math/Math.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/geometry/Ray.cpp \
    src/core/math/geometry/Transformation.cpp \
    src/geometry/brushes/brush/SimpleBrush.cpp \
    src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.cpp \
    -pthread -lstb -lz \
    -o "$OUT"

export EARTH_GLOBAL_TEST_DIR="$LOG_DIR"
export EARTH_GLOBAL_LOG_DIR="$LOG_DIR"
export EARTH_GLOBAL_PERF_LOG="$LOG_DIR/earth_global_perf.log"
"$OUT" 2>&1 | tee "$LOG_DIR/earth_global_test.log"
test "${PIPESTATUS[0]}" -eq 0
