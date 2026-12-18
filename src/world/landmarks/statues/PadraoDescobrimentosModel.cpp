#include "src/world/landmarks/statues/PadraoDescobrimentosModel.hpp"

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
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"

namespace {

// ---------------------------------------------------------------------------
// Local layout (metres, before the loader's world placement/yaw)
// ---------------------------------------------------------------------------

constexpr float kPodiumTop = 2.0f;
// The hull's deck edge: x, deck height and deck half-width. The stern end is
// hidden inside the 22 m stern block; the prow narrows to a 2.4 m stem while
// the deck climbs ~33 degrees.
struct DeckStation {
    float x;
    float y;
    float halfWidth;
    float baseHalfWidth;
};

constexpr DeckStation kDeck[] = {
    {-1.0f, 9.0f, 8.8f, 9.8f},
    {3.0f, 11.9f, 8.4f, 9.6f},
    {8.0f, 15.5f, 7.8f, 9.2f},
    {13.0f, 19.2f, 6.6f, 7.6f},
    {17.0f, 22.1f, 4.8f, 5.8f},
    {21.0f, 25.0f, 2.6f, 3.6f},
    {23.0f, 26.0f, 1.2f, 1.6f},
};
constexpr int kDeckCount = static_cast<int>(sizeof(kDeck) / sizeof(kDeck[0]));

// Finds the deck segment containing x and the blend factor inside it.
void deckSegment(float x, int& previous, float& t) {
    if (x <= kDeck[0].x) {
        previous = 0;
        t = 0.0f;
        return;
    }
    for (int i = 1; i < kDeckCount; ++i) {
        if (x <= kDeck[i].x) {
            previous = i - 1;
            t = (x - kDeck[i - 1].x) / (kDeck[i].x - kDeck[i - 1].x);
            return;
        }
    }
    previous = kDeckCount - 1;
    t = 0.0f;
}

float deckHeight(float x) {
    int i = 0;
    float t = 0.0f;
    deckSegment(x, i, t);
    const int next = std::min(i + 1, kDeckCount - 1);
    return glm::mix(kDeck[i].y, kDeck[next].y, t);
}

float deckHalfWidth(float x) {
    int i = 0;
    float t = 0.0f;
    deckSegment(x, i, t);
    const int next = std::min(i + 1, kDeckCount - 1);
    return glm::mix(kDeck[i].halfWidth, kDeck[next].halfWidth, t);
}

// The sail's ridge: x, ridge height and the tent half-width at that station.
struct SailRidge {
    float x;
    float y;
    float halfWidth;
};

constexpr SailRidge kSailRidge[] = {
    {-1.0f, 46.0f, 6.8f}, {3.0f, 43.2f, 6.5f}, {8.0f, 38.8f, 5.8f},
    {13.0f, 34.2f, 4.7f}, {18.0f, 29.8f, 3.2f}, {21.0f, 27.6f, 1.6f},
};
constexpr int kSailRidgeCount =
    static_cast<int>(sizeof(kSailRidge) / sizeof(kSailRidge[0]));

float sailHalfWidth(float x) {
    if (x <= kSailRidge[0].x) return kSailRidge[0].halfWidth;
    for (int i = 1; i < kSailRidgeCount; ++i) {
        if (x <= kSailRidge[i].x) {
            const float t = (x - kSailRidge[i - 1].x) /
                            (kSailRidge[i].x - kSailRidge[i - 1].x);
            return glm::mix(kSailRidge[i - 1].halfWidth,
                            kSailRidge[i].halfWidth, t);
        }
    }
    return kSailRidge[kSailRidgeCount - 1].halfWidth;
}

// Deterministic 0..1 variation so repeated statue variants need no RNG state.
float variation(int index, int salt) {
    const int value = (index * 73 + salt * 151 + 19) % 101;
    return static_cast<float>(value) / 100.0f;
}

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

void PadraoDescobrimentosModel::stamp(
    Octree& octree, Octree::OctreeNodeDataHandler& updateHandler,
    Octree::OctreeNodeDataHandler& deleteHandler, const glm::vec3& base,
    float yawRadians) {
    const Simplifier simplifier(0.05f);

    // Local -> world. +X is the ship axis toward the prow; the loader's yaw
    // maps it onto the real 165 degree bearing.
    const float c = std::cos(yawRadians);
    const float s = std::sin(yawRadians);
    auto toWorld = [&](const glm::vec3& p) {
        return base + glm::vec3(c * p.x + s * p.z, p.y, -s * p.x + c * p.z);
    };
    const float yawDegrees = glm::degrees(yawRadians);

    // The monument is pale rosal limestone over reinforced concrete. The
    // shared table names layer 12 (Concrete_Blocks_013) as the landmark stone;
    // the source pack at layer 0 is Wall_Stone_010 but has no named constant.
    const SimpleBrush limestone(kSceneLayerConcreteBlocks013,
                                glm::vec3(0.09f, 0.10f, 0.74f));
    const SimpleBrush limestoneLight(kSceneLayerConcreteBlocks013,
                                     glm::vec3(0.10f, 0.06f, 0.82f));
    const SimpleBrush limestoneShade(kSceneLayerStoneFloor002,
                                     glm::vec3(0.08f, 0.12f, 0.62f));
    const SimpleBrush paving(kSceneLayerStoneFloor002,
                             glm::vec3(0.08f, 0.05f, 0.70f));
    const SimpleBrush roseDark(kSceneLayerStoneFloor002,
                               glm::vec3(0.02f, 0.22f, 0.38f));
    const SimpleBrush bronze(kSceneLayerMetalPattern008,
                             glm::vec3(0.07f, 0.48f, 0.30f));
    const SimpleBrush door(kSceneLayerMetalPattern008,
                           glm::vec3(0.55f, 0.08f, 0.16f));

    const TriplanarMappingPainter wallPainter(glm::vec2(0.30f));
    const TriplanarMappingPainter detailPainter(glm::vec2(0.62f));
    const TriplanarMappingPainter smallPainter(glm::vec2(0.95f));
    const TriplanarMappingPainter plazaPainter(glm::vec2(0.12f));

    auto apply = [&](const SignedDistanceFunction& function,
                     const BrushPainter& brush,
                     const TextureCoordPainter& painter, float tile) {
        octree.apply(AddSignedDistanceOperation(), function, brush, painter,
                     tile, simplifier, updateHandler, deleteHandler);
    };
    auto cut = [&](const SignedDistanceFunction& function, float tile) {
        octree.apply(DeleteSignedDistanceOperation(), function, paving,
                     wallPainter, tile, simplifier, updateHandler,
                     deleteHandler);
    };

    // Boxes are specified by local centre/half extents and a local yaw (to
    // keep the ship axis aligned) plus an optional local pitch/roll.
    auto addBox = [&](const glm::vec3& center, const glm::vec3& half,
                      float localYawDegrees, float localPitch,
                      float localRoll, const BrushPainter& brush,
                      const TextureCoordPainter& painter, float tile) {
        const Transformation model(half, toWorld(center),
                                   yawDegrees + localYawDegrees, localPitch,
                                   localRoll);
        BoxDistanceFunction box(model, tile);
        apply(box, brush, painter, tile);
    };
    auto addCylinder = [&](const glm::vec3& center, float diameter,
                           float halfHeight, float localPitch,
                           float localRoll, const BrushPainter& brush,
                           const TextureCoordPainter& painter, float tile) {
        const Transformation model(glm::vec3(diameter, halfHeight, diameter),
                                   toWorld(center), yawDegrees, localPitch,
                                   localRoll);
        CylinderDistanceFunction cylinder(model, tile);
        apply(cylinder, brush, painter, tile);
    };
    auto addEllipsoid = [&](const glm::vec3& center, const glm::vec3& radii,
                            float localYawDegrees,
                            const BrushPainter& brush,
                            const TextureCoordPainter& painter, float tile) {
        const Transformation model(radii, toWorld(center),
                                   yawDegrees + localYawDegrees, 0.0f, 0.0f);
        SphereDistanceFunction sphere(model, tile);
        apply(sphere, brush, painter, tile);
    };
    auto addCapsule = [&](const glm::vec3& a, const glm::vec3& b,
                          float radius, const BrushPainter& brush,
                          const TextureCoordPainter& painter, float tile) {
        const Transformation model;
        CapsuleDistanceFunction capsule(toWorld(a), toWorld(b), radius, model,
                                        tile);
        apply(capsule, brush, painter, tile);
    };
    auto addTapered = [&](const glm::vec3& a, const glm::vec3& b, float r1,
                          float r2, const BrushPainter& brush,
                          const TextureCoordPainter& painter, float tile) {
        const Transformation model;
        TaperedCapsuleDistanceFunction capsule(toWorld(a), toWorld(b), r1, r2,
                                               model, tile);
        apply(capsule, brush, painter, tile);
    };
    auto addTorus = [&](const glm::vec3& center, float majorRadius,
                        float tubeRadius, float localPitch, float localRoll,
                        const BrushPainter& brush,
                        const TextureCoordPainter& painter, float tile) {
        // The torus SDF works in local units scaled uniformly. Choosing the
        // uniform scale as major+tube keeps both the surface and the
        // primitive's conservative bounding sphere exact.
        const float scale = majorRadius + tubeRadius;
        const Transformation model(glm::vec3(scale), toWorld(center),
                                   yawDegrees, localPitch, localRoll);
        TorusDistanceFunction torus(
            glm::vec2(majorRadius / scale, tubeRadius / scale), model, tile);
        apply(torus, brush, painter, tile);
    };
    // Convex hull from a cloud of local points. The mesh is normalised into
    // the point cloud's bounding box so the primitive's scale carries the
    // world dimensions; hullFaces then extracts the supporting planes.
    auto addHull = [&](const std::vector<glm::vec3>& points,
                       const BrushPainter& brush,
                       const TextureCoordPainter& painter, float tile) {
        if (points.size() < 4) return;
        glm::vec3 lo = points.front();
        glm::vec3 hi = points.front();
        for (const glm::vec3& p : points) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        const glm::vec3 size = hi - lo;
        if (size.x <= 1e-4f || size.y <= 1e-4f || size.z <= 1e-4f) return;
        ConvexPolyhedronMesh mesh;
        mesh.vertices.reserve(points.size());
        for (const glm::vec3& p : points)
            mesh.vertices.push_back((p - lo) / size - 0.5f);
        mesh.faces = ConvexPolyhedronDistanceFunction::hullFaces(
            mesh.vertices);
        if (mesh.faces.size() < 4) return;
        const Transformation model(0.5f * size, toWorld(0.5f * (lo + hi)),
                                   yawDegrees, 0.0f, 0.0f);
        ConvexPolyhedronDistanceFunction hull(model, tile, mesh);
        apply(hull, brush, painter, tile);
    };

    std::cout << "\tPadraoDescobrimentosModel: quay, podium and stairs"
              << std::endl;

    // Quay apron: the Belém waterfront plaza stands ~5 m above the Tagus. The
    // apron is an estimate (the landmark layer otherwise floats over water in
    // the 125 m DEM cell) and is deliberately kept out of the impostor.
    addBox(glm::vec3(-26.0f, -6.0f, 0.0f), glm::vec3(54.0f, 6.0f, 27.0f),
           0.0f, 0.0f, 0.0f, paving, plazaPainter, 4.0f);

    // 50 x 25 m podium, 2 m high; the entrance steps carry the stepping.
    addBox(glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(25.0f, 1.0f, 12.5f),
           0.0f, 0.0f, 0.0f, limestone, wallPainter, 2.0f);

    // The documented north entrance has a 9-step flight to the atrium and a
    // further 5 steps to the portal; three broad steps keep the stamp cheap.
    for (int step = 0; step < 3; ++step) {
        const float height = 0.67f * static_cast<float>(step + 1);
        const float x = -26.6f + 1.0f * static_cast<float>(step);
        addBox(glm::vec3(x, 0.5f * height, 0.0f),
               glm::vec3(0.5f, 0.5f * height, 7.0f), 0.0f, 0.0f, 0.0f,
               limestone, wallPainter, 1.6f);
    }

    std::cout << "\tPadraoDescobrimentosModel: stern block and portal"
              << std::endl;

    // Stern block: 22 m long, 20 m wide, from the podium to the 52 m roof,
    // battered in by 0.4 m on each face. It carries the entrance and the
    // north-south "mast" with the shield reliefs.
    {
        const std::vector<glm::vec3> points = {
            {-23.0f, kPodiumTop, -10.0f}, {-23.0f, kPodiumTop, 10.0f},
            {-1.0f, kPodiumTop, 10.0f},   {-1.0f, kPodiumTop, -10.0f},
            {-22.7f, 52.0f, -9.6f},       {-22.7f, 52.0f, 9.6f},
            {-1.3f, 52.0f, 9.6f},         {-1.3f, 52.0f, -9.6f},
        };
        addHull(points, limestoneLight, wallPainter, 2.0f);
    }

    // Round-arched portal, 5 m wide and 8.5 m to the crown, recessed 3.6 m
    // through the north wall. Cut with a box plus a horizontal cylinder.
    {
        const Transformation portalBox(
            glm::vec3(1.9f, 3.0f, 2.5f), toWorld(glm::vec3(-22.2f, 5.0f, 0.0f)),
            yawDegrees, 0.0f, 0.0f);
        BoxDistanceFunction portal(portalBox, 1.6f);
        cut(portal, 1.6f);

        const Transformation arch(
            glm::vec3(5.0f, 2.7f, 5.0f), toWorld(glm::vec3(-22.2f, 8.0f, 0.0f)),
            yawDegrees, 90.0f, 0.0f);
        CylinderDistanceFunction crown(arch, 1.6f);
        cut(crown, 1.6f);

        addBox(glm::vec3(-21.6f, 4.8f, 0.0f), glm::vec3(0.12f, 2.6f, 2.2f),
               0.0f, 0.0f, 0.0f, door, smallPainter, 1.2f);
    }

    std::cout << "\tPadraoDescobrimentosModel: caravel hull and sails"
              << std::endl;

    // Forebody: the lofted caravel bow from the stern block (x=-1, 20 m wide)
    // to the stem (x=+23, 2.4 m wide). The top ring follows the sloped deck.
    {
        std::vector<glm::vec3> points;
        points.reserve(4 * kDeckCount);
        for (const DeckStation& station : kDeck) {
            points.push_back({station.x, kPodiumTop, -station.baseHalfWidth});
            points.push_back({station.x, kPodiumTop, station.baseHalfWidth});
            points.push_back({station.x, station.y, -station.halfWidth});
            points.push_back({station.x, station.y, station.halfWidth});
        }
        addHull(points, limestone, wallPainter, 2.0f);
    }

    // The three wind-filled sails are the monument's giant curved walls. One
    // convex tent carries the big silhouette; three rounded ribs per flank
    // reproduce the nested leading edges seen in profile.
    {
        std::vector<glm::vec3> points;
        points.reserve(3 * kSailRidgeCount + 2);
        for (const SailRidge& ridge : kSailRidge) {
            points.push_back({ridge.x, ridge.y, 0.0f});
            points.push_back({ridge.x, deckHeight(ridge.x) + 0.2f,
                              -ridge.halfWidth});
            points.push_back({ridge.x, deckHeight(ridge.x) + 0.2f,
                              ridge.halfWidth});
        }
        points.push_back({-1.0f, kPodiumTop, -6.8f});
        points.push_back({-1.0f, kPodiumTop, 6.8f});
        addHull(points, limestoneLight, wallPainter, 2.0f);
    }
    {
        struct Rib {
            float startX, startY, controlX, controlY, endX, endY;
        };
        constexpr Rib kRibs[] = {
            {-1.0f, 43.5f, 6.0f, 40.5f, 17.0f, 23.5f},
            {-1.0f, 40.2f, 5.0f, 37.0f, 13.0f, 20.6f},
            {-1.0f, 36.8f, 4.0f, 33.4f, 8.0f, 16.9f},
        };
        constexpr int kSegments = 3;
        for (float side : {-1.0f, 1.0f}) {
            for (const Rib& rib : kRibs) {
                glm::vec3 previous(rib.startX, rib.startY,
                                   side * (sailHalfWidth(rib.startX) + 0.15f));
                for (int i = 1; i <= kSegments; ++i) {
                    const float t =
                        static_cast<float>(i) / static_cast<float>(kSegments);
                    const float u = 1.0f - t;
                    const float x =
                        u * u * rib.startX + 2.0f * u * t * rib.controlX +
                        t * t * rib.endX;
                    const float y =
                        u * u * rib.startY + 2.0f * u * t * rib.controlY +
                        t * t * rib.endY;
                    const glm::vec3 next(
                        x, y, side * (sailHalfWidth(x) + 0.15f));
                    addCapsule(previous, next, 0.80f, limestoneShade,
                               wallPainter, 2.0f);
                    previous = next;
                }
            }
        }
    }

    std::cout << "\tPadraoDescobrimentosModel: 32 lateral figures"
              << std::endl;

    // One simplified 7 m figure: robe, chest, shoulders, head, arms and one
    // attribute variant. `facingYaw` turns the figure's +X forward axis onto
    // its outward (or, for the north giants, landward) direction.
    auto addFigure = [&](float x, float z, float baseY, float facingYaw,
                         float height, int variant) {
        const float facing = glm::radians(facingYaw);
        const glm::vec3 front(std::cos(facing), 0.0f, -std::sin(facing));
        const glm::vec3 side(std::sin(facing), 0.0f, std::cos(facing));
        const float k = height / kFigureHeight;
        const float robeHeight = 4.3f * k;
        const float robeBottom = baseY;

        const Transformation robeModel(
            glm::vec3(1.55f * k, robeHeight, 1.12f * k),
            toWorld(glm::vec3(x, robeBottom + 0.5f * robeHeight, z)),
            yawDegrees, 0.0f, 0.0f);
        RobeDistanceFunction robe(0.72f, 0.55f, 0.62f, 0.58f, 0.06f, 9, 0.5f,
                                  robeModel, 0.8f);
        apply(robe, limestone, detailPainter, 0.8f);

        const glm::vec3 chest =
            glm::vec3(x, baseY + 4.9f * k, z) + front * (0.10f * k);
        addEllipsoid(chest, glm::vec3(0.78f * k, 0.62f * k, 0.62f * k),
                     facingYaw, limestone, detailPainter, 0.8f);
        addCapsule(
            glm::vec3(x - side.x * 0.62f * k, baseY + 5.0f * k,
                      z - side.z * 0.62f * k),
            glm::vec3(x + side.x * 0.62f * k, baseY + 5.0f * k,
                      z + side.z * 0.62f * k),
            0.48f * k, limestone, detailPainter, 0.8f);

        const glm::vec3 head =
            glm::vec3(x, baseY + 6.05f * k, z) + front * (0.16f * k);
        addEllipsoid(head, glm::vec3(0.42f * k, 0.52f * k, 0.45f * k),
                     facingYaw, limestone, detailPainter, 0.7f);
        if (variant == 1 || variant == 2 || variant == 4) {
            addEllipsoid(
                glm::vec3(x, baseY + 5.78f * k, z) + front * (0.28f * k),
                glm::vec3(0.30f * k, 0.34f * k, 0.28f * k), facingYaw,
                limestone, detailPainter, 0.7f);
        }

        for (float arm : {-1.0f, 1.0f}) {
            const glm::vec3 shoulder =
                glm::vec3(x, baseY + 5.0f * k, z) +
                side * (arm * 0.55f * k);
            const glm::vec3 hand =
                glm::vec3(x, baseY + 3.3f * k, z) +
                side * (arm * 0.45f * k) + front * (0.42f * k);
            addTapered(shoulder, hand, 0.22f * k, 0.15f * k, limestone,
                       detailPainter, 0.8f);
        }

        if (variant == 0 || variant == 3) {
            addCylinder(head + glm::vec3(0.0f, 0.50f * k, 0.0f), 1.10f * k,
                        0.06f * k, 0.0f, 0.0f, limestoneShade, smallPainter,
                        0.8f);
            addCylinder(head + glm::vec3(0.0f, 0.62f * k, 0.0f), 0.55f * k,
                        0.13f * k, 0.0f, 0.0f, limestoneShade, smallPainter,
                        0.8f);
        }
        if (variant == 0 || variant == 2) {
            addEllipsoid(
                glm::vec3(x, baseY + 3.1f * k, z) - front * (0.30f * k),
                glm::vec3(0.62f * k, 1.9f * k, 0.50f * k), facingYaw,
                limestoneShade, detailPainter, 0.8f);
        }

        const glm::vec3 attribute =
            glm::vec3(x, baseY + 3.9f * k, z) + front * (0.95f * k);
        switch (variant) {
            case 0:  // chart / tablet
                addBox(attribute, glm::vec3(0.07f * k, 0.42f * k, 0.50f * k),
                       facingYaw, 0.0f, 0.0f, limestoneShade, smallPainter,
                       0.8f);
                break;
            case 1: {  // processional cross
                const glm::vec3 crossBase =
                    glm::vec3(x, baseY + 3.2f * k, z) +
                    front * (1.05f * k) + side * (0.35f * k);
                addBox(crossBase + glm::vec3(0.0f, 1.0f * k, 0.0f),
                       glm::vec3(0.10f * k, 1.2f * k, 0.10f * k), facingYaw,
                       0.0f, 0.0f, bronze, smallPainter, 0.8f);
                addBox(crossBase + glm::vec3(0.0f, 1.7f * k, 0.0f),
                       glm::vec3(0.55f * k, 0.10f * k, 0.10f * k), facingYaw,
                       0.0f, 0.0f, bronze, smallPainter, 0.8f);
                break;
            }
            case 2: {  // sword
                const glm::vec3 hilt = glm::vec3(x, baseY + 4.2f * k, z) +
                                       front * (0.8f * k) -
                                       side * (0.6f * k);
                addCapsule(hilt, hilt + glm::vec3(0.0f, -2.4f * k, 0.0f),
                           0.08f * k, limestoneShade, smallPainter, 0.8f);
                addEllipsoid(hilt, glm::vec3(0.16f * k), 0.0f, bronze,
                             smallPainter, 0.7f);
                break;
            }
            case 3:  // book
                addBox(attribute, glm::vec3(0.06f * k, 0.26f * k, 0.36f * k),
                       facingYaw, 0.0f, 0.0f, limestoneShade, smallPainter,
                       0.8f);
                break;
            default: {  // armillary sphere
                const glm::vec3 center =
                    attribute + front * (0.10f * k);
                addTorus(center, 0.52f * k, 0.06f * k, 0.0f, 0.0f, bronze,
                         smallPainter, 0.8f);
                addTorus(center, 0.52f * k, 0.06f * k, 90.0f, 0.0f, bronze,
                         smallPainter, 0.8f);
                addEllipsoid(center, glm::vec3(0.12f * k), 0.0f, bronze,
                             smallPainter, 0.7f);
                break;
            }
        }
    };

    for (int i = 0; i < kFiguresPerSide; ++i) {
        const float t = static_cast<float>(i) /
                        static_cast<float>(kFiguresPerSide - 1);
        const float x = 19.8f - 19.0f * t;
        const float baseY = deckHeight(x) + 0.15f;
        const float zAbs = deckHalfWidth(x) - 0.95f;
        for (float sideSign : {-1.0f, 1.0f}) {
            const float facing = sideSign > 0.0f ? -90.0f : 90.0f;
            const int variant = (i * 2 + (sideSign > 0.0f ? 1 : 0)) % 5;
            const float jitter = variation(i, sideSign > 0.0f ? 3 : 7);
            addFigure(x + (jitter - 0.5f) * 0.35f, sideSign * zAbs, baseY,
                      facing, kFigureHeight + 0.3f * (jitter - 0.5f),
                      variant);
        }
    }

    std::cout << "\tPadraoDescobrimentosModel: Henry the Navigator and prow"
              << std::endl;

    // Prow cap and the 9 m Henry figure facing +X (the Tagus). The caravel in
    // his right hand and the chart in his left are the documented attributes.
    addBox(glm::vec3(22.0f, kProwDeckY + 0.15f, 0.0f),
           glm::vec3(1.6f, 0.25f, 2.0f), 0.0f, 0.0f, 0.0f, limestoneShade,
           wallPainter, 1.0f);
    const float henryBase = kProwDeckY + 0.35f;
    addFigure(22.0f, 0.0f, henryBase, 0.0f, kHenryHeight, 0);
    {
        const float k = kHenryHeight / kFigureHeight;
        const glm::vec3 head(22.0f, henryBase + 6.05f * k, 0.0f);
        addCylinder(head + glm::vec3(0.0f, 0.62f * k, 0.0f), 2.3f,
                    0.07f, 0.0f, 0.0f, limestoneShade, smallPainter, 0.9f);
        addCylinder(head + glm::vec3(0.0f, 0.82f * k, 0.0f), 1.25f,
                    0.20f, 0.0f, 0.0f, limestoneShade, smallPainter, 0.9f);

        // Caravel model held in the right (+Z) hand, at chest height.
        const glm::vec3 caravel(22.9f, henryBase + 4.8f * k, 0.90f);
        addEllipsoid(caravel, glm::vec3(0.95f, 0.20f, 0.32f), 0.0f,
                     limestoneShade, smallPainter, 0.8f);
        addCapsule(caravel + glm::vec3(-0.25f, 0.15f, 0.0f),
                   caravel + glm::vec3(-0.25f, 1.35f, 0.0f), 0.05f,
                   limestoneShade, smallPainter, 0.8f);
        addBox(caravel + glm::vec3(-0.25f, 0.85f, 0.0f),
               glm::vec3(0.03f, 0.45f, 0.34f), 0.0f, 0.0f, 0.0f,
               limestone, smallPainter, 0.8f);
    }

    std::cout << "\tPadraoDescobrimentosModel: north facade and armillary spheres"
              << std::endl;

    // Two 7 m "giants of cantaria" flank the portal on the north facade,
    // beneath the two metal inscription bands.
    addFigure(-24.3f, -4.7f, kPodiumTop, 180.0f, 7.0f, 0);
    addFigure(-24.3f, 4.7f, kPodiumTop, 180.0f, 7.0f, 3);

    for (float side : {-1.0f, 1.0f}) {
        addBox(glm::vec3(-23.05f, 10.3f, side * 4.7f),
               glm::vec3(0.14f, 0.5f, 2.6f), 0.0f, 0.0f, 0.0f, bronze,
               smallPainter, 1.2f);
    }

    // Sword/cross of the House of Aviz above the portal (the monument's
    // documented "espada da Casa Real de Avis").
    addBox(glm::vec3(-23.15f, 14.8f, 0.0f), glm::vec3(0.18f, 2.6f, 0.30f),
           0.0f, 0.0f, 0.0f, limestoneShade, smallPainter, 1.2f);
    addBox(glm::vec3(-23.15f, 16.2f, 0.0f), glm::vec3(1.65f, 0.22f, 0.30f),
           0.0f, 0.0f, 0.0f, limestoneShade, smallPainter, 1.2f);
    addEllipsoid(glm::vec3(-23.15f, 17.5f, 0.0f), glm::vec3(0.35f),
                 0.0f, limestoneShade, smallPainter, 1.2f);

    // Two armillary spheres on parallelepiped pedestals flank the entrance.
    for (float side : {-1.0f, 1.0f}) {
        addBox(glm::vec3(-26.6f, 1.1f, side * 14.0f),
               glm::vec3(1.2f, 1.1f, 1.2f), 0.0f, 0.0f, 0.0f, limestoneShade,
               wallPainter, 1.5f);
        const glm::vec3 center(-26.6f, 5.0f, side * 14.0f);
        addCapsule(glm::vec3(-26.6f, 2.2f, side * 14.0f), center, 0.13f,
                   bronze, smallPainter, 1.2f);
        addTorus(center, 1.55f, 0.11f, 0.0f, 0.0f, bronze, smallPainter,
                 1.2f);
        addTorus(center, 1.55f, 0.11f, 90.0f, 0.0f, bronze, smallPainter,
                 1.2f);
        addTorus(center, 1.55f, 0.11f, 0.0f, 90.0f, bronze, smallPainter,
                 1.2f);
        addEllipsoid(center, glm::vec3(0.24f), 0.0f, bronze, smallPainter,
                     1.0f);
    }

    // Two staggered Portuguese shield reliefs on each broad face of the
    // upper mast. The real carved quinas are simplified to a plate and cross.
    for (float face : {-1.0f, 1.0f}) {
        const struct {
            float x;
            float y;
        } kShields[] = {{-17.5f, 44.0f}, {-9.5f, 46.5f}};
        for (const auto& shield : kShields) {
            addBox(glm::vec3(shield.x, shield.y, face * 9.58f),
                   glm::vec3(1.7f, 1.5f, 0.22f), 0.0f, 0.0f, 0.0f,
                   limestoneShade, smallPainter, 1.2f);
            addBox(glm::vec3(shield.x, shield.y, face * 9.80f),
                   glm::vec3(0.22f, 1.05f, 0.10f), 0.0f, 0.0f, 0.0f,
                   limestone, smallPainter, 1.2f);
            addBox(glm::vec3(shield.x, shield.y, face * 9.80f),
                   glm::vec3(0.95f, 0.22f, 0.10f), 0.0f, 0.0f, 0.0f,
                   limestone, smallPainter, 1.2f);
        }
    }

    std::cout << "\tPadraoDescobrimentosModel: 50 m compass rose" << std::endl;

    // Compass rose on the landward plaza: 50 m disc, eight-point limestone
    // star and a 14 m central planisphere, a gift from South Africa (1960).
    addCylinder(glm::vec3(kCompassRoseCenterX, -0.20f, 0.0f),
                kCompassRoseDiameter, 0.50f, 0.0f, 0.0f, paving,
                plazaPainter, 2.0f);
    for (int ray = 0; ray < 8; ++ray) {
        const float angle =
            glm::radians(45.0f * static_cast<float>(ray));
        const bool cardinal = (ray % 2) == 0;
        const float length = cardinal ? 9.5f : 5.5f;
        const float halfWidth = cardinal ? 1.35f : 0.75f;
        const float radius = cardinal ? 13.5f : 12.5f;
        const glm::vec3 center(
            kCompassRoseCenterX + radius * std::cos(angle), 0.16f,
            -radius * std::sin(angle));
        addBox(center, glm::vec3(length, 0.16f, halfWidth),
               glm::degrees(angle), 0.0f, 0.0f, roseDark, plazaPainter,
               2.0f);
    }
    addCylinder(glm::vec3(kCompassRoseCenterX, -0.10f, 0.0f), 14.0f, 0.55f,
                0.0f, 0.0f, roseDark, plazaPainter, 2.0f);
    addCylinder(glm::vec3(kCompassRoseCenterX, 0.10f, 0.0f), 5.0f, 0.45f,
                0.0f, 0.0f, limestoneShade, plazaPainter, 2.0f);

    std::cout << "\tPadraoDescobrimentosModel: 46 x 20 m caravel, "
              << kTotalHeight << " m roof, 33 figures" << std::endl;
}

std::vector<treeimpostor::Solid> PadraoDescobrimentosModel::impostorSolids() {
    std::vector<treeimpostor::Solid> solids;
    solids.reserve(40);

    const glm::vec3 stone(0.74f, 0.70f, 0.62f);
    const glm::vec3 stoneShade(0.57f, 0.54f, 0.47f);
    const glm::vec3 bronze(0.33f, 0.25f, 0.16f);

    // Podium and stern block.
    solids.push_back(boxSolid(glm::vec3(0.0f, 1.0f, 0.0f),
                              glm::vec3(25.0f, 1.0f, 12.5f), stone));
    solids.push_back(boxSolid(glm::vec3(-12.0f, 27.0f, 0.0f),
                              glm::vec3(11.0f, 25.0f, 10.0f), stone));

    // Rising caravel bow, a stepped stack of boxes under the sail mass.
    const struct {
        glm::vec3 center;
        glm::vec3 half;
    } kHull[] = {
        {{1.0f, 7.5f, 0.0f}, {2.0f, 5.5f, 9.5f}},
        {{6.0f, 11.0f, 0.0f}, {2.0f, 7.0f, 8.5f}},
        {{11.0f, 15.5f, 0.0f}, {2.0f, 8.0f, 7.5f}},
        {{16.0f, 20.0f, 0.0f}, {2.0f, 8.5f, 6.0f}},
        {{20.5f, 23.5f, 0.0f}, {2.5f, 5.5f, 4.0f}},
    };
    for (const auto& part : kHull)
        solids.push_back(boxSolid(part.center, part.half, stone));

    // Sails, read as one leaning mass from a distance.
    solids.push_back(ellipsoidSolid(glm::vec3(-1.0f, 41.0f, 0.0f),
                                    glm::vec3(9.0f, 9.0f, 7.0f), stone));
    solids.push_back(ellipsoidSolid(glm::vec3(7.0f, 34.0f, 0.0f),
                                    glm::vec3(9.0f, 9.5f, 6.0f), stone));
    solids.push_back(ellipsoidSolid(glm::vec3(14.0f, 28.0f, 0.0f),
                                    glm::vec3(8.0f, 6.5f, 4.6f), stone));

    // Henry at the prow: robe, head and hat.
    const float henryBase = kProwDeckY + 0.35f;
    solids.push_back(capsuleSolid(glm::vec3(22.0f, henryBase + 2.0f, 0.0f),
                                  glm::vec3(22.0f, henryBase + 5.6f, 0.0f),
                                  1.05f, 0.85f, stone));
    solids.push_back(ellipsoidSolid(glm::vec3(22.0f, henryBase + 7.0f, 0.0f),
                                    glm::vec3(0.65f, 0.70f, 0.60f), stone));
    solids.push_back(ellipsoidSolid(glm::vec3(22.0f, henryBase + 7.7f, 0.0f),
                                    glm::vec3(1.15f, 0.16f, 1.15f), stone));
    solids.push_back(capsuleSolid(glm::vec3(22.4f, henryBase + 5.2f, 0.0f),
                                  glm::vec3(23.4f, henryBase + 5.0f, 1.2f),
                                  0.30f, 0.25f, stone));

    // Four capsules per side stand in for the packed rows of 16 figures.
    for (float side : {-1.0f, 1.0f}) {
        for (int row = 0; row < 4; ++row) {
            const float x0 = 19.2f - 5.2f * static_cast<float>(row);
            const float x1 = x0 - 4.6f;
            const float y0 = deckHeight(x0) + 3.3f;
            const float y1 = deckHeight(x1) + 3.3f;
            const float z0 = side * (deckHalfWidth(x0) - 0.9f);
            const float z1 = side * (deckHalfWidth(x1) - 0.9f);
            solids.push_back(capsuleSolid(glm::vec3(x0, y0, z0),
                                          glm::vec3(x1, y1, z1), 1.05f,
                                          1.05f, stoneShade));
        }
    }

    // Sword/cross above the north portal.
    solids.push_back(capsuleSolid(glm::vec3(-23.2f, 12.2f, 0.0f),
                                  glm::vec3(-23.2f, 17.0f, 0.0f), 0.32f,
                                  0.32f, bronze));
    solids.push_back(capsuleSolid(glm::vec3(-24.7f, 16.2f, 0.0f),
                                  glm::vec3(-21.7f, 16.2f, 0.0f), 0.24f,
                                  0.24f, bronze));
    return solids;
}
