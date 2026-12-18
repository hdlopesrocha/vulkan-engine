#include "src/world/landmarks/statues/CristoReiModel.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/ConvexPolyhedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RobeDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"

namespace {

using Handler = Octree::OctreeNodeDataHandler;

constexpr float kPlazaRadius = 58.0f;
constexpr float kPlateauRadius = 78.0f;
constexpr float kStatueFeetY = 82.0f;

SimpleBrush concreteBrush(glm::vec3 hsv) {
    return SimpleBrush(kSceneLayerConcreteBlocks013, hsv);
}

// Four-sided frustum with `topRatio` between the top and bottom square.
treeimpostor::Solid boxSolid(const glm::vec3& center, const glm::vec3& half,
                             const glm::vec3& color) {
    treeimpostor::Solid solid;
    solid.shape = treeimpostor::Solid::Shape::Box;
    solid.center = center;
    solid.halfExtents = half;
    solid.color = color;
    return solid;
}

treeimpostor::Solid capsuleSolid(const glm::vec3& a, const glm::vec3& b,
                                 float r1, float r2,
                                 const glm::vec3& color) {
    treeimpostor::Solid solid;
    solid.shape = treeimpostor::Solid::Shape::Capsule;
    solid.a = a;
    solid.b = b;
    solid.r1 = r1;
    solid.r2 = r2;
    solid.color = color;
    return solid;
}

treeimpostor::Solid ellipsoidSolid(const glm::vec3& center,
                                   const glm::vec3& radii,
                                   const glm::vec3& color) {
    treeimpostor::Solid solid;
    solid.shape = treeimpostor::Solid::Shape::Ellipsoid;
    solid.center = center;
    solid.halfExtents = radii;
    solid.color = color;
    return solid;
}

}  // namespace

void CristoReiModel::stamp(Octree& octree,
                           Octree::OctreeNodeDataHandler& updateHandler,
                           Octree::OctreeNodeDataHandler& deleteHandler,
                           const glm::vec3& base) {
    const Simplifier simplifier(0.05f);
    const glm::vec3 ground(base.x, base.y, base.z);

    auto apply = [&](const SignedDistanceFunction& function,
                     const BrushPainter& brush,
                     const TextureCoordPainter& painter, float tile) {
        octree.apply(AddSignedDistanceOperation(), function, brush, painter,
                     tile, simplifier, updateHandler, deleteHandler);
    };
    auto cut = [&](const SignedDistanceFunction& function, float tile) {
        octree.apply(DeleteSignedDistanceOperation(), function,
                     concreteBrush(glm::vec3(0.07f, 0.08f, 0.60f)),
                     TriplanarMappingPainter(glm::vec2(0.5f)), tile,
                     simplifier, updateHandler, deleteHandler);
    };

    const SimpleBrush rock(7, glm::vec3(0.08f, 0.24f, 0.48f));
    const SimpleBrush plazaStone(kSceneLayerStoneFloor002,
                                 glm::vec3(0.02f, 0.05f, 0.78f));
    const SimpleBrush pedestal = concreteBrush(glm::vec3(0.08f, 0.08f, 0.74f));
    const SimpleBrush chapel = concreteBrush(glm::vec3(0.09f, 0.45f, 0.68f));
    const SimpleBrush statue = concreteBrush(glm::vec3(0.07f, 0.12f, 0.52f));
    const SimpleBrush blueTile(kSceneLayerStoneFloor002,
                               glm::vec3(0.58f, 0.55f, 0.62f));
    const SimpleBrush bronze(kSceneLayerMetalPattern008,
                             glm::vec3(0.06f, 0.55f, 0.35f));
    const SimpleBrush portalStone(kSceneLayerStoneFloor002,
                                  glm::vec3(0.08f, 0.05f, 0.86f));

    const TriplanarMappingPainter roughPainter(glm::vec2(0.25f));
    const TriplanarMappingPainter wallPainter(glm::vec2(0.35f));
    const TriplanarMappingPainter statuePainter(glm::vec2(0.55f));
    const TriplanarMappingPainter smallPainter(glm::vec2(0.9f));

    std::cout << "\tCristoReiModel: plateau, terraces and plaza" << std::endl;

    // The documented site is 113 m above the Tagus; the 25 m DEM cell is a few
    // metres lower, so a plateau blends the sanctuary into the cliff.
    {
        const Transformation model(glm::vec3(2.0f * kPlateauRadius, 12.0f,
                                            2.0f * kPlateauRadius),
                                   ground + glm::vec3(0.0f, -12.0f, 0.0f),
                                   0.0f, 0.0f, 0.0f);
        CylinderDistanceFunction plateau(model, 3.0f);
        apply(plateau, rock, roughPainter, 6.0f);

        const Transformation lower(glm::vec3(2.0f * (kPlateauRadius + 22.0f),
                                             5.0f,
                                             2.0f * (kPlateauRadius + 22.0f)),
                                   ground + glm::vec3(0.0f, -21.0f, 0.0f),
                                   0.0f, 0.0f, 0.0f);
        CylinderDistanceFunction skirt(lower, 3.0f);
        apply(skirt, rock, roughPainter, 6.0f);
    }
    for (int step = 0; step < 3; ++step) {
        const float radius = kPlazaRadius - 7.0f * static_cast<float>(step);
        const float top = ground.y - 0.7f * static_cast<float>(step);
        const Transformation model(glm::vec3(2.0f * radius, 0.8f,
                                            2.0f * radius),
                                   glm::vec3(ground.x, top - 0.8f, ground.z),
                                   0.0f, 0.0f, 0.0f);
        CylinderDistanceFunction terrace(model, 2.0f);
        apply(terrace, plazaStone, wallPainter, 4.0f);
    }
    {
        const Transformation paving(glm::vec3(2.0f * kPlazaRadius, 0.35f,
                                              2.0f * kPlazaRadius),
                                    ground + glm::vec3(0.0f, -0.35f, 0.0f),
                                    0.0f, 0.0f, 0.0f);
        CylinderDistanceFunction plaza(paving, 2.0f);
        apply(plaza, plazaStone, wallPainter, 3.0f);
    }

    std::cout << "\tCristoReiModel: four piers and arch crowns" << std::endl;

    // Four hollow corner piers, 8 m square at the base tapering to ~6.5 m.
    // Their inner faces leave the documented ~9 m cross-shaped slot.
    const ConvexPolyhedronMesh pierMesh = [] {
        const float top = 6.5f / 8.0f;
        ConvexPolyhedronMesh mesh;
        mesh.vertices = {
            {-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f},
            {0.5f, -0.5f, 0.5f},   {-0.5f, -0.5f, 0.5f},
            {-0.5f * top, 0.5f, -0.5f * top}, {0.5f * top, 0.5f, -0.5f * top},
            {0.5f * top, 0.5f, 0.5f * top},   {-0.5f * top, 0.5f, 0.5f * top},
        };
        mesh.faces = ConvexPolyhedronDistanceFunction::hullFaces(mesh.vertices);
        return mesh;
    }();

    for (float sx : {-1.0f, 1.0f}) {
        for (float sz : {-1.0f, 1.0f}) {
            const glm::vec3 center(ground.x + sx * 8.5f,
                                   ground.y + 37.5f,
                                   ground.z + sz * 8.5f);
            const Transformation model(glm::vec3(8.0f, 75.0f, 8.0f), center,
                                       0.0f, 0.0f, 0.0f);
            ConvexPolyhedronDistanceFunction pier(model, 1.1f, pierMesh);
            apply(pier, pedestal, wallPainter, 1.2f);
        }
    }

    // The arch-head band (70.5..75 m) is hollowed by two perpendicular
    // cylinders, producing the four semicircular arches. The piece is then
    // capped by the solid attic and the terrace slab.
    {
        const Transformation band(glm::vec3(10.25f, 2.25f, 10.25f),
                                  ground + glm::vec3(0.0f, 72.75f, 0.0f),
                                  0.0f, 0.0f, 0.0f);
        BoxDistanceFunction bandBox(band, 1.0f);
        apply(bandBox, pedestal, wallPainter, 1.2f);

        const Transformation nsCrown(glm::vec3(9.0f, 16.0f, 9.0f),
                                     ground + glm::vec3(0.0f, 70.5f, 0.0f),
                                     0.0f, 90.0f, 0.0f);
        CylinderDistanceFunction nsArch(nsCrown, 0.8f);
        cut(nsArch, 0.8f);

        const Transformation ewCrown(glm::vec3(9.0f, 16.0f, 9.0f),
                                     ground + glm::vec3(0.0f, 70.5f, 0.0f),
                                     0.0f, 0.0f, 90.0f);
        CylinderDistanceFunction ewArch(ewCrown, 0.8f);
        cut(ewArch, 0.8f);

        const Transformation attic(glm::vec3(10.25f, 2.15f, 10.25f),
                                   ground + glm::vec3(0.0f, 77.15f, 0.0f),
                                   0.0f, 0.0f, 0.0f);
        BoxDistanceFunction atticBox(attic, 0.8f);
        apply(atticBox, pedestal, wallPainter, 1.2f);
    }

    std::cout << "\tCristoReiModel: chapel, terrace and statue platform"
              << std::endl;

    // Recessed Greek-cross chapel in the lower fifth of the pedestal.
    {
        const Transformation chapelBox(glm::vec3(9.0f, 8.2f, 9.0f),
                                       ground + glm::vec3(0.0f, 8.2f, 0.0f),
                                       0.0f, 0.0f, 0.0f);
        BoxDistanceFunction chapelBody(chapelBox, 1.0f);
        apply(chapelBody, chapel, wallPainter, 1.5f);

        // North ceremonial portal and the simpler south entrance.
        for (float side : {-1.0f, 1.0f}) {
            const Transformation door(glm::vec3(3.2f, 4.2f, 1.2f),
                                      ground + glm::vec3(0.0f, 4.2f,
                                                         side * 9.1f),
                                      0.0f, 0.0f, 0.0f);
            BoxDistanceFunction doorBody(door, 0.8f);
            apply(doorBody, bronze, smallPainter, 1.0f);

            const Transformation frame(glm::vec3(4.4f, 5.2f, 1.0f),
                                       ground + glm::vec3(0.0f, 5.2f,
                                                          side * 9.2f),
                                       0.0f, 0.0f, 0.0f);
            BoxDistanceFunction frameBody(frame, 0.6f);
            apply(frameBody, portalStone, smallPainter, 0.8f);
        }
    }

    // Walkable terrace at 79.3 m, blue-tiled parapet, and the raised 8 x 8 m
    // statue platform that puts the feet at 82 m.
    {
        const Transformation slab(glm::vec3(10.25f, 0.35f, 10.25f),
                                  ground + glm::vec3(0.0f, 79.65f, 0.0f),
                                  0.0f, 0.0f, 0.0f);
        BoxDistanceFunction terraceSlab(slab, 0.7f);
        apply(terraceSlab, pedestal, wallPainter, 1.0f);

        for (float sx : {-1.0f, 1.0f}) {
            for (float sz : {-1.0f, 1.0f}) {
                (void)sz;
                const Transformation railX(glm::vec3(10.25f, 0.6f, 0.18f),
                                           ground + glm::vec3(
                                               0.0f, 80.4f, sx * 10.05f),
                                           0.0f, 0.0f, 0.0f);
                BoxDistanceFunction rail(railX, 0.4f);
                apply(rail, blueTile, smallPainter, 0.8f);

                const Transformation railZ(glm::vec3(0.18f, 0.6f, 10.25f),
                                           ground + glm::vec3(
                                               sx * 10.05f, 80.4f, 0.0f),
                                           0.0f, 0.0f, 0.0f);
                BoxDistanceFunction railZBody(railZ, 0.4f);
                apply(railZBody, blueTile, smallPainter, 0.8f);
            }
        }

        const Transformation platform(glm::vec3(4.0f, 1.35f, 4.0f),
                                      ground + glm::vec3(0.0f, 80.65f, 0.0f),
                                      0.0f, 0.0f, 0.0f);
        BoxDistanceFunction platformBody(platform, 0.8f);
        apply(platformBody, blueTile, wallPainter, 0.9f);

        for (float side : {-1.0f, 1.0f}) {
            const Transformation stairs(glm::vec3(1.2f, 0.6f, 1.4f),
                                        ground + glm::vec3(side * 5.2f, 79.9f,
                                                           0.0f),
                                        0.0f, 0.0f, 0.0f);
            BoxDistanceFunction step(stairs, 0.5f);
            apply(step, blueTile, smallPainter, 0.8f);
        }
    }

    std::cout << "\tCristoReiModel: 28 m Christ figure" << std::endl;

    const glm::vec3 feet = ground + glm::vec3(0.0f, kStatueFeetY, 0.0f);

    auto addSphere = [&](const glm::vec3& center, const glm::vec3& radii,
                         const BrushPainter& brush,
                         const TextureCoordPainter& painter, float tile) {
        const Transformation model(radii, center, 0.0f, 0.0f, 0.0f);
        SphereDistanceFunction sphere(model, tile);
        apply(sphere, brush, painter, tile);
    };
    auto addCapsule = [&](const glm::vec3& a, const glm::vec3& b,
                          float r1, float r2, const BrushPainter& brush,
                          const TextureCoordPainter& painter, float tile) {
        const Transformation model;
        CapsuleDistanceFunction capsule(a, b, 0.5f * (r1 + r2), model, tile);
        apply(capsule, brush, painter, tile);
    };
    auto addTapered = [&](const glm::vec3& a, const glm::vec3& b,
                          float r1, float r2, const BrushPainter& brush,
                          const TextureCoordPainter& painter, float tile) {
        const Transformation model;
        TaperedCapsuleDistanceFunction capsule(a, b, r1, r2, model, tile);
        apply(capsule, brush, painter, tile);
    };

    // Low flared plinth; the feet are hidden by the hem in the real statue.
    {
        const Transformation plinth(glm::vec3(5.6f, 0.5f, 5.6f),
                                    feet + glm::vec3(0.0f, 0.5f, 0.0f),
                                    0.0f, 0.0f, 0.0f);
        CylinderDistanceFunction plinthBase(plinth, 0.5f);
        apply(plinthBase, blueTile, wallPainter, 0.9f);
    }

    // Fluted tunic: 18 m tall, narrow at the waist, flaring at the hem.
    {
        const Transformation robeModel(glm::vec3(4.3f, 18.0f, 3.4f),
                                       feet + glm::vec3(0.0f, 10.0f, 0.0f),
                                       0.0f, 0.0f, 0.0f);
        RobeDistanceFunction robe(0.98f, 0.72f, 0.80f, 0.58f, 0.085f, 14,
                                  0.55f, robeModel, 0.8f);
        apply(robe, statue, statuePainter, 1.0f);
    }

    // Chest and shoulders; the Sacred Heart projects from the chest.
    addSphere(feet + glm::vec3(0.0f, 19.2f, 0.0f),
              glm::vec3(4.2f, 2.6f, 2.9f), statue, statuePainter, 1.0f);
    addSphere(feet + glm::vec3(0.0f, 20.8f, 0.0f),
              glm::vec3(5.0f, 1.7f, 2.8f), statue, statuePainter, 1.0f);
    addCapsule(feet + glm::vec3(0.0f, 20.6f, 0.0f),
               feet + glm::vec3(0.0f, 22.2f, 0.0f), 1.7f, 1.5f,
               statue, statuePainter, 0.9f);

    // Head, hair, beard and face. The head is deliberately large (4.05 m) and
    // faces -Z (north, toward Lisbon).
    addSphere(feet + glm::vec3(0.0f, 24.2f, -0.15f),
              glm::vec3(1.95f, 2.6f, 2.10f), statue, statuePainter, 0.8f);
    addSphere(feet + glm::vec3(0.0f, 24.7f, 0.65f),
              glm::vec3(2.20f, 2.45f, 2.00f), statue, statuePainter, 0.8f);
    addSphere(feet + glm::vec3(0.0f, 23.1f, -1.35f),
              glm::vec3(1.25f, 1.55f, 1.05f), statue, statuePainter, 0.7f);
    addCapsule(feet + glm::vec3(0.0f, 24.5f, -2.05f),
               feet + glm::vec3(0.0f, 23.8f, -2.45f), 0.32f, 0.26f,
               statue, statuePainter, 0.6f);
    for (float side : {-1.0f, 1.0f}) {
        addSphere(feet + glm::vec3(side * 1.55f, 23.6f, -0.6f),
                  glm::vec3(0.55f, 1.1f, 0.75f), statue, statuePainter, 0.7f);
        addSphere(feet + glm::vec3(side * 0.72f, 24.9f, -1.95f),
                  glm::vec3(0.30f, 0.20f, 0.16f), statue, statuePainter, 0.5f);
    }

    // Arms: shoulder → elbow → wrist, then open hands with separated fingers.
    for (float side : {-1.0f, 1.0f}) {
        const glm::vec3 shoulder = feet + glm::vec3(side * 4.2f, 20.8f, 0.0f);
        const glm::vec3 elbow = feet + glm::vec3(side * 8.5f, 21.0f, -0.15f);
        const glm::vec3 wrist = feet + glm::vec3(side * 12.8f, 21.2f, -0.35f);
        addTapered(shoulder, elbow, 2.15f, 1.55f, statue, statuePainter, 1.0f);
        addTapered(elbow, wrist, 1.25f, 0.85f, statue, statuePainter, 0.9f);

        // Heavy sleeve folds hanging below the arm.
        for (int fold = 0; fold < 2; ++fold) {
            const float t = 0.25f + 0.35f * static_cast<float>(fold);
            const glm::vec3 top = glm::mix(shoulder, elbow, t);
            addCapsule(top, top + glm::vec3(0.0f, -4.2f - fold, 0.35f),
                       0.85f, 0.45f, statue, statuePainter, 0.9f);
        }

        // Palm and five fingers; fingertips reach x = +/-14 m.
        addSphere(wrist + glm::vec3(side * 0.65f, 0.0f, 0.0f),
                  glm::vec3(1.05f, 0.55f, 1.35f), statue, statuePainter, 0.8f);
        for (int finger = 0; finger < 5; ++finger) {
            const float z = -1.0f + 0.5f * static_cast<float>(finger);
            const float length = 1.15f - 0.07f * std::abs(finger - 2);
            const glm::vec3 start =
                wrist + glm::vec3(side * 1.05f, 0.05f, z * 0.7f);
            const glm::vec3 end =
                start + glm::vec3(side * length, -0.15f, z * 0.22f);
            addTapered(start, end, 0.17f, 0.12f, statue, statuePainter, 0.55f);
        }
        const glm::vec3 thumbStart =
            wrist + glm::vec3(side * 0.55f, -0.2f, -1.0f);
        addTapered(thumbStart,
                   thumbStart + glm::vec3(side * 0.55f, -0.45f, -0.55f),
                   0.22f, 0.14f, statue, statuePainter, 0.55f);
    }

    // Sacred Heart (1.89 m) with a sunburst on the chest.
    {
        const glm::vec3 heart = feet + glm::vec3(0.0f, 17.5f, -2.15f);
        addSphere(heart, glm::vec3(0.95f, 0.95f, 0.55f), statue,
                  smallPainter, 0.7f);
        for (int ray = 0; ray < 8; ++ray) {
            const float angle = static_cast<float>(ray) *
                                (6.2831853f / 8.0f);
            const glm::vec3 dir(std::cos(angle), std::sin(angle), 0.0f);
            addCapsule(heart + dir * 0.75f + glm::vec3(0.0f, 0.0f, -0.42f),
                       heart + dir * 1.55f + glm::vec3(0.0f, 0.0f, -0.42f),
                       0.10f, 0.05f, statue, smallPainter, 0.55f);
        }
    }

    // Three slender lightning rods (head and both hands), matching the
    // functional rods visible on the real statue.
    addCapsule(feet + glm::vec3(0.0f, 27.0f, 0.0f),
               feet + glm::vec3(0.0f, 28.0f, 0.0f), 0.06f, 0.04f,
               bronze, smallPainter, 0.55f);
    for (float side : {-1.0f, 1.0f}) {
        addCapsule(feet + glm::vec3(side * 14.0f, 21.2f, -0.4f),
                   feet + glm::vec3(side * 14.2f, 22.6f, -0.4f),
                   0.05f, 0.03f, bronze, smallPainter, 0.55f);
    }
}

std::vector<treeimpostor::Solid> CristoReiModel::impostorSolids() {
    std::vector<treeimpostor::Solid> solids;
    solids.reserve(32);

    const glm::vec3 pedestalColor(0.68f, 0.66f, 0.61f);
    const glm::vec3 statueColor(0.47f, 0.45f, 0.41f);

    // Four corner piers, arch attic, terrace slab and statue platform.
    for (float sx : {-1.0f, 1.0f}) {
        for (float sz : {-1.0f, 1.0f}) {
            solids.push_back(boxSolid(glm::vec3(sx * 8.5f, 37.5f, sz * 8.5f),
                                      glm::vec3(4.0f, 37.5f, 4.0f),
                                      pedestalColor));
        }
    }
    solids.push_back(boxSolid(glm::vec3(0.0f, 77.15f, 0.0f),
                              glm::vec3(10.25f, 2.15f, 10.25f),
                              pedestalColor));
    solids.push_back(boxSolid(glm::vec3(0.0f, 80.65f, 0.0f),
                              glm::vec3(4.0f, 1.35f, 4.0f), pedestalColor));

    // Statue silhouette: fluted robe, chest, head and outstretched arms.
    solids.push_back(ellipsoidSolid(glm::vec3(0.0f, 86.5f, 0.0f),
                                    glm::vec3(4.25f, 4.5f, 3.35f),
                                    statueColor));
    solids.push_back(ellipsoidSolid(glm::vec3(0.0f, 92.5f, 0.0f),
                                    glm::vec3(3.35f, 5.0f, 2.85f),
                                    statueColor));
    solids.push_back(ellipsoidSolid(glm::vec3(0.0f, 100.8f, 0.0f),
                                    glm::vec3(4.6f, 3.1f, 2.85f),
                                    statueColor));
    solids.push_back(ellipsoidSolid(glm::vec3(0.0f, 104.4f, -0.15f),
                                    glm::vec3(2.0f, 2.6f, 2.15f),
                                    statueColor));
    for (float side : {-1.0f, 1.0f}) {
        solids.push_back(capsuleSolid(
            glm::vec3(side * 4.2f, 101.0f, 0.0f),
            glm::vec3(side * 8.5f, 101.2f, -0.15f), 1.9f, 1.5f,
            statueColor));
        solids.push_back(capsuleSolid(
            glm::vec3(side * 8.5f, 101.2f, -0.15f),
            glm::vec3(side * 13.9f, 101.4f, -0.35f), 1.1f, 0.55f,
            statueColor));
    }
    solids.push_back(capsuleSolid(glm::vec3(0.0f, 107.0f, 0.0f),
                                  glm::vec3(0.0f, 110.0f, 0.0f),
                                  0.05f, 0.03f, statueColor));
    return solids;
}
