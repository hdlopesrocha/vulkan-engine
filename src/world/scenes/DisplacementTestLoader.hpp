#include <iostream>
#pragma once

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"

// Minimal deterministic scene for the true-displacement tests/benchmarks:
// a flat slab plus a sphere, both on mapping-enabled material 7. It avoids the
// full procedural catalogue's ~30 s CPU build while still exercising a flat
// displaced surface, silhouettes, triplanar mapping and shadow casting.
class DisplacementTestLoader : public SceneLoaderCallback {
public:
    void loadScene(std::vector<Octree*>& octrees,
                   std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
                   std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& layer = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        const int tileSize = 32;
        Simplifier simplifier(0.05f);

        // Flat slab: 512 x 64 x 512, top face at y = 32.
        {
            BoundingBox box(glm::vec3(-256.0f, -32.0f, -256.0f),
                            glm::vec3( 256.0f,  32.0f,  256.0f));
            Transformation model(box.getLength() * 0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function(model, tileSize);
            layer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7),
                        TriplanarMappingPainter(), tileSize, simplifier, update, remove);
            std::cout << "\ttest scene: displaced slab" << std::endl;
        }
        // Sphere: silhouette / normal / shadow test.
        {
            Transformation model(glm::vec3(128.0f), glm::vec3(0.0f, 160.0f, 0.0f),
                                 0, 0, 0);
            SphereDistanceFunction function(model, tileSize);
            layer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7),
                        TriplanarMappingPainter(), tileSize, simplifier, update, remove);
            std::cout << "\ttest scene: displaced sphere" << std::endl;
        }
    }

    SceneCameraPose cameraPose() const override {
        // Close view of the slab and sphere from the -X side, looking +X.
        return makeSceneCameraPose(glm::vec3(-800.0f, 320.0f, 0.0f),
                                   -90.0f, -15.0f, 0.0f);
    }
};
