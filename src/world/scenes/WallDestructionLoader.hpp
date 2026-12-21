#pragma once

#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/core/types/BrushIndex.hpp"

// Dedicated SDF brick-wall destruction test/cinematics scene. The static
// octree contains only the procedural brick floor slab; the brick wall,
// dense projectile sphere, Voronoi fragments and dust/chip debris are rendered
// from the simulation's separate dynamic SDF scene layer so the static octree
// stays untouched while the wall is cut and fragments move.
class WallDestructionLoader : public SceneLoaderCallback {
public:
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& layer = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        float rootHalfExtent = 16.0f;
        int tile = 2;
        float simplifierTolerance = 0.005f;
        glm::vec3 center(0.0f, -1.5f, 0.0f);
        glm::vec3 size(30.0f, 3.0f, 30.0f);
        int brickMaterialBase = 57;
        if (const SceneDocument* document = sceneDocument()) {
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "rootHalfExtent", number) && number > 0.0)
                rootHalfExtent = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration, "tileSize",
                                    number) && number >= 1.0)
                tile = static_cast<int>(std::llround(number));
            if (sceneJsonReadNumber(document->sceneConfiguration, "simplifier",
                                    number) && number >= 0.0)
                simplifierTolerance = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "brickMaterialBase", number) &&
                number >= 0.0) {
                brickMaterialBase = static_cast<int>(std::llround(number));
            }
            if (const geojson::Value* floor =
                    document->configMember("floor");
                floor && floor->isObject()) {
                sceneJsonReadVec3(sceneJsonMember(*floor, "center"), center);
                sceneJsonReadVec3(sceneJsonMember(*floor, "size"), size);
            }
        }
        layer.setMin(glm::vec3(-rootHalfExtent));
        layer.setLength(2.0f * rootHalfExtent);
        layer.reset();

        // 2 m leaf cells need the slab to span a grid plane strictly inside
        // the solid (y=-2) while the visible top face stays at y=0; a 1 m slab
        // with corners only at y=+/-4.. evaluated all-positive and classified
        // the root empty. Default slab is 30 x 3 x 30 m, top y=0.
        Simplifier simplifier(simplifierTolerance);
        BoundingBox box(center - size * 0.5f, center + size * 0.5f);
        Transformation model(size * 0.5f, center, 0.0f, 0.0f, 0.0f);
        BoxDistanceFunction shape(model, tile);
        layer.apply(AddSignedDistanceOperation(), shape,
                    SimpleBrush(makeProceduralBrush(brickMaterialBase)),
                    TriplanarMappingPainter(), tile, simplifier, update, remove);
        std::cout << "\twall destruction scene: procedural brick floor stamped "
                     "(top y=0, static octree preserved)\n";
    }

    SceneCameraPose cameraPose() const override {
        // Three-quarter view of the 4 x 3 m wall at the origin, low enough to
        // see both the projectile approach (-Z) and the brick fall on the floor.
        SceneCameraPose pose = makeSceneCameraPose(
            glm::vec3(2.7f, 2.15f, 6.2f), 23.5f, -6.8f, 0.0f);
        pose.farPlane = 2000.0f;
        return pose;
    }
};
