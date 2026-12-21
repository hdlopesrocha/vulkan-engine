#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/brush/NormalBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/core/types/BrushIndex.hpp"

// Dedicated cinematic landscape for the "v0.5.0" brick-sign film. Builds a
// natural alpine lake diorama entirely from analytic octree SDF fields:
//   * grassy island + stone plinth centred on the sign at z=0
//   * lake water slab (layer 1, top y=0) mirrored in front of the sign
//   * sand shoreline bars, shoreline boulders
//   * layered rock mountain range with snow caps and foothills
//   * procedural bark-trunk + leafy canopy trees and grass-bearing turfs
// The animated brick sign itself is NOT part of the static octree: MyApp's
// BrickTextRuntime emits it through the dynamic SDF layer each frame.
class BrickTextCinematicLoader : public SceneLoaderCallback {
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

        float rootHalfExtent = 256.0f;
        float tile = 4.0f;
        float waterTile = 16.0f;
        if (const SceneDocument* document = sceneDocument()) {
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "rootHalfExtent", number) && number > 0.0)
                rootHalfExtent = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration, "tileSize",
                                    number) && number >= 0.25)
                tile = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration, "waterTileSize",
                                    number) && number >= 0.25)
                waterTile = static_cast<float>(number);
        }
        waterTile = std::max(waterTile, tile);

        const glm::vec3 rootMin(-rootHalfExtent);
        solid.setMin(rootMin);
        solid.setLength(2.0f * rootHalfExtent);
        solid.reset();

        Octree* water = octrees.size() > 1 ? octrees[1] : nullptr;
        Octree::OctreeNodeDataHandler waterUpdate = update;
        Octree::OctreeNodeDataHandler waterRemove = remove;
        if (water) {
            if (updateHandlers.size() > 1) waterUpdate = updateHandlers[1];
            if (deleteHandlers.size() > 1) waterRemove = deleteHandlers[1];
            water->setMin(rootMin);
            water->setLength(2.0f * rootHalfExtent);
            water->reset();
        }
        // Keep unused extra layers empty so no all-INFINITY roots enter the
        // raymarch table.
        for (size_t i = 2; i < octrees.size(); ++i) {
            Octree* extra = octrees[i];
            if (!extra) continue;
            extra->setMin(rootMin);
            extra->setLength(2.0f * rootHalfExtent);
            extra->reset();
            if (extra->root) {
                extra->root->setType(SpaceType::Empty);
                extra->root->setBrush(DISCARD_BRUSH_INDEX);
            }
        }

        const Simplifier simplifier(0.035f);
        const TriplanarMappingPainter painter(glm::vec2(0.02f));

        auto stampBox = [&](Octree& layer, const glm::vec3& center,
                            const glm::vec3& half, int base,
                            const char* label, float pitchDeg = 0.0f,
                            float yawDeg = 0.0f, float rollDeg = 0.0f,
                            bool waterLayer = false, float leaf = -1.0f,
                            Octree::OctreeNodeDataHandler* hUpdate = nullptr,
                            Octree::OctreeNodeDataHandler* hRemove = nullptr) {
            const float leafSize = leaf > 0.0f ? leaf : tile;
            Transformation model(half, center, yawDeg, pitchDeg, rollDeg);
            BoxDistanceFunction shape(model, leafSize);
            Octree::OctreeNodeDataHandler u = hUpdate ? *hUpdate : update;
            Octree::OctreeNodeDataHandler r = hRemove ? *hRemove : remove;
            const auto brushPainter = waterLayer
                ? std::unique_ptr<BrushPainter>(new NormalBrush(0, glm::vec3(0.5f)))
                : std::unique_ptr<BrushPainter>(new SimpleBrush(base));
            layer.apply(AddSignedDistanceOperation(), shape, *brushPainter,
                        painter, leafSize, simplifier, u, r);
            std::cout << "\tbrick-text scene: " << label << " (base " << base
                      << ")" << std::endl;
        };
        auto stampEllipsoid = [&](const glm::vec3& center,
                                  const glm::vec3& radii, int base,
                                  const char* label, float leaf = -1.0f) {
            const float leafSize = leaf > 0.0f ? leaf : tile;
            Transformation model(radii, center, 0.0f, 0.0f, 0.0f);
            SphereDistanceFunction shape(model, leafSize);
            solid.apply(AddSignedDistanceOperation(), shape, SimpleBrush(base),
                        painter, leafSize, simplifier, update, remove);
            std::cout << "\tbrick-text scene: " << label << " (base " << base
                      << ")" << std::endl;
        };
        auto stampCapsule = [&](const glm::vec3& a, const glm::vec3& b,
                                float radiusA, float radiusB, int base,
                                const char* label, float leafSize) {
            Transformation model(glm::vec3(1.0f), glm::vec3(0.0f), 0.0f, 0.0f,
                                 0.0f);
            TaperedCapsuleDistanceFunction shape(a, b, radiusA, radiusB, model,
                                                 0.0f);
            solid.apply(AddSignedDistanceOperation(), shape, SimpleBrush(base),
                        painter, leafSize, simplifier, update, remove);
            (void)label;
        };
        // Readable alpine conifers: a thick bark-trunk with exposed limbs and
        // five stacked, tapering needle tiers. Trunks/limbs use a finer leaf
        // (1.2 m) than the old 4 m leaf so the slim trunk geometry survives
        // simplification and is clearly visible below the crown. The crown
        // sits on the upper 55% of the tree instead of resting on the ground,
        // so the tree reads as a tree rather than a grass-covered boulder.
        auto stampTree = [&](float x, float z, float groundY, float height,
                             int seed, int canopyBase) {
            const float leanX = std::sin(static_cast<float>(seed) * 1.7f) *
                                height * 0.035f;
            const float leanZ = std::cos(static_cast<float>(seed) * 0.9f) *
                                height * 0.030f;
            const glm::vec3 root(x, groundY - 0.4f, z);
            const glm::vec3 top(x + leanX, groundY + height * 0.80f,
                                z + leanZ);
            constexpr int kBark = 31;  // Bark_Pine_003
            stampCapsule(root, top, height * 0.050f, height * 0.022f, kBark,
                         "tree trunk", std::min(tile, 1.2f));
            // Four exposed limbs spiral up the trunk, lifting the canopy
            // silhouette away from the trunk.
            for (int limb = 0; limb < 4; ++limb) {
                const float f = 0.42f + 0.105f * static_cast<float>(limb);
                const float ang = static_cast<float>(seed) * 1.37f +
                                  static_cast<float>(limb) * 1.62f;
                const glm::vec3 start = glm::mix(root, top, f);
                const float len = height * 0.23f *
                                  (1.0f - 0.10f * static_cast<float>(limb));
                const glm::vec3 end =
                    start + glm::vec3(std::cos(ang) * len, height * 0.055f,
                                      std::sin(ang) * len);
                stampCapsule(start, end, height * 0.018f, height * 0.006f,
                             kBark, "tree limb", std::min(tile, 1.0f));
            }
            // Layered conifer crown: wide lower tiers taper to a pointed top.
            constexpr int kTiers = 5;
            for (int tier = 0; tier < kTiers; ++tier) {
                const float f = static_cast<float>(tier) /
                                static_cast<float>(kTiers - 1);
                const float y = groundY + height * (0.46f + 0.52f * f);
                const float r = height * (0.205f - 0.155f * f);
                const float halfH = height * (0.070f - 0.045f * f);
                const glm::vec3 c(x + leanX * f, y, z + leanZ * f);
                stampEllipsoid(c, glm::vec3(r * 1.12f, halfH, r * 1.08f),
                               canopyBase, "canopy tier", std::min(tile, 1.6f));
                if (tier < kTiers - 1) {
                    const float ang = static_cast<float>(seed) * 0.77f +
                                      static_cast<float>(tier) * 2.1f;
                    const glm::vec3 off(std::cos(ang) * r * 0.48f,
                                        -halfH * 0.35f,
                                        std::sin(ang) * r * 0.48f);
                    stampEllipsoid(c + off,
                                   glm::vec3(r * 0.72f, halfH * 0.82f,
                                             r * 0.70f),
                                   canopyBase, "canopy lobe",
                                   std::min(tile, 1.6f));
                }
            }
        };

        const float kIslandTop = 5.5f;

        // Lake bed beneath the transparent water layer. Keep it off the root
        // boundary and coarse (16 m leaves): only the refracted bed depth is
        // visible and the flat top does not need fine cells.
        const float bedHalf = rootHalfExtent - 16.0f;
        stampBox(solid, glm::vec3(0.0f, -44.0f, 0.0f),
                 glm::vec3(bedHalf, 30.0f, bedHalf), 8, "lake bed", 0.0f, 0.0f,
                 0.0f, false, 16.0f);
        // Grassy island around the sign with a sand shoreline rim.
        stampBox(solid, glm::vec3(0.0f, 2.75f, -16.0f),
                 glm::vec3(70.0f, 2.75f, 24.0f), 3, "grass island");
        stampEllipsoid(glm::vec3(-67.0f, 0.8f, 2.0f),
                       glm::vec3(18.0f, 5.2f, 13.0f), 8, "sand spit west");
        stampEllipsoid(glm::vec3(66.0f, 0.6f, 0.0f),
                       glm::vec3(20.0f, 5.0f, 14.0f), 8, "sand spit east");
        stampEllipsoid(glm::vec3(0.0f, 0.2f, 10.5f),
                       glm::vec3(44.0f, 4.8f, 7.0f), 8, "sand beach front");

        // Stone plinth under the brick sign (top y = kPlinthTop = 6.1).
        stampBox(solid, glm::vec3(0.0f, 4.25f, -1.5f),
                 glm::vec3(30.0f, 0.95f, 4.4f), 7, "plinth base");
        stampBox(solid, glm::vec3(0.0f, 5.55f, -1.5f),
                 glm::vec3(28.0f, 0.55f, 3.5f), 14, "plinth slab");
        // A shallow foreground turf pad invites bladed grass into view.
        stampBox(solid, glm::vec3(-44.0f, kIslandTop - 0.15f, 1.5f),
                 glm::vec3(18.0f, 0.45f, 5.5f), 22, "west turf pad");
        stampBox(solid, glm::vec3(45.0f, kIslandTop - 0.15f, 1.0f),
                 glm::vec3(17.0f, 0.45f, 5.0f), 3, "east turf pad");

        // Shoreline boulders and wet pebbles.
        stampEllipsoid(glm::vec3(-56.0f, 2.6f, 7.0f),
                       glm::vec3(8.0f, 4.4f, 7.0f), 7, "shore boulder");
        stampEllipsoid(glm::vec3(57.0f, 2.2f, 5.0f),
                       glm::vec3(7.0f, 3.8f, 6.0f), 57, "shore block");
        stampEllipsoid(glm::vec3(-24.0f, 1.0f, 13.0f),
                       glm::vec3(4.5f, 2.6f, 4.0f), 14, "beach rock");
        stampEllipsoid(glm::vec3(28.0f, 0.8f, 14.0f),
                       glm::vec3(4.0f, 2.2f, 3.6f), 7, "beach rock");

        // Trees framing the sign on both sides of the island.
        stampTree(-37.0f, -14.0f, kIslandTop, 22.0f, 1, 3);
        stampTree(-52.0f, -26.0f, kIslandTop, 27.0f, 2, 3);
        stampTree(38.0f, -12.0f, kIslandTop, 23.0f, 3, 3);
        stampTree(54.0f, -24.0f, kIslandTop, 28.0f, 4, 3);
        stampTree(-24.0f, -33.0f, kIslandTop, 24.0f, 5, 3);
        stampTree(22.0f, -35.0f, kIslandTop, 22.0f, 6, 3);
        stampTree(-60.0f, -4.0f, 3.6f, 21.0f, 7, 3);
        stampTree(61.0f, -6.0f, 3.6f, 18.0f, 8, 3);
        // A few conifer-like trees on the lower mountain foothills.
        stampTree(-90.0f, -78.0f, 11.0f, 20.0f, 9, 3);
        stampTree(84.0f, -82.0f, 10.0f, 22.0f, 10, 3);

        // High alpine cumulus banks peeking above the mountain shoulders in
        // the upper frame corners (snow-albedo ellipsoid clusters; they take
        // the live sun/weather light so storms darken them and the lake
        // reflects them together with the peaks).
        auto stampCloud = [&](const glm::vec3& center, const glm::vec3& radii) {
            stampEllipsoid(center, radii, 9, "cloud bank", 6.0f);
        };
        stampCloud(glm::vec3(-168.0f, 84.0f, -182.0f),
                   glm::vec3(34.0f, 11.0f, 17.0f));
        stampCloud(glm::vec3(-134.0f, 88.0f, -186.0f),
                   glm::vec3(26.0f, 10.0f, 15.0f));
        stampCloud(glm::vec3(-192.0f, 78.0f, -176.0f),
                   glm::vec3(23.0f, 9.0f, 14.0f));
        stampCloud(glm::vec3(142.0f, 90.0f, -176.0f),
                   glm::vec3(30.0f, 11.0f, 15.0f));
        stampCloud(glm::vec3(175.0f, 80.0f, -170.0f),
                   glm::vec3(27.0f, 10.0f, 15.0f));
        stampCloud(glm::vec3(112.0f, 86.0f, -186.0f),
                   glm::vec3(24.0f, 9.0f, 14.0f));

        // Mountain range across the back of the lake: layered rock masses with
        // snow caps and softer green foothills.
        stampEllipsoid(glm::vec3(-108.0f, 24.0f, -155.0f),
                       glm::vec3(52.0f, 44.0f, 40.0f), 7, "west mountain", 8.0f);
        stampEllipsoid(glm::vec3(-108.0f, 54.0f, -155.0f),
                       glm::vec3(25.0f, 19.0f, 21.0f), 9, "west snow cap", 4.0f);
        stampEllipsoid(glm::vec3(-8.0f, 36.0f, -175.0f),
                       glm::vec3(66.0f, 58.0f, 46.0f), 7, "central mountain", 8.0f);
        stampEllipsoid(glm::vec3(-8.0f, 78.0f, -175.0f),
                       glm::vec3(32.0f, 25.0f, 24.0f), 9, "central snow cap", 4.0f);
        stampEllipsoid(glm::vec3(98.0f, 30.0f, -160.0f),
                       glm::vec3(55.0f, 49.0f, 42.0f), 7, "east mountain", 8.0f);
        stampEllipsoid(glm::vec3(98.0f, 64.0f, -160.0f),
                       glm::vec3(27.0f, 21.0f, 22.0f), 9, "east snow cap", 4.0f);
        stampEllipsoid(glm::vec3(-190.0f, 14.0f, -185.0f),
                       glm::vec3(60.0f, 34.0f, 38.0f), 57, "far west ridge", 8.0f);
        stampEllipsoid(glm::vec3(185.0f, 16.0f, -195.0f),
                       glm::vec3(64.0f, 38.0f, 40.0f), 7, "far east ridge", 8.0f);
        stampEllipsoid(glm::vec3(-58.0f, 9.0f, -100.0f),
                       glm::vec3(38.0f, 18.0f, 24.0f), 22, "west foothill", 8.0f);
        stampEllipsoid(glm::vec3(56.0f, 8.0f, -104.0f),
                       glm::vec3(34.0f, 16.0f, 22.0f), 3, "east foothill", 8.0f);
        stampBox(solid, glm::vec3(-150.0f, 10.0f, -135.0f),
                 glm::vec3(18.0f, 24.0f, 16.0f), 57, "west rock spire",
                 0.0f, 22.0f, 8.0f);
        stampBox(solid, glm::vec3(148.0f, 12.0f, -138.0f),
                 glm::vec3(20.0f, 27.0f, 17.0f), 7, "east rock spire",
                 0.0f, -18.0f, -7.0f);

        // Transparent water slab: top face exactly y=0, covering the lake and
        // reaching toward the camera so the sign and mountains mirror in it.
        if (water) {
            const float extent = rootHalfExtent - waterTile * 2.0f;
            const glm::vec3 center(0.0f, -50.0f, 0.0f);
            const glm::vec3 half(extent, 50.0f, extent);
            stampBox(*water, center, half, 0, "lake water", 0.0f, 0.0f, 0.0f,
                     true, waterTile, &waterUpdate, &waterRemove);
        }
    }

    SceneCameraPose cameraPose() const override {
        SceneCameraPose pose = makeSceneCameraPose(
            glm::vec3(5.0f, 9.2f, 58.0f), 4.9f, -1.6f, 0.0f);
        pose.farPlane = 2000.0f;
        return pose;
    }
};
