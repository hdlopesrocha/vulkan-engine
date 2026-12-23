#!/usr/bin/env bash
# CPU-only regression test for painted flowing river surfaces (Lisbon/Madeira).
#
# No app, GPU, window or assets beyond the synthetic extract created by the
# test are required. Builds tests/river_surface_test.cpp from the CPU sources
# (Octree, SDF primitives, OSM water reader, river paint/stamp and config),
# runs it, and compiles shaders/includes/octree/RiverSurface.glsl through a
# tiny GLSL wrapper with glslc when available.
#
# Usage: scripts/test_river_surface.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/river-surface/cpu"
mkdir -p "$OUT"

echo "=== CPU: river surface contract ==="
g++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -Werror -I. -Ithird_party \
    tests/river_surface_test.cpp \
    src/world/scenes/RiverSurfaceConfig.cpp \
    src/world/scenes/InlandWaterStamp.cpp \
    src/world/landmarks/infrastructure/OsmWaterAreas.cpp \
    src/geometry/brushes/brush/RiverPaintBrush.cpp \
    src/geometry/brushes/brush/SimpleBrush.cpp \
    src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.cpp \
    src/geometry/geodata/WaterMask.cpp \
    src/geometry/geodata/UtmProjection.cpp \
    src/geometry/sdf/primitives/BoxDistanceFunction.cpp \
    src/geometry/sdf/primitives/RoadDistanceFunction.cpp \
    src/geometry/sdf/primitives/RoadSpline.cpp \
    src/geometry/sdf/primitives/SvgPolygonDistanceFunction.cpp \
    src/geometry/sdf/primitives/SvgShape.cpp \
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
    src/core/io/GeoJsonValue.cpp \
    src/core/io/DocumentJson.cpp \
    src/core/io/JsonWriter.cpp \
    -pthread -lstb -lz \
    -o "$OUT/river_surface_test"

"$OUT/river_surface_test" | tee "$OUT/river_surface_test.log"

if command -v glslc >/dev/null 2>&1; then
    echo "=== GLSL: RiverSurface.glsl standalone compile ==="
    cat > "$OUT/river_shader_test.frag" <<'EOF'
#version 450
#include "shaders/includes/octree/RiverSurface.glsl"
layout(location = 0) out vec4 outColor;
void main() {
    vec3 hsv = vec3(-720.0, 4.0, 4.0);
    float mask = riverSurfaceHsvMask(hsv);
    RiverSurfaceResult r = riverSurfaceShadeDefault(
        vec3(0.25, 0.22, 0.18), vec3(0.0, 1.0, 0.0),
        normalize(vec3(-0.2, 1.0, 0.1)), vec3(10.0, 100.0, -20.0),
        normalize(vec3(0.0, 5.0, 8.0)), 0.85, 0.1, 3.0, mask);
    outColor = vec4(r.albedo + r.normal * 0.001 +
                    vec3(r.roughness, r.reflectionStrength, r.specularStrength),
                    1.0);
}
EOF
    glslc --target-env=vulkan1.3 -fshader-stage=frag -I. \
        "$OUT/river_shader_test.frag" \
        -o "$OUT/river_shader_test.frag.spv"
    echo "ok: RiverSurface.glsl compiled to SPIR-V"
fi

echo "PASS: river surface CPU contract"
