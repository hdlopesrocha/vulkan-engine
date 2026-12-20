#!/usr/bin/env bash
# Headless Vulkan validation (+ optional timestamp benchmark) for the packed
# compressed SDF GPU table. Builds tests/sdf_compression_gpu_test.cpp, runs all
# native encodings (Structural/Dense/Fourier/Wavelet/LowRank/Progressive/
# OriginalTree), LOD samples and combined scene-root dispatch against the CPU
# reference, and verifies SdfCompressionValidation.comp.spv.
#
# Usage: scripts/test_sdf_compression_gpu.sh [--benchmark]
#   --benchmark also measures per-algorithm GPU evaluation time with timestamp
#   queries and saves logs/sdf-compression/gpu_benchmark.log.
# Set SDF_COMPRESSION_SKIP_GPU=1 to skip (callers use it for CPU-only runs).
set -euo pipefail
cd "$(dirname "$0")/.."

if [ "${SDF_COMPRESSION_SKIP_GPU:-0}" = "1" ]; then
    exit 0
fi

SHADER="bin/shaders/computation/octree/SdfCompressionValidation.comp.spv"
if [ ! -f "$SHADER" ]; then
    echo "FAIL: missing compiled shader $SHADER (run 'make -j8 debug' or make shaders)" >&2
    exit 1
fi

mkdir -p logs/sdf-compression
OUT="${TMPDIR:-/tmp}/sdf_compression_gpu_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party -Ithird_party/Vulkan-Headers/include \
    tests/sdf_compression_gpu_test.cpp \
    src/geometry/octree/compression/*.cpp \
    src/geometry/octree/compression/gpu_types/*.cpp \
    src/geometry/sdf/core/SDF.cpp \
    src/geometry/octree/Octree.cpp \
    src/geometry/octree/OctreeAllocator.cpp \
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
    src/core/math/Math.cpp \
    src/core/math/geometry/AbstractBoundingBox.cpp \
    src/core/math/geometry/BoundingBox.cpp \
    src/core/math/geometry/BoundingCube.cpp \
    src/core/math/geometry/BoundingSphere.cpp \
    src/core/math/geometry/Geometry.cpp \
    src/core/math/geometry/Ray.cpp \
    src/core/math/geometry/Transformation.cpp \
    -pthread -lstb -lz \
    $(pkg-config --cflags --libs vulkan) \
    -o "$OUT"

if [ "${1:-}" = "--benchmark" ]; then
    "$OUT" --benchmark "$SHADER" | tee logs/sdf-compression/gpu_benchmark.log
else
    "$OUT" "$SHADER" | tee logs/sdf-compression/gpu_validation.log
fi
