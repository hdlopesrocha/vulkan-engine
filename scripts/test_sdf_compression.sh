#!/usr/bin/env bash
# CPU acceptance test for the adaptive SDF octree compression subsystem.
# Vulkan-free: recursive dedup, Symbol Dictionary, Fourier/Wavelet/LowRank,
# progressive residuals, hybrid optimizer, error/LOD, CoW/incremental,
# serialization, GPU table packing and the deterministic benchmark.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${TMPDIR:-/tmp}/sdf_compression_test"
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -I. -Ithird_party \
    tests/sdf_compression_test.cpp \
    src/geometry/octree/compression/*.cpp \
    src/geometry/octree/compression/gpu_types/*.cpp \
    src/geometry/sdf/core/SDF.cpp \
    src/geometry/octree/Octree.cpp \
    src/geometry/octree/OctreeAllocator.cpp \
    src/geometry/octree/ChildBlock.cpp \
    src/geometry/octree/NodeOperationResult.cpp \
    src/geometry/octree/OctreeNode.cpp \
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
    -o "$OUT"
"$OUT"

if [ "${SDF_COMPRESSION_SKIP_GPU:-0}" != "1" ]; then
    for shader in \
        bin/shaders/computation/octree/SdfCompressionProbe.comp.spv; do
        if [ ! -f "$shader" ]; then
            echo "FAIL: missing compiled shader $shader (run 'make -j8 debug' or make shaders)" >&2
            exit 1
        fi
    done
fi
python3 -m py_compile scripts/blender/octree_import.py
echo "sdf_compression_test: GPU shader/importers check passed"
