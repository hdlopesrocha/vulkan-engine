#pragma once

#include <cstdlib>
#include <iostream>

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/core/types/BrushIndex.hpp"

// Dedicated visual-realism comparison scene. The layout is deterministic and
// uses the existing octree/SDF path (loaded materials by default; set
// VULKAN_REALISM_PROCEDURAL=1 to stamp the procedural MSB counterparts):
//   * rock formation with stacked strata and boulders (base 7)
//   * soil/gravel/grass pad with embedded pebbles and roots (1/3/49/38)
//   * snow on flat and tilted surfaces (base 9, plus a bare tilted rock slab)
//   * wet mud depression and wet shoreline rocks (70/48/72)
//   * imperfect brick/stone wall (base 57)
//   * shallow beach basin with a real water layer (octrees[1], top y=0)
//   * distant rock pillars for atmospheric perspective and cloud shadows
// `VULKAN_REALISM_VIEW=0..3` selects the overview, shoreline, wall or
// snow/wet close-up camera. `VULKAN_REALISM_TEST=1` selects the scene;
// `VULKAN_GENERATE_SCENE=realism` works headlessly. Weather, snow, clouds,
// shadows and reflections stay driven by the normal headless overrides.
class RealismTestLoader : public SceneLoaderCallback {
public:
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& solid = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        constexpr float kRootHalfExtent = 512.0f;
        solid.setMin(glm::vec3(-kRootHalfExtent));
        solid.setLength(2.0f * kRootHalfExtent);
        solid.reset();
        Octree* water = nullptr;
        Octree::OctreeNodeDataHandler waterUpdate;
        Octree::OctreeNodeDataHandler waterRemove;
        if (octrees.size() > 1 && octrees[1]) {
            water = octrees[1];
            water->setMin(glm::vec3(-kRootHalfExtent));
            water->setLength(2.0f * kRootHalfExtent);
            water->reset();
            if (updateHandlers.size() > 1) waterUpdate = updateHandlers[1];
            if (deleteHandlers.size() > 1) waterRemove = deleteHandlers[1];
        }

        const int tile = 16;
        const Simplifier simplifier(0.05f);
        const bool procedural =
            std::getenv("VULKAN_REALISM_PROCEDURAL") != nullptr;

        auto brushFor = [&](int base) {
            return procedural ? SimpleBrush(makeProceduralBrush(base))
                              : SimpleBrush(base);
        };
        auto stampBox = [&](Octree& layer, glm::vec3 center, glm::vec3 half,
                            int base, const char* label, float pitchDeg = 0.0f,
                            float yawDeg = 0.0f, float rollDeg = 0.0f,
                            Octree::OctreeNodeDataHandler* hUpdate = nullptr,
                            Octree::OctreeNodeDataHandler* hRemove = nullptr,
                            bool waterLayer = false) {
            Transformation model(half, center, yawDeg, pitchDeg, rollDeg);
            BoxDistanceFunction shape(model, tile);
            Octree::OctreeNodeDataHandler u =
                hUpdate ? *hUpdate : update;
            Octree::OctreeNodeDataHandler r =
                hRemove ? *hRemove : remove;
            const SimpleBrush brush =
                waterLayer ? SimpleBrush(0) : brushFor(base);
            layer.apply(AddSignedDistanceOperation(), shape, brush,
                        TriplanarMappingPainter(), tile, simplifier, u, r);
            std::cout << "\trealism test: " << label << " (base " << base
                      << ")" << std::endl;
        };
        auto stampSphere = [&](Octree& layer, glm::vec3 center, float radius,
                               int base, const char* label,
                               Octree::OctreeNodeDataHandler* hUpdate = nullptr,
                               Octree::OctreeNodeDataHandler* hRemove = nullptr,
                               bool waterLayer = false) {
            Transformation model(glm::vec3(radius), center, 0.0f, 0.0f, 0.0f);
            SphereDistanceFunction shape(model, tile);
            Octree::OctreeNodeDataHandler u =
                hUpdate ? *hUpdate : update;
            Octree::OctreeNodeDataHandler r =
                hRemove ? *hRemove : remove;
            const SimpleBrush brush =
                waterLayer ? SimpleBrush(0) : brushFor(base);
            layer.apply(AddSignedDistanceOperation(), shape, brush,
                        TriplanarMappingPainter(), tile, simplifier, u, r);
            std::cout << "\trealism test: " << label << " (base " << base
                      << ")" << std::endl;
        };
        auto stampRoot = [&](glm::vec3 a, glm::vec3 b, float radius, int base,
                             const char* label) {
            Transformation model(glm::vec3(1.0f), glm::vec3(0.0f), 0.0f, 0.0f,
                                 0.0f);
            TaperedCapsuleDistanceFunction shape(a, b, radius, radius, model,
                                                 tile);
            solid.apply(AddSignedDistanceOperation(), shape, brushFor(base),
                        TriplanarMappingPainter(), tile, simplifier, update,
                        remove);
            std::cout << "\trealism test: " << label << " (base " << base
                      << ")" << std::endl;
        };

        // Broad low lakebed / shore floor. Its top is below the water plane so
        // the water layer is visible across the basin; the tilted beach slab
        // below crosses y=0 to form a real shallow shoreline.
        stampBox(solid, glm::vec3(0.0f, -34.0f, 0.0f),
                 glm::vec3(460.0f, 14.0f, 460.0f), 8, "basin bed");
        stampBox(solid, glm::vec3(125.0f, -6.0f, 165.0f),
                 glm::vec3(225.0f, 9.0f, 135.0f), 8, "tilted beach",
                 0.0f, 0.0f, 5.0f);
        // Wet mud depression and wet rocks at the waterline.
        stampBox(solid, glm::vec3(35.0f, 2.0f, 78.0f),
                 glm::vec3(48.0f, 5.5f, 38.0f), 70, "wet mud bar");
        stampSphere(solid, glm::vec3(60.0f, 12.0f, 125.0f), 14.0f, 48,
                    "wet mud rock");
        stampSphere(solid, glm::vec3(105.0f, 9.0f, 142.0f), 11.0f, 72,
                    "wet shoreline pebble");
        stampSphere(solid, glm::vec3(138.0f, 8.0f, 105.0f), 9.0f, 72,
                    "wet shoreline pebble 2");
        stampSphere(solid, glm::vec3(76.0f, 7.0f, 44.0f), 10.0f, 48,
                    "shoreline rock");

        // Rock formation: stacked strata slabs + boulders (geological layers).
        stampBox(solid, glm::vec3(-188.0f, 30.0f, -138.0f),
                 glm::vec3(78.0f, 38.0f, 66.0f), 7, "rock formation base");
        stampBox(solid, glm::vec3(-205.0f, 82.0f, -148.0f),
                 glm::vec3(62.0f, 28.0f, 52.0f), 7, "rock formation middle",
                 0.0f, 18.0f, 7.0f);
        stampBox(solid, glm::vec3(-166.0f, 128.0f, -124.0f),
                 glm::vec3(44.0f, 24.0f, 38.0f), 7, "rock formation cap",
                 0.0f, -14.0f, -9.0f);
        stampSphere(solid, glm::vec3(-84.0f, 32.0f, -104.0f), 29.0f, 7,
                    "rock boulder");
        stampSphere(solid, glm::vec3(-268.0f, 26.0f, -62.0f), 22.0f, 7,
                    "rock boulder small");

        // Soil/gravel/grass pad with embedded pebbles and roots.
        stampBox(solid, glm::vec3(25.0f, 22.0f, -185.0f),
                 glm::vec3(96.0f, 12.0f, 86.0f), 1, "soil pad");
        stampBox(solid, glm::vec3(20.0f, 33.0f, -190.0f),
                 glm::vec3(72.0f, 4.0f, 62.0f), 49, "gravel patch");
        stampBox(solid, glm::vec3(24.0f, 36.0f, -186.0f),
                 glm::vec3(54.0f, 3.0f, 44.0f), 3, "grass patch");
        stampSphere(solid, glm::vec3(-18.0f, 30.0f, -152.0f), 10.0f, 49,
                    "embedded pebble");
        stampSphere(solid, glm::vec3(44.0f, 29.0f, -136.0f), 8.0f, 49,
                    "embedded pebble 2");
        stampSphere(solid, glm::vec3(72.0f, 27.0f, -176.0f), 7.0f, 49,
                    "embedded pebble 3");
        stampRoot(glm::vec3(-8.0f, 37.0f, -170.0f),
                  glm::vec3(34.0f, 38.0f, -152.0f), 2.4f, 38,
                  "surface root");
        stampRoot(glm::vec3(54.0f, 37.0f, -202.0f),
                  glm::vec3(16.0f, 38.0f, -214.0f), 2.0f, 38,
                  "surface root 2");

        // Snow accumulation over flat and tilted surfaces + bare tilted rock.
        stampBox(solid, glm::vec3(-138.0f, 14.0f, 112.0f),
                 glm::vec3(82.0f, 10.0f, 74.0f), 9, "flat snow pad");
        stampBox(solid, glm::vec3(-238.0f, 68.0f, 16.0f),
                 glm::vec3(48.0f, 16.0f, 58.0f), 9, "tilted snow slab",
                 0.0f, 0.0f, -17.0f);
        stampBox(solid, glm::vec3(-286.0f, 48.0f, 108.0f),
                 glm::vec3(42.0f, 20.0f, 46.0f), 7, "tilted bare rock slab",
                 0.0f, 0.0f, 14.0f);
        stampSphere(solid, glm::vec3(-58.0f, 23.0f, 118.0f), 16.0f, 9,
                    "snow drift");

        // Imperfect brick wall + stone plinth.
        stampBox(solid, glm::vec3(-118.0f, 54.0f, 208.0f),
                 glm::vec3(82.0f, 62.0f, 12.0f), 57, "imperfect brick wall");
        stampBox(solid, glm::vec3(-118.0f, 8.0f, 208.0f),
                 glm::vec3(86.0f, 10.0f, 16.0f), 14, "stone plinth");

        // Distant rock pillars for aerial perspective and cloud-shadow scale.
        stampBox(solid, glm::vec3(-360.0f, 86.0f, -360.0f),
                 glm::vec3(34.0f, 96.0f, 34.0f), 7, "distant pillar");
        stampBox(solid, glm::vec3(370.0f, 72.0f, -330.0f),
                 glm::vec3(28.0f, 82.0f, 28.0f), 7, "distant pillar 2");

        // Actual water root: top surface at y=0.0 fills the basin wherever the
        // terrain is below the water plane; the water shader traces its depth
        // to the lakebed/beach for contact foam, absorption and volume scatter.
        if (water) {
            stampBox(*water, glm::vec3(0.0f, -40.0f, 0.0f),
                     glm::vec3(380.0f, 40.0f, 380.0f), 0, "basin water",
                     0.0f, 0.0f, 0.0f, &waterUpdate, &waterRemove, true);
        }
    }

    SceneCameraPose cameraPose() const override {
        int view = 0;
        if (const char* env = std::getenv("VULKAN_REALISM_VIEW")) {
            view = std::atoi(env);
        }
        SceneCameraPose pose;
        if (view == 1) {
            // Shoreline close-up: wet sand, mud bar, foam and shallow water.
            pose = makeSceneCameraPose(glm::vec3(300.0f, 75.0f, 320.0f),
                                       45.0f, -16.5f, 0.0f);
        } else if (view == 2) {
            // Masonry close-up: brick wall imperfections and stone plinth.
            pose = makeSceneCameraPose(glm::vec3(-20.0f, 110.0f, 320.0f),
                                       50.0f, -17.8f, 0.0f);
        } else if (view == 3) {
            // Snow/wet close-up: flat and tilted snow + wet rock/mud.
            pose = makeSceneCameraPose(glm::vec3(180.0f, 140.0f, 360.0f),
                                       45.0f, -10.0f, 0.0f);
        } else {
            // Overview: rock strata, soil/grass, snow, wall, shoreline, haze.
            pose = makeSceneCameraPose(glm::vec3(430.0f, 260.0f, 520.0f),
                                       39.6f, -18.0f, 0.0f);
        }
        pose.farPlane = 8000.0f;
        return pose;
    }
};
