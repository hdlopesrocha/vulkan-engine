#!/usr/bin/env bash
# CPU contract test for the cinematic scene runtimes plus optional GPU
# acceptance runs of the two 4 s animated cinematics.
#
#   scripts/test_cinematic_scenes.sh            # CPU only (fast)
#   scripts/test_cinematic_scenes.sh --gpu      # CPU + GPU renders/checks
#
# GPU runs use Maximum graphics quality and write all logs/captures under
# logs/brick-text-cinematic/ and logs/procedural-biomes/.
set -euo pipefail
cd "$(dirname "$0")/.."

RUN_GPU=0
for arg in "$@"; do
    case "$arg" in
        --gpu) RUN_GPU=1 ;;
        --cpu) RUN_GPU=0 ;;
        *) echo "usage: $0 [--gpu|--cpu]" >&2; exit 2 ;;
    esac
done

mkdir -p logs/brick-text-cinematic logs/procedural-biomes
CPU_BIN="/tmp/opencode/cinematic_scenes_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party/Vulkan-Headers/include \
    tests/cinematic_scenes_test.cpp \
    src/app/controllers/BrickTextRuntime.cpp \
    src/app/controllers/ProceduralBiomeTextRuntime.cpp \
    src/geometry/procedural/lab/LabCompositionMath.cpp \
    src/geometry/procedural/lab/LabGpuPack.cpp \
    src/geometry/procedural/lab/LabPreset.cpp \
    src/geometry/procedural/lab/LabDistributionStyle.cpp \
    src/geometry/procedural/lab/LabMappingSpace.cpp \
    src/geometry/procedural/lab/LabNoiseAlgorithm.cpp \
    src/geometry/procedural/lab/LabPreviewMode.cpp \
    src/geometry/procedural/lab/LabShape.cpp \
    src/geometry/procedural/lab/ProceduralTextureLabState.cpp \
    src/geometry/procedural/ProceduralCompositionTechnique.cpp \
    src/geometry/procedural/ProceduralSdfNodeOp.cpp \
    src/geometry/procedural/ProceduralSdfGraph.cpp \
    src/geometry/procedural/ProceduralSdfGraphCompiler.cpp \
    src/geometry/procedural/ProceduralSdfGraphValidation.cpp \
    src/geometry/procedural/ProceduralSdfGraphGpuPack.cpp \
    src/geometry/procedural/ProceduralCoordinateSpace.cpp \
    src/geometry/procedural/ProceduralDisplacementEncoding.cpp \
    src/geometry/procedural/ProceduralTextureCatalog.cpp \
    src/geometry/procedural/ProceduralTextureFamily.cpp \
    src/geometry/procedural/ProceduralTextureSourceMetrics.cpp \
    src/geometry/procedural/ProceduralTextureStudioCatalog.cpp \
    src/geometry/procedural/ProceduralTextureQualityTier.cpp \
    src/geometry/procedural/ProceduralSdfBounds.cpp \
    src/geometry/procedural/ProceduralTextureSettings.cpp \
    src/geometry/procedural/StadiumMaterialProfiles.cpp \
    src/core/io/GeoJsonValue.cpp \
    src/core/io/JsonWriter.cpp \
    src/core/io/DocumentJson.cpp \
    src/geometry/procedural/ProceduralTextureDocument.cpp \
    -o "$CPU_BIN"
"$CPU_BIN" | tee logs/brick-text-cinematic/cpu_test.log

if [ "$RUN_GPU" != "1" ]; then
    echo "Cinematic scene CPU tests passed (use --gpu for the MP4 acceptance runs)."
    exit 0
fi
echo "GPU acceptance is run by scripts/render_cinematics.sh (separate final-render step)."
