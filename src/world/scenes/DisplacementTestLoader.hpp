#pragma once

#include <cmath>
#include <iostream>

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"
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

        int tileSize = 32;
        int materialBrush = 7;
        glm::vec3 slabCenter(0.0f);
        glm::vec3 slabHalfExtents(256.0f, 32.0f, 256.0f);
        glm::vec3 sphereCenter(0.0f, 160.0f, 0.0f);
        float sphereRadius = 128.0f;
        if (const SceneDocument* document = sceneDocument()) {
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration, "tileSize",
                                    number) && number >= 1.0) {
                tileSize = static_cast<int>(std::llround(number));
            }
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "materialBrush", number)) {
                materialBrush = static_cast<int>(std::llround(number));
            }
            if (const geojson::Value* slab =
                    document->configMember("slab");
                slab && slab->isObject()) {
                sceneJsonReadVec3(sceneJsonMember(*slab, "center"), slabCenter);
                sceneJsonReadVec3(sceneJsonMember(*slab, "halfExtents"),
                                  slabHalfExtents);
            }
            if (const geojson::Value* sphere =
                    document->configMember("sphere");
                sphere && sphere->isObject()) {
                sceneJsonReadVec3(sceneJsonMember(*sphere, "center"),
                                  sphereCenter);
                if (sceneJsonReadNumber(*sphere, "radius", number) &&
                    number > 0.0) {
                    sphereRadius = static_cast<float>(number);
                }
            }
        }
        Simplifier simplifier(0.05f);

        // Flat slab: default 512 x 64 x 512, top face at y = 32.
        {
            BoundingBox box(slabCenter - slabHalfExtents,
                            slabCenter + slabHalfExtents);
            Transformation model(box.getLength() * 0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function(model, tileSize);
            layer.apply(AddSignedDistanceOperation(), function,
                        SimpleBrush(materialBrush),
                        TriplanarMappingPainter(), tileSize, simplifier, update, remove);
            std::cout << "\ttest scene: displaced slab" << std::endl;
        }
        // Sphere: silhouette / normal / shadow test.
        {
            Transformation model(glm::vec3(sphereRadius), sphereCenter,
                                 0, 0, 0);
            SphereDistanceFunction function(model, tileSize);
            layer.apply(AddSignedDistanceOperation(), function,
                        SimpleBrush(materialBrush),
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
