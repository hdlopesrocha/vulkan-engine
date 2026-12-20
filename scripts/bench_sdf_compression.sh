#!/usr/bin/env bash
# Repeatable CPU benchmark for all SDF compression algorithms.
# Writes results under logs/sdf-compression/benchmark.log per AGENTS.md.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p logs/sdf-compression
OUT="${TMPDIR:-/tmp}/sdf_compression_benchmark"
g++ -std=c++23 -O2 -I. -Ithird_party \
    tests/sdf_compression_benchmark.cpp \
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
    -o "$OUT"
"$OUT" | tee logs/sdf-compression/benchmark.log
