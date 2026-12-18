#pragma once

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"

#include <cstdlib>
#include <iostream>

// Deterministic validation scene for the ray visibility and opacity
// accumulation system: three overlapping solid plates using the appended RGBA8
// alpha test material in front of an opaque rock backdrop, plus an opaque
// foreground frame. The scene is only selected by VULKAN_VISIBILITY_TEST=1 and
// contains no other content, so its tiny raymarch table builds quickly.
class VisibilityTestLoader : public SceneLoaderCallback {
public:
    static int alphaMaterialIndex() {
        // sceneTextureTriples() appends the test triple only while
        // VULKAN_VISIBILITY_TEST is set; the last entry is that layer.
        return static_cast<int>(sceneTextureTriples().size()) - 1;
    }

    void loadScene(std::vector<Octree*>& octrees,
                   std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
                   std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& layer = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        // 1024 m half-extent keeps every stamped box's conservative bounding
        // sphere inside the root cube, so the octree never doubles the root
        // and the test table stays small.
        constexpr float kRootHalfExtent = 1024.0f;
        layer.setMin(glm::vec3(-kRootHalfExtent));
        layer.setLength(2.0f * kRootHalfExtent);
        layer.reset();
        if (octrees.size() > 1 && octrees[1]) {
            octrees[1]->setMin(glm::vec3(-kRootHalfExtent));
            octrees[1]->setLength(2.0f * kRootHalfExtent);
            octrees[1]->reset();
        }

        const int alphaMat = alphaMaterialIndex();
        const int tileSize = 8;
        Simplifier simplifier(0.05f);

        auto stampBox = [&](glm::vec3 mn, glm::vec3 mx, int material,
                            const char* label) {
            BoundingBox box(mn, mx);
            Transformation model(box.getLength() * 0.5f, box.getCenter(),
                                 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction function(model, tileSize);
            layer.apply(AddSignedDistanceOperation(), function,
                        SimpleBrush(material), TriplanarMappingPainter(),
                        tileSize, simplifier, update, remove);
            std::cout << "\tvisibility test: " << label << std::endl;
        };

        // Opaque backdrop behind every transparent layer.
        stampBox(glm::vec3(-260.0f, -200.0f, -280.0f),
                 glm::vec3( 260.0f,  200.0f, -240.0f), 7, "opaque backdrop");
        // Three overlapping solid plates with alpha-transparent texture:
        // front-to-back the camera at +Z crosses plate 1, plate 2, plate 3,
        // then the opaque backdrop.
        stampBox(glm::vec3(-200.0f, -150.0f,  112.0f),
                 glm::vec3( 200.0f,  150.0f,  128.0f), alphaMat, "alpha plate 1");
        stampBox(glm::vec3(-200.0f, -150.0f,   12.0f),
                 glm::vec3( 200.0f,  150.0f,   28.0f), alphaMat, "alpha plate 2");
        stampBox(glm::vec3(-200.0f, -150.0f,  -92.0f),
                 glm::vec3( 200.0f,  150.0f,  -76.0f), alphaMat, "alpha plate 3");
        // Opaque foreground occluders framing the transparent stack so both
        // the opaque fast path and transparent accumulation are visible at once.
        stampBox(glm::vec3(-320.0f, -220.0f, 180.0f),
                 glm::vec3(-240.0f,  220.0f, 220.0f), 7, "opaque left post");
        stampBox(glm::vec3( 240.0f, -220.0f, 180.0f),
                 glm::vec3( 320.0f,  220.0f, 220.0f), 7, "opaque right post");

        // Optional continuation test: a water-root slab behind the transparent
        // solid plates and in front of the opaque backdrop. Layer 1 is the
        // scene's transparent/water layer; the raymarch table marks it as a
        // water root from the layer renderer type. This exercises the compact
        // primary continuation across a transparent solid -> later water
        // boundary without changing the default validation image.
        if (std::getenv("VULKAN_VISIBILITY_TEST_WATER") != nullptr &&
            octrees.size() > 1 && octrees[1] != nullptr) {
            Octree& waterLayer = *octrees[1];
            Octree::OctreeNodeDataHandler waterUpdate = update;
            Octree::OctreeNodeDataHandler waterRemove = remove;
            if (updateHandlers.size() > 1) waterUpdate = updateHandlers[1];
            if (deleteHandlers.size() > 1) waterRemove = deleteHandlers[1];
            auto stampWater = [&](glm::vec3 mn, glm::vec3 mx, int material,
                                  const char* label) {
                BoundingBox box(mn, mx);
                Transformation model(box.getLength() * 0.5f, box.getCenter(),
                                     0.0f, 0.0f, 0.0f);
                BoxDistanceFunction function(model, tileSize);
                waterLayer.apply(AddSignedDistanceOperation(), function,
                                 SimpleBrush(material), TriplanarMappingPainter(),
                                 tileSize, simplifier, waterUpdate, waterRemove);
                std::cout << "\tvisibility test: " << label << std::endl;
            };
            // Behind plate 3 (-92..-76) and in front of the backdrop
            // (-280..-240); the top is the water interface the compact path
            // shades when the alpha plates let the primary ray through.
            // Horizontal top interface (water roots reject vertical sides) at
            // y=0 behind plate 3, with the slab extending downward. The
            // optional camera below looks down through the alpha plates and
            // crosses this top face after them.
            stampWater(glm::vec3(-400.0f, -200.0f, -150.0f),
                       glm::vec3( 400.0f,    0.0f, -100.0f), 0,
                       "water continuation slab (VULKAN_VISIBILITY_TEST_WATER)");
        }
    }

    SceneCameraPose cameraPose() const override {
        if (std::getenv("VULKAN_VISIBILITY_TEST_WATER") != nullptr) {
            // Look down through the alpha plates onto the optional water top
            // face behind them.
            return makeSceneCameraPose(glm::vec3(0.0f, 300.0f, 520.0f),
                                       0.0f, -25.0f, 0.0f);
        }
        return makeSceneCameraPose(glm::vec3(0.0f, 0.0f, 520.0f),
                                   0.0f, 0.0f, 0.0f);
    }
};
