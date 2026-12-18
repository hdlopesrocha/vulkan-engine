#pragma once

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"

// Dedicated ray-marched lighting test scene: a wide ground slab plus six
// solids at different heights/orientations, arranged so each casts a shadow on
// the ground and on its neighbours. The scene owns its light collection
// (src/world/scenes/SceneLightPresets.cpp, kLightingTestType): one directional key and
// five coloured point lights at different distances/attenuation. All lighting
// controls are the normal shared Light widget; there is no test-only lighting
// code path here.
class LightingTestLoader : public SceneLoaderCallback {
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

        // The framing camera at z = 980 must be inside the root cube; the
        // default [0,30] root would clip every ray outside it.
        {
            constexpr float kRootHalfExtent = 1024.0f;
            layer.setMin(glm::vec3(-kRootHalfExtent));
            layer.setLength(2.0f * kRootHalfExtent);
            layer.reset();
        }

        const int tileSize = 8;
        const int groundTile = 16;
        Simplifier simplifier(0.05f);
        auto add = [&](SignedDistanceFunction& shape, int material,
                       const char* label, int tile = 8) {
            layer.apply(AddSignedDistanceOperation(), shape,
                        SimpleBrush(material), TriplanarMappingPainter(),
                        tile, simplifier, update, remove);
            std::cout << "\tlighting test: " << label << std::endl;
        };

        // Ground: 1200 x 40 x 1200, top face at y = 0. Coarser tiles than the
        // objects keep the octree build small while the objects keep their
        // silhouettes and shadow detail.
        {
            BoundingBox box(glm::vec3(-600.0f, -40.0f, -600.0f),
                            glm::vec3(600.0f, 0.0f, 600.0f));
            Transformation model(box.getLength() * 0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction ground(model, groundTile);
            add(ground, 7, "ground slab", groundTile);
        }
        // Sphere on a raised pedestal axis: overhead shadows on the slab.
        {
            Transformation model(glm::vec3(72.0f), glm::vec3(-230.0f, 82.0f, 0.0f),
                                 0.0f, 0.0f, 0.0f);
            SphereDistanceFunction sphere(model, tileSize);
            add(sphere, 8, "sphere");
        }
        // Axis-aligned box at centre height.
        {
            Transformation model(glm::vec3(120.0f, 90.0f, 90.0f),
                                 glm::vec3(0.0f, 45.0f, 0.0f),
                                 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction boxShape(model, tileSize);
            add(boxShape, 9, "centre box");
        }
        // Tilted box (yaw 30, pitch 15): sloped receiving/casting faces.
        {
            Transformation model(glm::vec3(110.0f, 70.0f, 60.0f),
                                 glm::vec3(250.0f, 80.0f, 30.0f),
                                 30.0f, 15.0f, 0.0f);
            BoxDistanceFunction tilted(model, tileSize);
            add(tilted, 10, "tilted box");
        }
        // Vertical capsule behind the centre.
        {
            Transformation model(glm::vec3(1.0f), glm::vec3(-90.0f, 0.0f, -220.0f),
                                 0.0f, 0.0f, 0.0f);
            CapsuleDistanceFunction capsule(glm::vec3(0.0f, -70.0f, 0.0f),
                                            glm::vec3(0.0f, 70.0f, 0.0f),
                                            38.0f, model, tileSize);
            add(capsule, 11, "vertical capsule");
        }
        // Horizontal cylinder rotated onto its side.
        {
            Transformation model(glm::vec3(140.0f, 60.0f, 140.0f),
                                 glm::vec3(130.0f, 34.0f, -220.0f),
                                 0.0f, 90.0f, 0.0f);
            CylinderDistanceFunction cylinder(model, tileSize);
            add(cylinder, 12, "side cylinder");
        }
        // Torus standing upright: a ring shadow with a hole.
        {
            Transformation model(glm::vec3(150.0f), glm::vec3(0.0f, 150.0f, 240.0f),
                                 0.0f, 90.0f, 0.0f);
            TorusDistanceFunction torus(glm::vec2(0.60f, 0.18f), model, tileSize);
            add(torus, 13, "torus");
        }
    }

    SceneCameraPose cameraPose() const override {
        SceneCameraPose pose = makeSceneCameraPose(glm::vec3(0.0f, 320.0f, 980.0f),
                                                   0.0f, -14.0f, 0.0f);
        pose.farPlane = 8000.0f;
        return pose;
    }
};
