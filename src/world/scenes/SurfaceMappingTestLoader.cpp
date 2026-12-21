#include "src/world/scenes/SurfaceMappingTestLoader.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"

#include <iostream>
#include <vector>

#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/effects/PerlinDistortDistanceEffect.hpp"
#include "src/geometry/sdf/effects/RockChopDistanceEffect.hpp"
#include "src/geometry/sdf/composition/CompositeBrush.hpp"
#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"
#include "src/geometry/sdf/composition/CompositeBrushSdf.hpp"
#include "src/geometry/sdf/composition/CompositeOperationType.hpp"
#include "src/geometry/sdf/composition/CompositePrimitive.hpp"
#include "src/geometry/sdf/composition/IntersectionParameters.hpp"
#include "src/geometry/sdf/composition/SmoothOperationParameters.hpp"
#include "src/world/scenes/TestShapeMaterials.hpp"

namespace {
constexpr float kRootHalfExtent = 512.0f;
constexpr float kTileSize = 8.0f;
constexpr float kSlabTileSize = 16.0f;
}  // namespace

void SurfaceMappingTestLoader::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    if (octrees.empty() || !octrees[0]) return;
    Octree& layer = *octrees[0];
    Octree::OctreeNodeDataHandler update;
    Octree::OctreeNodeDataHandler remove;
    if (!updateHandlers.empty()) update = updateHandlers[0];
    if (!deleteHandlers.empty()) remove = deleteHandlers[0];

    int brush = 7;
    if (materialBrushes_[0] != kNoTestMaterialOverride)
        brush = materialBrushes_[0];
    float rootHalfExtent = kRootHalfExtent;
    float shapeTileSize = kTileSize;
    float slabTileSize = kSlabTileSize;
    if (const SceneDocument* document = sceneDocument()) {
        double number = 0.0;
        if (materialBrushes_[0] == kNoTestMaterialOverride &&
            sceneJsonReadNumber(document->sceneConfiguration,
                                "defaultMaterialBrush", number)) {
            brush = static_cast<int>(std::llround(number));
        }
        if (sceneJsonReadNumber(document->sceneConfiguration,
                                "rootHalfExtent", number) && number > 0.0)
            rootHalfExtent = static_cast<float>(number);
        if (sceneJsonReadNumber(document->sceneConfiguration, "tileSize",
                                number) && number > 0.0)
            shapeTileSize = static_cast<float>(number);
        if (sceneJsonReadNumber(document->sceneConfiguration, "slabTileSize",
                                number) && number > 0.0)
            slabTileSize = static_cast<float>(number);
    }
    layer.setMin(glm::vec3(-rootHalfExtent));
    layer.setLength(2.0f * rootHalfExtent);
    layer.reset();
    Simplifier simplifier(0.05f);

    auto add = [&](SignedDistanceFunction& shape, const char* label,
                   float tile, int materialBrush) {
        layer.apply(AddSignedDistanceOperation(), shape,
                    SimpleBrush(materialBrush), TriplanarMappingPainter(),
                    tile, simplifier, update, remove);
        std::cout << "\tsurface mapping test: " << label
                  << " (material " << materialBrush << ", tile "
                  << tile << "m)" << std::endl;
    };

    // A: Sphere — closed surface, local orientation, chart coverage.
    {
        const glm::vec3 center(-112.0f, 45.0f, -92.0f);
        Transformation model(glm::vec3(50.0f), center, 0.0f, 0.0f, 0.0f);
        SphereDistanceFunction sphere(model, shapeTileSize);
        add(sphere, "A sphere", shapeTileSize, brush);
    }

    // B: Torus — curved surface, geodesic transport, angular continuity.
    {
        const glm::vec3 center(112.0f, 45.0f, -92.0f);
        Transformation model(glm::vec3(66.0f), center, 0.0f, 0.0f, 0.0f);
        TorusDistanceFunction torus(glm::vec2(0.50f, 0.25f), model, shapeTileSize);
        add(torus, "B torus", shapeTileSize, brush);
    }

    // C: Complex rock terrain — high curvature irregular organic shape.
    {
        const glm::vec3 center(-112.0f, 45.0f, 92.0f);
        Transformation model(glm::vec3(52.0f, 48.0f, 52.0f), center,
                             0.0f, 0.0f, 0.0f);
        BoxDistanceFunction base(model, shapeTileSize);
        PerlinDistortDistanceEffect rough(base, 12.0f, 0.018f,
                                          glm::vec3(0.0f), 0.0f, 1.0f,
                                          model, shapeTileSize);
        RockChopDistanceEffect rock(rough, 26.0f, 0.045f, 2.4f, 14, 0.2f,
                                    model, shapeTileSize);
        add(rock, "C complex rock terrain", shapeTileSize, brush);
    }

    // D: Recursive SDF CSG combinations.
    {
        const glm::vec3 center(112.0f, 45.0f, 92.0f);
        CompositeBrush composite;
        CompositePrimitive sphere;
        sphere.sdfType = 0;
        sphere.translate = center + glm::vec3(-22.0f, 0.0f, -8.0f);
        sphere.scale = glm::vec3(40.0f);
        sphere.materialIndex = brush;
        CompositePrimitive box;
        box.sdfType = 1;
        box.translate = center + glm::vec3(22.0f, 4.0f, 8.0f);
        box.scale = glm::vec3(30.0f, 24.0f, 26.0f);
        box.materialIndex = brush;
        CompositePrimitive torus;
        torus.sdfType = 5;
        torus.translate = center + glm::vec3(-2.0f, -8.0f, 20.0f);
        torus.scale = glm::vec3(42.0f);
        torus.torusRadii = glm::vec2(0.50f, 0.20f);
        torus.materialIndex = brush;
        CompositePrimitive capsule;
        capsule.sdfType = 2;
        capsule.translate = center + glm::vec3(-38.0f, 18.0f, -16.0f);
        capsule.scale = glm::vec3(16.0f);
        capsule.capsuleA = glm::vec3(0.0f, -1.0f, 0.0f);
        capsule.capsuleB = glm::vec3(0.0f, 1.0f, 0.0f);
        capsule.capsuleRadius = 0.35f;
        capsule.materialIndex = brush;
        CompositePrimitive cave;
        cave.sdfType = 0;
        cave.translate = center + glm::vec3(8.0f, 8.0f, 12.0f);
        cave.scale = glm::vec3(20.0f);
        cave.materialIndex = brush;
        CompositePrimitive clip;
        clip.sdfType = 1;
        clip.translate = center;
        clip.scale = glm::vec3(52.0f, 46.0f, 50.0f);
        clip.materialIndex = brush;

        const uint32_t a = composite.addPrimitive(sphere);
        const uint32_t b = composite.addPrimitive(box);
        const uint32_t c = composite.addPrimitive(torus);
        const uint32_t d = composite.addPrimitive(capsule);
        const uint32_t e = composite.addPrimitive(cave);
        const uint32_t f = composite.addPrimitive(clip);
        const BrushOperand ab[] = {BrushOperand::primitive(a),
                                   BrushOperand::primitive(b)};
        const uint32_t u1 = composite.addOperation(
            CompositeOperationType::SmoothUnion, ab,
            SmoothOperationParameters{14.0f});
        const BrushOperand u1c[] = {BrushOperand::operation(u1),
                                    BrushOperand::primitive(c)};
        const uint32_t u2 = composite.addOperation(
            CompositeOperationType::SmoothUnion, u1c,
            SmoothOperationParameters{8.0f});
        const BrushOperand u2e[] = {BrushOperand::operation(u2),
                                    BrushOperand::primitive(e)};
        const uint32_t u3 = composite.addOperation(
            CompositeOperationType::SmoothSubtraction, u2e,
            SmoothOperationParameters{6.0f});
        const BrushOperand u3d[] = {BrushOperand::operation(u3),
                                    BrushOperand::primitive(d)};
        const uint32_t u4 = composite.addOperation(
            CompositeOperationType::SmoothUnion, u3d,
            SmoothOperationParameters{4.0f});
        const BrushOperand u4f[] = {BrushOperand::operation(u4),
                                    BrushOperand::primitive(f)};
        const uint32_t root = composite.addOperation(
            CompositeOperationType::Intersection, u4f, IntersectionParameters{});
        composite.setRoot(BrushOperand::operation(root));
        if (validateCompositeBrush(composite)) {
            CompositeBrushSdf csg(composite);
            add(csg, "D SDF CSG combinations", shapeTileSize, brush);
        } else {
            std::cerr << "\tsurface mapping test: invalid CSG composite\n";
        }
    }

    // E: Wide wavy terrain slab with coarser LoD tiles. It spans many octree
    // cells/chunks and sits under the four shapes, so world-space mapping
    // stability across chunk/LoD boundaries is visible directly.
    {
        BoundingBox slab(glm::vec3(-340.0f, -72.0f, -210.0f),
                         glm::vec3(340.0f, -32.0f, 210.0f));
        Transformation model(slab.getLength() * 0.5f, slab.getCenter(),
                             0.0f, 0.0f, 0.0f);
        BoxDistanceFunction base(model, slabTileSize);
        PerlinDistortDistanceEffect terrain(base, 8.0f, 0.010f,
                                            glm::vec3(0.0f), 0.0f, 1.0f,
                                            model, slabTileSize);
        add(terrain, "E terrain slab (chunk/LoD)", slabTileSize, brush);
    }
}

SceneCameraPose SurfaceMappingTestLoader::cameraPose() const {
    SceneCameraPose pose = makeSceneCameraPose(glm::vec3(0.0f, 175.0f, 480.0f),
                                               0.0f, -15.0f, 0.0f);
    pose.farPlane = 6000.0f;
    return pose;
}
