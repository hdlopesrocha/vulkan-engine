#pragma once

#include <iostream>

#include "SceneLoaderCallback.hpp"
#include "../space/Octree.hpp"

#include "../painters/brush/SimpleBrush.hpp"
#include "../painters/textureCoordinates/TriplanarMappingPainter.hpp"

#include "../sdf/primitives/BoxDistanceFunction.hpp"
#include "../sdf/primitives/CapsuleDistanceFunction.hpp"
#include "../sdf/primitives/CylinderDistanceFunction.hpp"
#include "../sdf/primitives/RobeDistanceFunction.hpp"
#include "../sdf/primitives/SphereDistanceFunction.hpp"
#include "../sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "../sdf/primitives/TaperedCylinderDistanceFunction.hpp"
#include "../sdf/primitives/TorusDistanceFunction.hpp"
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/operations/DeleteSignedDistanceOperation.hpp"

// Lisbon's Christ the King monument (Cristo Rei), modelled entirely from SDF
// primitives in metres.
//
// The 82 m pedestal is a rectangular tower with a rounded arch passage, corner
// pilasters, cornices and a cross relief. The 27 m figure stands on a separate
// plinth: the new RobeDistanceFunction provides the fluted, elliptical robe,
// while tapered capsules form the outstretched arms and fingers, and ellipsoids
// carry the head, hair, beard, face and hands. A circular stone plaza and three
// stepped terraces put the monument at a believable scale and give the camera
// a foreground.
//
// The scene is deliberately local: the plaza is the only ground, so the
// monument is framed against the engine sky rather than the full Lisbon city
// scene. Everything is finite, so the octree grows its root around the model.
class ChristRedeemerSceneLoader : public SceneLoaderCallback {
public:
    static constexpr float kRootHalfExtent = 512.0f;
    static constexpr float kPlazaRadius = 220.0f;
    static constexpr float kTowerBase = 4.5f;
    static constexpr float kTowerTop = 82.0f;
    static constexpr float kStatueBase = 85.0f;

    void loadScene(
        std::vector<Octree *> &octrees,
        std::vector<Octree::OctreeNodeDataHandler> &updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler> &deleteHandlers
    ) override {
        if (octrees.empty() || !octrees[0]) return;

        Octree &opaqueLayer = *octrees[0];
        Octree::OctreeNodeDataHandler updateHandler;
        Octree::OctreeNodeDataHandler deleteHandler;
        if (!updateHandlers.empty()) updateHandler = updateHandlers[0];
        if (!deleteHandlers.empty()) deleteHandler = deleteHandlers[0];

        // The SDF raymarch starts every ray from the layer root. Rebase it
        // around the plaza before stamping so the camera and the whole monument
        // are inside the root lattice.
        opaqueLayer.setMin(glm::vec3(-kRootHalfExtent));
        opaqueLayer.setLength(2.0f * kRootHalfExtent);
        opaqueLayer.reset();

        Simplifier simplifier(0.05f);
        SimpleBrush plazaBrush(14, glm::vec3(0.0f, 0.18f, 0.46f));
        SimpleBrush pedestalBrush(0, glm::vec3(0.0f, 0.05f, 0.58f));
        SimpleBrush statueBrush(14, glm::vec3(0.0f, 0.08f, 0.70f));
        TriplanarMappingPainter plazaPainter(glm::vec2(0.02f));
        TriplanarMappingPainter pedestalPainter(glm::vec2(0.06f));
        TriplanarMappingPainter statuePainter(glm::vec2(0.20f));

        auto add = [&](const SignedDistanceFunction &function,
                       const BrushPainter &brush,
                       const TextureCoordPainter &painter, float tile) {
            opaqueLayer.apply(AddSignedDistanceOperation(), function, brush,
                              painter, tile, simplifier, updateHandler,
                              deleteHandler);
        };
        auto cut = [&](const SignedDistanceFunction &function, float tile) {
            opaqueLayer.apply(DeleteSignedDistanceOperation(), function,
                              pedestalBrush, pedestalPainter, tile, simplifier,
                              updateHandler, deleteHandler);
        };

        std::cout << "\tChristRedeemer.loadScene: plaza and terraces" << std::endl;

        // Circular stone plaza, 2 m thick, top at y = 0.
        {
            const Transformation model(
                glm::vec3(2.0f * kPlazaRadius, 1.0f, 2.0f * kPlazaRadius),
                glm::vec3(0.0f, -1.0f, 0.0f), 0.0f, 0.0f, 0.0f);
            CylinderDistanceFunction plaza(model, 2.0f);
            add(plaza, plazaBrush, plazaPainter, 2.0f);
        }

        // Three circular terraces lead up to the tower. Each cylinder's local
        // half height is its model Y scale.
        {
            struct Step {
                float radius;
                float bottom;
                float top;
            };
            const Step steps[] = {
                {32.0f, 0.0f, 1.5f},
                {27.0f, 1.5f, 3.0f},
                {23.0f, 3.0f, 4.5f},
            };
            for (const Step &step : steps) {
                const float halfHeight = 0.5f * (step.top - step.bottom);
                const Transformation model(
                    glm::vec3(2.0f * step.radius, halfHeight, 2.0f * step.radius),
                    glm::vec3(0.0f, 0.5f * (step.top + step.bottom), 0.0f),
                    0.0f, 0.0f, 0.0f);
                CylinderDistanceFunction terrace(model, 0.8f);
                add(terrace, pedestalBrush, pedestalPainter, 0.8f);
            }
        }

        std::cout << "\tChristRedeemer.loadScene: pedestal and arch" << std::endl;

        const float towerHeight = kTowerTop - kTowerBase;
        const float towerCenterY = 0.5f * (kTowerBase + kTowerTop);

        // Tower body and base band.
        {
            const Transformation towerModel(
                glm::vec3(9.0f, 0.5f * towerHeight, 7.0f),
                glm::vec3(0.0f, towerCenterY, 0.0f), 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction tower(towerModel, 0.6f);
            add(tower, pedestalBrush, pedestalPainter, 0.6f);

            const Transformation bandModel(
                glm::vec3(10.0f, 1.0f, 8.0f),
                glm::vec3(0.0f, 5.5f, 0.0f), 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction band(bandModel, 0.6f);
            add(band, pedestalBrush, pedestalPainter, 0.6f);
        }

        // Corner pilasters and the two side ribs, slightly proud of the tower.
        {
            const float pilasterCenterY = 43.0f;
            const float pilasterHalfY = 35.0f;
            for (float x : {-7.8f, 7.8f}) {
                for (float z : {-6.8f, 6.8f}) {
                    const Transformation model(
                        glm::vec3(0.6f, pilasterHalfY, 0.6f),
                        glm::vec3(x, pilasterCenterY, z), 0.0f, 0.0f, 0.0f);
                    BoxDistanceFunction pilaster(model, 0.5f);
                    add(pilaster, pedestalBrush, pedestalPainter, 0.5f);
                }
            }
            for (float x : {-8.8f, 8.8f}) {
                const Transformation model(
                    glm::vec3(0.6f, pilasterHalfY, 0.6f),
                    glm::vec3(x, pilasterCenterY, 0.0f), 0.0f, 0.0f, 0.0f);
                BoxDistanceFunction rib(model, 0.5f);
                add(rib, pedestalBrush, pedestalPainter, 0.5f);
            }
        }

        // Rounded arch passage: a rectangular void with a semicircular crown.
        // Both cutters extend past the tower depth so the opening is a tunnel.
        {
            const Transformation openingModel(
                glm::vec3(4.2f, 16.75f, 7.5f),
                glm::vec3(0.0f, 21.25f, 0.0f), 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction opening(openingModel, 0.6f);
            cut(opening, 0.6f);

            // Cylinder's local Y axis becomes world +Z with a 90-degree pitch.
            const Transformation crownModel(
                glm::vec3(9.0f, 8.0f, 9.0f),
                glm::vec3(0.0f, 38.0f, 0.0f), 0.0f, 90.0f, 0.0f);
            CylinderDistanceFunction crown(crownModel, 0.6f);
            cut(crown, 0.6f);
        }

        // Cornice, top platform, statue plinth and a shallow cross relief on
        // the river-facing facade.
        {
            const Transformation corniceModel(
                glm::vec3(10.5f, 1.0f, 8.5f),
                glm::vec3(0.0f, 81.0f, 0.0f), 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction cornice(corniceModel, 0.5f);
            add(cornice, pedestalBrush, pedestalPainter, 0.5f);

            const Transformation platformModel(
                glm::vec3(11.0f, 1.0f, 9.0f),
                glm::vec3(0.0f, 83.0f, 0.0f), 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction platform(platformModel, 0.5f);
            add(platform, pedestalBrush, pedestalPainter, 0.5f);

            const Transformation plinthModel(
                glm::vec3(6.0f, 0.5f, 6.0f),
                glm::vec3(0.0f, 84.5f, 0.0f), 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction plinth(plinthModel, 0.4f);
            add(plinth, pedestalBrush, pedestalPainter, 0.4f);

            const Transformation crossVertical(
                glm::vec3(0.45f, 7.0f, 0.35f),
                glm::vec3(0.0f, 68.0f, 7.15f), 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction vertical(crossVertical, 0.4f);
            add(vertical, pedestalBrush, pedestalPainter, 0.4f);

            const Transformation crossHorizontal(
                glm::vec3(3.5f, 0.45f, 0.35f),
                glm::vec3(0.0f, 73.0f, 7.15f), 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction horizontal(crossHorizontal, 0.4f);
            add(horizontal, pedestalBrush, pedestalPainter, 0.4f);
        }

        std::cout << "\tChristRedeemer.loadScene: statue" << std::endl;

        const auto addSphere = [&](const glm::vec3 &center, const glm::vec3 &radii,
                                   float tile) {
            const Transformation model(radii, center, 0.0f, 0.0f, 0.0f);
            SphereDistanceFunction sphere(model, tile);
            add(sphere, statueBrush, statuePainter, tile);
        };
        const auto addCapsule = [&](const glm::vec3 &a, const glm::vec3 &b,
                                    float radius, float tile) {
            CapsuleDistanceFunction capsule(a, b, radius, Transformation(), tile);
            add(capsule, statueBrush, statuePainter, tile);
        };
        const auto addTaperedCapsule = [&](const glm::vec3 &a, const glm::vec3 &b,
                                           float r1, float r2, float tile) {
            TaperedCapsuleDistanceFunction capsule(
                a, b, r1, r2, Transformation(), tile);
            add(capsule, statueBrush, statuePainter, tile);
        };
        const auto addTaperedCylinder = [&](float r1, float r2,
                                            const Transformation &model,
                                            float tile) {
            TaperedCylinderDistanceFunction cylinder(r1, r2, model, tile);
            add(cylinder, statueBrush, statuePainter, tile);
        };

        // Feet and the flared robe. The robe model's Y scale is its world
        // height; its Z scale makes the cross-section elliptical.
        addSphere(glm::vec3(-1.1f, kStatueBase + 0.55f, 0.8f),
                  glm::vec3(0.85f, 0.45f, 1.5f), 0.2f);
        addSphere(glm::vec3(1.1f, kStatueBase + 0.55f, 0.8f),
                  glm::vec3(0.85f, 0.45f, 1.5f), 0.2f);

        {
            const Transformation hemModel(
                glm::vec3(7.2f, 0.25f, 5.8f),
                glm::vec3(0.0f, kStatueBase + 0.25f, 0.0f), 0.0f, 0.0f, 0.0f);
            CylinderDistanceFunction hem(hemModel, 0.2f);
            add(hem, statueBrush, statuePainter, 0.2f);

            const Transformation robeModel(
                glm::vec3(1.0f, 19.5f, 0.80f),
                glm::vec3(0.0f, kStatueBase + 9.75f, 0.0f), 0.0f, 0.0f, 0.0f);
            RobeDistanceFunction robe(3.4f, 2.5f, 1.8f, 0.55f, 0.06f, 12, 1.2f,
                                      robeModel, 0.25f);
            add(robe, statueBrush, statuePainter, 0.25f);
        }

        // Chest, shoulder mantle, neck and head.
        addSphere(glm::vec3(0.0f, kStatueBase + 20.3f, 0.0f),
                  glm::vec3(2.8f, 2.0f, 2.1f), 0.22f);
        addSphere(glm::vec3(0.0f, kStatueBase + 21.1f, -0.45f),
                  glm::vec3(3.6f, 1.1f, 2.2f), 0.22f);
        addCapsule(glm::vec3(0.0f, kStatueBase + 21.7f, 0.0f),
                   glm::vec3(0.0f, kStatueBase + 22.9f, 0.0f), 0.75f, 0.15f);

        addSphere(glm::vec3(0.0f, kStatueBase + 24.4f, 0.0f),
                  glm::vec3(1.35f, 1.95f, 1.5f), 0.12f);
        addSphere(glm::vec3(0.0f, kStatueBase + 25.0f, -0.35f),
                  glm::vec3(1.45f, 1.55f, 1.5f), 0.12f);
        addSphere(glm::vec3(0.0f, kStatueBase + 23.0f, 0.75f),
                  glm::vec3(1.05f, 1.1f, 0.95f), 0.12f);
        addSphere(glm::vec3(0.0f, kStatueBase + 24.2f, 1.50f),
                  glm::vec3(0.28f, 0.7f, 0.35f), 0.1f);
        addCapsule(glm::vec3(-0.8f, kStatueBase + 24.85f, 1.32f),
                   glm::vec3(0.8f, kStatueBase + 24.85f, 1.32f), 0.12f, 0.1f);
        for (float x : {-1.3f, 1.3f}) {
            addSphere(glm::vec3(x, kStatueBase + 24.2f, 0.0f),
                      glm::vec3(0.25f, 0.55f, 0.35f), 0.1f);
        }

        // Outstretched arms, open palms and individual fingers.
        for (float side : {-1.0f, 1.0f}) {
            const glm::vec3 shoulder(side * 2.6f, kStatueBase + 21.6f, 0.0f);
            const glm::vec3 elbow(side * 7.2f, kStatueBase + 21.5f, 0.10f);
            const glm::vec3 wrist(side * 12.0f, kStatueBase + 21.4f, 0.15f);
            addSphere(shoulder, glm::vec3(1.1f, 1.0f, 1.1f), 0.2f);
            addTaperedCapsule(shoulder, elbow, 0.95f, 0.70f, 0.2f);
            addTaperedCapsule(elbow, wrist, 0.70f, 0.50f, 0.2f);
            addSphere(glm::vec3(side * 12.7f, kStatueBase + 21.4f, 0.2f),
                      glm::vec3(0.85f, 0.30f, 1.15f), 0.15f);

            const float fingerZ[4] = {-0.55f, -0.18f, 0.18f, 0.55f};
            for (float z : fingerZ) {
                addTaperedCapsule(
                    glm::vec3(side * 13.0f, kStatueBase + 21.4f, 0.2f + z),
                    glm::vec3(side * 14.1f, kStatueBase + 21.35f, 0.2f + 1.15f * z),
                    0.13f, 0.09f, 0.1f);
            }
            addTaperedCapsule(
                glm::vec3(side * 12.55f, kStatueBase + 21.4f, 0.95f),
                glm::vec3(side * 13.3f, kStatueBase + 21.3f, 1.25f),
                0.16f, 0.10f, 0.1f);
        }

        // Belt and collar.
        {
            const Transformation beltModel(
                glm::vec3(1.0f, 0.45f, 0.80f),
                glm::vec3(0.0f, kStatueBase + 13.0f, 0.0f), 0.0f, 0.0f, 0.0f);
            addTaperedCylinder(2.55f, 2.55f, beltModel, 0.15f);

            const Transformation collarModel(
                glm::vec3(1.0f, 1.0f, 0.80f),
                glm::vec3(0.0f, kStatueBase + 22.65f, 0.0f), 0.0f, 0.0f, 0.0f);
            TorusDistanceFunction collar(glm::vec2(1.05f, 0.22f), collarModel, 0.15f);
            add(collar, statueBrush, statuePainter, 0.15f);
        }

        // Shallow eye sockets carve the face after all head volumes are unioned.
        for (float x : {-0.55f, 0.55f}) {
            const Transformation socketModel(
                glm::vec3(0.28f, 0.18f, 0.25f),
                glm::vec3(x, kStatueBase + 24.6f, 1.42f), 0.0f, 0.0f, 0.0f);
            SphereDistanceFunction socket(socketModel, 0.1f);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), socket, statueBrush,
                              statuePainter, 0.1f, simplifier, updateHandler,
                              deleteHandler);
        }

        std::cout << "\tChristRedeemer.loadScene: statue top "
                  << kStatueBase + 27.0f << " m" << std::endl;
    }

    SceneCameraPose cameraPose() const override {
        // Low plaza-level hero view looking up at the figure. The 1.5 km far
        // plane keeps the whole 112 m monument plus sky in frame.
        SceneCameraPose pose = makeSceneCameraPose(
            glm::vec3(0.0f, 70.0f, 130.0f), 0.0f, -6.0f, 0.0f);
        pose.farPlane = 1500.0f;
        return pose;
    }
};
