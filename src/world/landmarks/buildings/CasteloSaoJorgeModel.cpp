#include "src/world/landmarks/buildings/CasteloSaoJorgeModel.hpp"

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
#include "src/geometry/sdf/primitives/CrenellatedWallDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/PyramidDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"

namespace {

using Handler = Octree::OctreeNodeDataHandler;

constexpr float kSqrt2 = 1.41421356237f;
constexpr int kWoodMaterial = 32;  // assets/textures/Wood_015, stable source layer

// ---------------------------------------------------------------------------
// Plan
//
// Tower centres were simplified from the mapped castle outline (OSM way
// 1382432568). The outline includes the square tower projections, so the
// centreline polygon keeps the real 80.5 x 78.7 m footprint and ~264 m
// perimeter. Local origin is the Main Gateway threshold; +X east, +Z south.
// ---------------------------------------------------------------------------
struct PlanPoint {
    float x;
    float z;
};

enum class TowerRoof { Pyramid, Flat };

struct TowerSpec {
    PlanPoint center;
    float halfX;
    float halfZ;
    float bodyHeight;
    float roofHeight;
    TowerRoof roof;
    bool battered;
    bool cistern;
};

// The order is also the curtain-wall polygon order: west wall northwards,
// north wall eastwards, east wall southwards, south wall back to the gate.
// Heights are estimates (see the header): south towers are the largest, west
// turrets the smallest, north towers have staggered basements, the NE tower is
// the Cistern Tower and the SE tower is the Torre de Menagem/Observatory.
constexpr TowerSpec kTowers[] = {
    {{-43.5f, -3.5f}, 3.2f, 3.2f, 9.5f, 2.8f, TowerRoof::Pyramid, false, false},  // SW corner turret
    {{-41.0f, -24.0f}, 2.7f, 2.7f, 9.5f, 2.6f, TowerRoof::Pyramid, false, false},  // W1
    {{-40.5f, -39.5f}, 2.7f, 2.7f, 9.5f, 2.6f, TowerRoof::Pyramid, false, false},  // W2
    {{-37.0f, -57.0f}, 3.0f, 3.0f, 10.0f, 2.8f, TowerRoof::Pyramid, false, false}, // W3
    {{-24.5f, -72.0f}, 4.2f, 4.2f, 13.0f, 3.6f, TowerRoof::Pyramid, true, false},  // NW
    {{-1.0f, -72.5f}, 4.2f, 4.2f, 13.5f, 3.8f, TowerRoof::Pyramid, true, false},   // N
    {{27.0f, -65.5f}, 4.5f, 4.5f, 14.0f, 0.0f, TowerRoof::Flat, true, true},       // NE cistern
    {{30.0f, -28.0f}, 3.8f, 3.8f, 13.0f, 0.0f, TowerRoof::Flat, false, false},     // E gate
    {{30.5f, -4.5f}, 5.0f, 5.0f, 17.0f, 4.2f, TowerRoof::Pyramid, false, false},   // SE Menagem
    {{16.0f, -2.0f}, 3.8f, 3.8f, 13.5f, 3.2f, TowerRoof::Pyramid, false, false},   // S mid
    {{0.0f, -5.5f}, 6.0f, 5.5f, 19.0f, 0.0f, TowerRoof::Flat, false, false},       // gatehouse Ulisses
};
constexpr int kTowerCount = 11;
constexpr PlanPoint kCentralTower{-3.0f, -22.0f};
constexpr float kCentralTowerHalf = 3.5f;
constexpr float kCentralTowerHeight = 12.0f;
constexpr float kCentralTowerRoof = 3.2f;

bool pointInPlan(float x, float z) {
    bool inside = false;
    for (int i = 0, j = kTowerCount - 1; i < kTowerCount; j = i++) {
        const PlanPoint& a = kTowers[i].center;
        const PlanPoint& b = kTowers[j].center;
        if (((a.z > z) != (b.z > z)) &&
            (x < (b.x - a.x) * (z - a.z) / (b.z - a.z) + a.x)) {
            inside = !inside;
        }
    }
    return inside;
}

// ---------------------------------------------------------------------------
// Materials. Wall_Stone_010 is layer 0, Stone_Floor_002 is 14, Wood_015 is 32
// and Metal_Pattern_008 is 5 in the shared table.
// ---------------------------------------------------------------------------
struct Palette {
    SimpleBrush wallStone{0, glm::vec3(0.10f, 0.18f, 0.72f)};
    SimpleBrush towerStone{0, glm::vec3(0.11f, 0.14f, 0.80f)};
    SimpleBrush dressedStone{kSceneLayerStoneFloor002,
                             glm::vec3(0.09f, 0.10f, 0.82f)};
    SimpleBrush paving{kSceneLayerStoneFloor002,
                       glm::vec3(0.07f, 0.12f, 0.62f)};
    SimpleBrush plinthStone{kSceneLayerStoneFloor002,
                            glm::vec3(0.08f, 0.25f, 0.38f)};
    SimpleBrush woodDark{kWoodMaterial, glm::vec3(0.055f, 0.55f, 0.42f)};
    SimpleBrush woodRoof{kWoodMaterial, glm::vec3(0.030f, 0.50f, 0.46f)};
    SimpleBrush woodLight{kWoodMaterial, glm::vec3(0.080f, 0.38f, 0.60f)};
    SimpleBrush iron{kSceneLayerMetalPattern008,
                     glm::vec3(0.60f, 0.18f, 0.30f)};
    SimpleBrush darkStone{kSceneLayerStoneFloor002,
                          glm::vec3(0.08f, 0.20f, 0.20f)};

    TriplanarMappingPainter stonePainter{glm::vec2(0.35f)};
    TriplanarMappingPainter woodPainter{glm::vec2(0.80f)};
    TriplanarMappingPainter finePainter{glm::vec2(1.10f)};
    TriplanarMappingPainter roughPainter{glm::vec2(0.22f)};
};

ConvexPolyhedronMesh makeGablePrismMesh() {
    // Unit triangular prism, ridge along local X, base at y = -0.5. The same
    // convex mesh is used as a solid timber roof and, rotated, as a pointed
    // arch cut.
    ConvexPolyhedronMesh mesh;
    mesh.vertices = {
        {-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f},
        {0.5f, -0.5f, 0.5f},   {-0.5f, -0.5f, 0.5f},
        {-0.5f, 0.5f, 0.0f},   {0.5f, 0.5f, 0.0f},
    };
    mesh.faces = ConvexPolyhedronDistanceFunction::hullFaces(mesh.vertices);
    return mesh;
}

// ---------------------------------------------------------------------------
// Builder: all octree writes for the model, with small helpers for the shapes
// repeated by the castle (boxes rotated by wall yaw, gable roofs, stairs...).
// ---------------------------------------------------------------------------
class Builder {
public:
    Builder(Octree& octree, Handler& update, Handler& remove,
            const glm::vec3& ground, const Palette& palette)
        : octree_(octree),
          update_(update),
          remove_(remove),
          ground_(ground),
          palette_(palette) {}

    const glm::vec3& ground() const { return ground_; }
    int stamps() const { return stamps_; }

    void add(const SignedDistanceFunction& function, const BrushPainter& brush,
             const TextureCoordPainter& painter, float tile) {
        octree_.apply(AddSignedDistanceOperation(), function, brush, painter,
                      tile, simplifier_, update_, remove_);
        ++stamps_;
    }

    void cut(const SignedDistanceFunction& function, float tile) {
        octree_.apply(DeleteSignedDistanceOperation(), function,
                      palette_.darkStone, palette_.finePainter, tile,
                      simplifier_, update_, remove_);
        ++stamps_;
    }

    glm::vec3 at(const PlanPoint& p, float y) const {
        return ground_ + glm::vec3(p.x, y, p.z);
    }

    void addBox(const glm::vec3& center, const glm::vec3& half, float yaw,
                const BrushPainter& brush, const TextureCoordPainter& painter,
                float tile) {
        addBoxRot(center, half, yaw, 0.0f, 0.0f, brush, painter, tile);
    }

    void addBoxRot(const glm::vec3& center, const glm::vec3& half, float yaw,
                   float pitch, float roll, const BrushPainter& brush,
                   const TextureCoordPainter& painter, float tile) {
        const Transformation model(half, center, yaw, pitch, roll);
        BoxDistanceFunction box(model, tile);
        add(box, brush, painter, tile);
    }

    void cutBox(const glm::vec3& center, const glm::vec3& half, float yaw,
                float tile) {
        const Transformation model(half, center, yaw, 0.0f, 0.0f);
        BoxDistanceFunction box(model, tile);
        cut(box, tile);
    }

    void addCylinder(const glm::vec3& center, const glm::vec3& scale, float yaw,
                     float pitch, float roll, const BrushPainter& brush,
                     const TextureCoordPainter& painter, float tile) {
        const Transformation model(scale, center, yaw, pitch, roll);
        CylinderDistanceFunction cylinder(model, tile);
        add(cylinder, brush, painter, tile);
    }

    void cutCylinder(const glm::vec3& center, const glm::vec3& scale,
                     float yaw, float pitch, float roll, float tile) {
        const Transformation model(scale, center, yaw, pitch, roll);
        CylinderDistanceFunction cylinder(model, tile);
        cut(cylinder, tile);
    }

    void addCapsule(const glm::vec3& a, const glm::vec3& b, float radius,
                    const BrushPainter& brush,
                    const TextureCoordPainter& painter, float tile) {
        const Transformation model;
        CapsuleDistanceFunction capsule(a, b, radius, model, tile);
        add(capsule, brush, painter, tile);
    }

    void addSphere(const glm::vec3& center, const glm::vec3& radii,
                   const BrushPainter& brush,
                   const TextureCoordPainter& painter, float tile) {
        const Transformation model(radii, center, 0.0f, 0.0f, 0.0f);
        SphereDistanceFunction sphere(model, tile);
        add(sphere, brush, painter, tile);
    }

    void addPyramidRoof(const glm::vec3& base, float halfX, float halfZ,
                        float height, const BrushPainter& brush,
                        const TextureCoordPainter& painter, float tile) {
        const Transformation model(
            glm::vec3(halfX * kSqrt2, height, halfZ * kSqrt2), base, 0.0f,
            0.0f, 0.0f);
        PyramidDistanceFunction roof(model, tile);
        add(roof, brush, painter, tile);
    }

    void addGableRoof(const glm::vec3& eaveCenter, float length, float width,
                      float height, float yaw, const BrushPainter& brush,
                      const TextureCoordPainter& painter, float tile) {
        static const ConvexPolyhedronMesh mesh = makeGablePrismMesh();
        const glm::vec3 center =
            eaveCenter + glm::vec3(0.0f, 0.5f * height, 0.0f);
        const Transformation model(glm::vec3(length, height, width), center,
                                   yaw, 0.0f, 0.0f);
        ConvexPolyhedronDistanceFunction roof(model, tile, mesh);
        add(roof, brush, painter, tile);
    }

    void cutPointedArch(const glm::vec3& springCenter, float yaw, float width,
                        float rise, float depth, float tile) {
        static const ConvexPolyhedronMesh mesh = makeGablePrismMesh();
        const glm::vec3 center =
            springCenter + glm::vec3(0.0f, 0.5f * rise, 0.0f);
        // The prism ridge is local X; rotate it onto the passage axis. For a
        // wall along X (passage along Z) yaw = 90, for a wall along Z yaw = 0.
        const Transformation model(glm::vec3(depth, rise, width), center, yaw,
                                   0.0f, 0.0f);
        ConvexPolyhedronDistanceFunction prism(model, tile, mesh);
        cut(prism, tile);
    }

    void addCrenellated(const glm::vec3& base, float yaw, float length,
                        float height, float thickness, bool parapetPositive,
                        float merlonHeight, float merlonWidth, float merlonGap,
                        float innerParapet, const BrushPainter& brush,
                        float tile) {
        const Transformation model(glm::vec3(1.0f), base, yaw, 0.0f, 0.0f);
        CrenellatedWallDistanceFunction wall(
            model, tile, length, height, thickness, merlonHeight, merlonWidth,
            merlonGap, parapetPositive, innerParapet);
        add(wall, brush, palette_.stonePainter, tile);
    }

    void addArrowSlit(const glm::vec3& center, float yaw, float height = 1.1f) {
        addBoxRot(center, glm::vec3(0.09f, 0.5f * height, 0.12f), yaw,
                  0.0f, 0.0f, palette_.darkStone, palette_.finePainter, 0.85f);
    }

    void addDoor(const glm::vec3& center, float yaw, float width, float height,
                 const BrushPainter& brush, bool ironBands = true);
    void addStair(const glm::vec3& start, const glm::vec3& end, float width,
                  int steps);
    void addHoarding(const glm::vec3& wallPoint, float yaw, float length,
                     float projection, float floorY);

    void addTower(const TowerSpec& tower);
    void addWallSegment(const TowerSpec& a, const TowerSpec& b);
    void addGatehouseDetails();
    void addBarbicanAndMoat();
    void addInterior();
    void addWell();
    void addCisternMouth();

private:
    Octree& octree_;
    Handler& update_;
    Handler& remove_;
    glm::vec3 ground_;
    const Palette& palette_;
    Simplifier simplifier_{0.05f};
    int stamps_ = 0;
};

void Builder::addDoor(const glm::vec3& center, float yaw, float width,
                      float height, const BrushPainter& brush,
                      bool ironBands) {
    addBoxRot(center, glm::vec3(0.5f * width, 0.5f * height, 0.10f), yaw,
              0.0f, 0.0f, brush, palette_.woodPainter, 1.00f);
    if (ironBands) {
        for (float side : {-1.0f, 1.0f}) {
            addBoxRot(center + glm::vec3(0.0f, side * 0.28f * height, 0.0f),
                      glm::vec3(0.5f * width, 0.06f, 0.12f), yaw, 0.0f, 0.0f,
                      palette_.iron, palette_.finePainter, 0.85f);
        }
    }
}

void Builder::addStair(const glm::vec3& start, const glm::vec3& end,
                       float width, int steps) {
    const glm::vec3 delta = end - start;
    const float runLength =
        std::sqrt(delta.x * delta.x + delta.z * delta.z);
    if (runLength < 0.01f || steps <= 0) return;
    const float yaw = glm::degrees(std::atan2(-delta.z, delta.x));
    const float run = runLength / static_cast<float>(steps);
    const float rise = delta.y / static_cast<float>(steps);
    const glm::vec3 dir(delta.x / runLength, 0.0f, delta.z / runLength);
    const glm::vec3 perp(-dir.z, 0.0f, dir.x);

    for (int i = 0; i < steps; ++i) {
        const glm::vec3 center =
            start + dir * (run * (static_cast<float>(i) + 0.5f)) +
            glm::vec3(0.0f, rise * (static_cast<float>(i) + 0.5f), 0.0f);
        addBoxRot(center, glm::vec3(0.5f * run, 0.5f * rise, 0.5f * width),
                  yaw, 0.0f, 0.0f, palette_.woodDark, palette_.woodPainter,
                  0.50f);
    }

    const float slopeLength = std::sqrt(runLength * runLength + delta.y * delta.y);
    const float slopeAngle = glm::degrees(std::atan2(delta.y, runLength));
    for (float side : {-1.0f, 1.0f}) {
        const glm::vec3 center =
            0.5f * (start + end) + perp * (side * 0.5f * width) +
            glm::vec3(0.0f, 0.08f, 0.0f);
        addBoxRot(center, glm::vec3(0.5f * slopeLength, 0.12f, 0.10f), yaw,
                  0.0f, slopeAngle, palette_.woodDark, palette_.woodPainter,
                  0.55f);
    }

    const glm::vec3 railStart = start + perp * (0.5f * width) +
                                glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 railEnd =
        end + perp * (0.5f * width) + glm::vec3(0.0f, 1.0f, 0.0f);
    addCapsule(railStart, railEnd, 0.06f, palette_.woodDark,
               palette_.finePainter, 0.85f);
    for (int i = 0; i < steps; i += 5) {
        const glm::vec3 stepCenter =
            start + dir * (run * (static_cast<float>(i) + 0.5f)) +
            glm::vec3(0.0f, rise * (static_cast<float>(i) + 0.5f), 0.0f);
        const glm::vec3 post =
            stepCenter + perp * (0.5f * width) + glm::vec3(0.0f, 0.5f, 0.0f);
        addBoxRot(post, glm::vec3(0.05f, 0.5f, 0.05f), yaw, 0.0f, 0.0f,
                  palette_.woodDark, palette_.finePainter, 0.80f);
    }
}

void Builder::addHoarding(const glm::vec3& wallPoint, float yaw, float length,
                          float projection, float floorY) {
    const float radians = glm::radians(yaw);
    const glm::vec3 dirX(std::cos(radians), 0.0f, -std::sin(radians));
    const glm::vec3 dirZ(std::sin(radians), 0.0f, std::cos(radians));
    const glm::vec3 base = wallPoint + glm::vec3(0.0f, floorY, 0.0f);

    // Floor, shed roof and the outer/end railings.
    addBoxRot(base + dirZ * (0.5f * projection),
              glm::vec3(0.5f * length, 0.12f, 0.5f * projection), yaw, 0.0f,
              0.0f, palette_.woodDark, palette_.woodPainter, 1.10f);
    addBoxRot(base + dirZ * (0.5f * projection + 0.15f) +
                  glm::vec3(0.0f, 2.2f, 0.0f),
              glm::vec3(0.5f * length + 0.35f, 0.10f, 0.5f * projection + 0.35f),
              yaw, 0.0f, 0.0f, palette_.woodRoof, palette_.woodPainter, 1.10f);
    addBoxRot(base + dirZ * (0.95f * projection) + glm::vec3(0.0f, 0.75f, 0.0f),
              glm::vec3(0.5f * length, 0.55f, 0.08f), yaw, 0.0f, 0.0f,
              palette_.woodDark, palette_.woodPainter, 1.00f);
    for (float side : {-1.0f, 1.0f}) {
        addBoxRot(base + dirX * (side * 0.5f * length) +
                      dirZ * (0.5f * projection) + glm::vec3(0.0f, 0.5f, 0.0f),
                  glm::vec3(0.08f, 0.45f, 0.5f * projection), yaw, 0.0f, 0.0f,
                  palette_.woodDark, palette_.woodPainter, 1.00f);
    }

    // Outer posts, diagonal brackets and roof struts.
    for (float x : {-0.5f * length + 0.3f, -length / 6.0f, length / 6.0f,
                    0.5f * length - 0.3f}) {
        const glm::vec3 outer =
            base + dirX * x + dirZ * (0.95f * projection);
        addBoxRot(outer + glm::vec3(0.0f, 1.1f, 0.0f),
                  glm::vec3(0.08f, 1.1f, 0.08f), yaw, 0.0f, 0.0f,
                  palette_.woodDark, palette_.finePainter, 0.90f);
        addCapsule(base + dirX * x + glm::vec3(0.0f, -1.2f, 0.0f), outer,
                   0.09f, palette_.woodDark, palette_.finePainter, 1.00f);
        addCapsule(outer + glm::vec3(0.0f, 1.0f, 0.0f),
                   base + dirZ * (projection + 0.25f) +
                       glm::vec3(0.0f, 2.2f, 0.0f) + dirX * x,
                   0.07f, palette_.woodDark, palette_.finePainter, 1.00f);
    }

    // Beam against the wall.
    addBoxRot(base + glm::vec3(0.0f, 2.05f, 0.0f),
              glm::vec3(0.5f * length, 0.09f, 0.09f), yaw, 0.0f, 0.0f,
              palette_.woodDark, palette_.woodPainter, 1.00f);
}

void Builder::addTower(const TowerSpec& tower) {
    const glm::vec3 base = at(tower.center, 0.0f);

    if (tower.battered) {
        // Staggered basement: the north towers in the castle show broad
        // sloping bases; two stepped boxes are enough at this scale.
        addBox(base + glm::vec3(0.0f, 1.1f, 0.0f),
               glm::vec3(tower.halfX + 0.8f, 1.1f, tower.halfZ + 0.8f), 0.0f,
               palette_.towerStone, palette_.stonePainter, 2.10f);
        addBox(base + glm::vec3(0.0f, 3.0f, 0.0f),
               glm::vec3(tower.halfX + 0.4f, 1.0f, tower.halfZ + 0.4f), 0.0f,
               palette_.towerStone, palette_.stonePainter, 2.10f);
    } else {
        addBox(base + glm::vec3(0.0f, 0.45f, 0.0f),
               glm::vec3(tower.halfX + 0.35f, 0.45f, tower.halfZ + 0.35f), 0.0f,
               palette_.dressedStone, palette_.stonePainter, 2.10f);
    }

    addBox(base + glm::vec3(0.0f, 0.5f * tower.bodyHeight, 0.0f),
           glm::vec3(tower.halfX, 0.5f * tower.bodyHeight, tower.halfZ), 0.0f,
           palette_.towerStone, palette_.stonePainter, 2.10f);

    // Dressed string course just below the wall-walk / eaves.
    addBox(base + glm::vec3(0.0f, tower.bodyHeight - 0.7f, 0.0f),
           glm::vec3(tower.halfX + 0.15f, 0.18f, tower.halfZ + 0.15f), 0.0f,
           palette_.dressedStone, palette_.stonePainter, 1.60f);

    if (tower.roof == TowerRoof::Pyramid) {
        addPyramidRoof(base + glm::vec3(0.0f, tower.bodyHeight, 0.0f),
                       tower.halfX + 0.75f, tower.halfZ + 0.75f,
                       tower.roofHeight, palette_.woodRoof, palette_.woodPainter,
                       0.85f);
        // Eaves fascia and a small iron finial.
        for (float side : {-1.0f, 1.0f}) {
            addBoxRot(base + glm::vec3(0.0f, tower.bodyHeight + 0.12f,
                                       side * (tower.halfZ + 0.75f)),
                      glm::vec3(tower.halfX + 0.8f, 0.12f, 0.10f), 0.0f, 0.0f,
                      0.0f, palette_.woodDark, palette_.woodPainter, 1.00f);
            addBoxRot(base + glm::vec3(side * (tower.halfX + 0.75f),
                                       tower.bodyHeight + 0.12f, 0.0f),
                      glm::vec3(0.10f, 0.12f, tower.halfZ + 0.8f), 0.0f, 0.0f,
                      0.0f, palette_.woodDark, palette_.woodPainter, 1.00f);
        }
        addCapsule(base + glm::vec3(0.0f, tower.bodyHeight + tower.roofHeight,
                                    0.0f),
                   base + glm::vec3(0.0f, tower.bodyHeight + tower.roofHeight +
                                               0.9f,
                                    0.0f),
                   0.06f, palette_.iron, palette_.finePainter, 0.85f);
    } else {
        // Flat, crenellated tower top: four short parapet walls, merlons on
        // the outside, no inner parapet (the tower roof is the walk).
        const float y = tower.bodyHeight;
        const float h = 1.1f;
        const float th = 0.55f;
        const float merlonH = 0.9f;
        const float merlonW = 0.9f;
        const float gap = 0.8f;
        addCrenellated(base + glm::vec3(0.0f, y, tower.halfZ - 0.5f * th),
                       0.0f, 2.0f * tower.halfX + 0.4f, h, th, true, merlonH,
                       merlonW, gap, 0.0f, palette_.towerStone, 1.60f);
        addCrenellated(base + glm::vec3(0.0f, y, -tower.halfZ + 0.5f * th),
                       0.0f, 2.0f * tower.halfX + 0.4f, h, th, false, merlonH,
                       merlonW, gap, 0.0f, palette_.towerStone, 1.60f);
        addCrenellated(base + glm::vec3(tower.halfX - 0.5f * th, y, 0.0f),
                       90.0f, 2.0f * tower.halfZ + 0.4f, h, th, true, merlonH,
                       merlonW, gap, 0.0f, palette_.towerStone, 1.60f);
        addCrenellated(base + glm::vec3(-tower.halfX + 0.5f * th, y, 0.0f),
                       90.0f, 2.0f * tower.halfZ + 0.4f, h, th, false, merlonH,
                       merlonW, gap, 0.0f, palette_.towerStone, 1.60f);
    }

    if (tower.cistern) addCisternMouth();
}

void Builder::addWallSegment(const TowerSpec& a, const TowerSpec& b) {
    const float dx = b.center.x - a.center.x;
    const float dz = b.center.z - a.center.z;
    const float length = std::sqrt(dx * dx + dz * dz);
    if (length < 0.1f) return;
    const float yaw = glm::degrees(std::atan2(-dz, dx));

    // The wall primitive puts its merlons on local +Z; decide whether that is
    // the outside of the castle by testing a point just off the wall.
    const glm::vec2 normal(-dz / length, dx / length);
    const glm::vec2 mid(0.5f * (a.center.x + b.center.x),
                        0.5f * (a.center.z + b.center.z));
    const bool positiveZIsOutside =
        !pointInPlan(mid.x + normal.x * 3.0f, mid.y + normal.y * 3.0f);

    addCrenellated(at(PlanPoint{mid.x, mid.y}, 0.0f), yaw, length + 1.0f,
                   CasteloSaoJorgeModel::kWallWalkHeight,
                   CasteloSaoJorgeModel::kWallThickness, positiveZIsOutside,
                   CasteloSaoJorgeModel::kMerlonHeight, 1.3f, 1.3f, 0.35f,
                   palette_.wallStone, 2.00f);

    // Shallow footing/plinth course, slightly proud of the wall face.
    addBox(at(PlanPoint{mid.x, mid.y}, 0.30f),
           glm::vec3(0.5f * length + 0.5f, 0.30f,
                     0.5f * CasteloSaoJorgeModel::kWallThickness + 0.30f),
           yaw, palette_.dressedStone, palette_.stonePainter, 2.10f);
}

void Builder::addGatehouseDetails() {
    const glm::vec3 gate = at(PlanPoint{0.0f, -5.5f}, 0.0f);

    // Outer passage (round arch), elbow turn and inner passage. The outer
    // opening is on the mapped Main Gateway threshold at z = 0.
    cutBox(gate + glm::vec3(0.0f, 1.2f, 2.75f),
           glm::vec3(1.8f, 1.2f, 2.9f), 0.0f, 0.9f);
    cutCylinder(gate + glm::vec3(0.0f, 2.4f, 2.75f),
                glm::vec3(3.6f, 5.8f, 3.6f), 0.0f, 90.0f, 0.0f, 0.9f);

    cutBox(gate + glm::vec3(1.0f, 1.8f, -1.0f),
           glm::vec3(2.5f, 1.8f, 2.0f), 0.0f, 1.0f);
    cutBox(gate + glm::vec3(3.0f, 1.8f, -4.0f),
           glm::vec3(1.6f, 1.8f, 2.5f), 0.0f, 1.0f);

    // Keystone and carved plaque above the outer round arch. The arch itself
    // is the cut cylinder; the voussoir ring is omitted to keep the node budget
    // on the right side of the 60k target.
    addBox(gate + glm::vec3(0.0f, 4.45f, 5.6f),
           glm::vec3(0.35f, 0.5f, 0.22f), 0.0f, palette_.dressedStone,
           palette_.stonePainter, 1.00f);
    addBox(gate + glm::vec3(0.0f, 6.3f, 5.56f),
           glm::vec3(1.0f, 0.8f, 0.12f), 0.0f, palette_.dressedStone,
           palette_.finePainter, 1.00f);

    // Half-raised iron portcullis in the outer passage.
    for (int i = -2; i <= 2; ++i) {
        addBox(gate + glm::vec3(0.55f * static_cast<float>(i), 3.25f, 3.0f),
               glm::vec3(0.055f, 1.05f, 0.055f), 0.0f, palette_.iron,
               palette_.finePainter, 0.80f);
    }
    for (float y : {2.35f, 3.25f, 4.15f}) {
        addBox(gate + glm::vec3(0.0f, y, 3.0f),
               glm::vec3(1.45f, 0.055f, 0.055f), 0.0f, palette_.iron,
               palette_.finePainter, 0.80f);
    }

    // Two wooden leaves folded back against the passage walls; iron straps.
    for (float side : {-1.0f, 1.0f}) {
        addBoxRot(gate + glm::vec3(side * 1.72f, 1.7f, 1.4f),
                  glm::vec3(0.10f, 1.65f, 0.95f), 0.0f, 0.0f, 0.0f,
                  palette_.woodDark, palette_.woodPainter, 1.00f);
        for (float y : {0.7f, 2.7f}) {
            addBoxRot(gate + glm::vec3(side * 1.60f, y, 1.4f),
                      glm::vec3(0.04f, 0.06f, 0.9f), 0.0f, 0.0f, 0.0f,
                      palette_.iron, palette_.finePainter, 0.80f);
        }
    }

    // Arrow slits on the gatehouse faces.
    addArrowSlit(gate + glm::vec3(-2.6f, 8.8f, 5.56f), 0.0f, 1.2f);
    addArrowSlit(gate + glm::vec3(2.6f, 8.8f, 5.56f), 0.0f, 1.2f);
    addArrowSlit(gate + glm::vec3(2.6f, 12.0f, 5.56f), 0.0f, 1.0f);
    addArrowSlit(gate + glm::vec3(6.06f, 9.5f, 0.0f), 90.0f, 1.2f);

    // Timber gallery over the gate, the most visible balcão of the castelo.
    addHoarding(gate + glm::vec3(0.0f, 0.0f, 5.5f), 0.0f, 8.0f, 1.5f,
                14.5f);
}

void Builder::addBarbicanAndMoat() {
    // Dry moat on the south and east sides. It is cut into the plinth so the
    // layers below read as bedrock rather than as a hole through the world.
    cutBox(at(PlanPoint{0.0f, 4.5f}, -1.25f),
           glm::vec3(22.0f, 1.25f, 3.0f), 0.0f, 1.5f);
    cutBox(at(PlanPoint{37.0f, -25.0f}, -1.25f),
           glm::vec3(3.0f, 1.25f, 13.0f), 0.0f, 1.5f);

    // South barbican: a low advanced wall with a gate and short returns. The
    // official description places the barbican on the south and east, thicker
    // at the base and fronting the two gateways.
    const glm::vec3 front = at(PlanPoint{0.0f, 9.5f}, 0.0f);
    addBox(front + glm::vec3(0.0f, 0.35f, 0.0f),
           glm::vec3(23.0f, 0.35f, 1.0f), 0.0f, palette_.dressedStone,
           palette_.stonePainter, 2.00f);
    addCrenellated(front, 0.0f, 46.0f, 4.2f, 1.2f, true, 0.9f, 0.9f, 0.8f,
                   0.25f, palette_.wallStone, 1.60f);
    cutBox(front + glm::vec3(0.0f, 1.4f, 0.0f),
           glm::vec3(1.6f, 1.4f, 1.0f), 0.0f, 0.8f);
    cutCylinder(front + glm::vec3(0.0f, 2.4f, 0.0f),
                glm::vec3(3.2f, 3.0f, 3.2f), 0.0f, 90.0f, 0.0f, 0.8f);

    for (float side : {-1.0f, 1.0f}) {
        const float x = side * 23.0f;
        const bool outside = side > 0.0f;
        addCrenellated(at(PlanPoint{x, 5.75f}, 0.0f), 90.0f, 7.5f, 4.2f, 1.2f,
                       outside, 0.9f, 0.9f, 0.8f, 0.25f, palette_.wallStone,
                       1.0f);
    }

    // Barbican gate leaves.
    for (float side : {-1.0f, 1.0f}) {
        addDoor(front + glm::vec3(side * 1.55f, 1.55f, 0.75f), 0.0f, 1.45f,
                3.0f, palette_.woodDark, true);
    }

    // Stone bridge across the moat. Two cut cylinders leave a pair of arches.
    const glm::vec3 bridge = at(PlanPoint{0.0f, 4.75f}, 0.0f);
    addBox(bridge + glm::vec3(0.0f, -1.0f, 0.0f),
           glm::vec3(1.8f, 1.5f, 4.75f), 0.0f, palette_.dressedStone,
           palette_.stonePainter, 1.60f);
    for (float z : {3.0f, 6.5f}) {
        cutCylinder(at(PlanPoint{0.0f, z}, -1.0f),
                    glm::vec3(2.4f, 4.2f, 2.4f), 0.0f, 0.0f, 90.0f, 0.8f);
    }
    for (float side : {-1.0f, 1.0f}) {
        addBox(bridge + glm::vec3(side * 1.75f, 0.9f, 0.0f),
               glm::vec3(0.15f, 0.5f, 4.75f), 0.0f, palette_.dressedStone,
               palette_.stonePainter, 1.50f);
    }

    // Lowered timber drawbridge leaf with iron straps and chains.
    addBox(at(PlanPoint{0.0f, 2.3f}, 0.55f),
           glm::vec3(1.6f, 0.10f, 1.7f), 0.0f, palette_.woodDark,
           palette_.woodPainter, 1.00f);
    for (float z : {1.1f, 3.3f}) {
        addBox(at(PlanPoint{0.0f, z}, 0.67f),
               glm::vec3(1.6f, 0.05f, 0.10f), 0.0f, palette_.iron,
               palette_.finePainter, 0.80f);
    }
    for (float side : {-1.0f, 1.0f}) {
        addCapsule(at(PlanPoint{side * 1.4f, 0.2f}, 8.0f),
                   at(PlanPoint{side * 1.4f, 3.8f}, 0.75f), 0.05f,
                   palette_.iron, palette_.finePainter, 0.80f);
    }

    // East barbican: a low advanced wall on the far bank of the east moat,
    // with a gate. The official description places the barbican on the south
    // and east; this is its east return.
    const glm::vec3 eastFront = at(PlanPoint{42.0f, -28.0f}, 0.0f);
    addBox(eastFront + glm::vec3(0.0f, 0.35f, 0.0f),
           glm::vec3(1.0f, 0.35f, 8.0f), 0.0f, palette_.dressedStone,
           palette_.stonePainter, 2.00f);
    addCrenellated(eastFront, 90.0f, 16.0f, 4.2f, 1.2f, true, 0.9f, 0.9f,
                   0.8f, 0.25f, palette_.wallStone, 1.60f);
    cutBox(eastFront + glm::vec3(0.0f, 1.3f, 0.0f),
           glm::vec3(1.0f, 1.3f, 1.1f), 0.0f, 0.8f);
    cutCylinder(eastFront + glm::vec3(0.0f, 2.6f, 0.0f),
                glm::vec3(2.2f, 2.4f, 2.2f), 0.0f, 0.0f, 90.0f, 0.8f);
    addDoor(eastFront + glm::vec3(0.0f, 1.3f, 0.0f), 90.0f, 2.0f, 2.6f,
            palette_.woodDark, true);

    // East postern bridge, aligned with the East Gateway and reaching the east
    // barbican gate.
    const glm::vec3 eastBridge = at(PlanPoint{38.0f, -28.0f}, 0.0f);
    addBox(eastBridge + glm::vec3(0.0f, -1.0f, 0.0f),
           glm::vec3(4.5f, 1.5f, 1.4f), 0.0f, palette_.dressedStone,
           palette_.stonePainter, 1.50f);
    cutCylinder(eastBridge + glm::vec3(0.0f, -1.0f, 0.0f),
                glm::vec3(2.4f, 3.0f, 2.4f), 0.0f, 90.0f, 0.0f, 0.8f);
    for (float side : {-1.0f, 1.0f}) {
        addBox(eastBridge + glm::vec3(0.0f, 0.9f, side * 1.35f),
               glm::vec3(4.5f, 0.45f, 0.15f), 0.0f, palette_.dressedStone,
               palette_.stonePainter, 1.40f);
    }
}

void Builder::addInterior() {
    // Paved courtyards. The south pátio runs from the gatehouse to the
    // dividing wall, the north pátio occupies the larger rear ward.
    addBox(at(PlanPoint{-8.0f, -15.0f}, -0.25f),
           glm::vec3(34.0f, 0.35f, 7.0f), 0.0f, palette_.paving,
           palette_.stonePainter, 3.50f);
    addBox(at(PlanPoint{-6.0f, -46.0f}, -0.25f),
           glm::vec3(35.0f, 0.35f, 24.0f), 0.0f, palette_.paving,
           palette_.stonePainter, 3.50f);

    // Central processional path, gate → connecting gate → well.
    addBox(at(PlanPoint{0.0f, -15.0f}, 0.06f),
           glm::vec3(1.5f, 0.10f, 7.0f), 0.0f, palette_.dressedStone,
           palette_.finePainter, 2.00f);
    addBox(at(PlanPoint{0.0f, -30.0f}, 0.06f),
           glm::vec3(1.5f, 0.10f, 8.0f), 0.0f, palette_.dressedStone,
           palette_.finePainter, 2.00f);

    // Internal dividing wall at z = -22, with a pointed connecting gateway
    // west of the central tower. The wall is crenellated on the south
    // (first-courtyard) side and has a low inner parapet on the north.
    addCrenellated(at(PlanPoint{-4.0f, -22.0f}, 0.0f), 0.0f, 68.0f, 7.0f,
                   1.6f, true, 1.2f, 1.1f, 1.1f, 0.30f,
                   palette_.wallStone, 1.70f);
    const glm::vec3 gateSpring = at(PlanPoint{-7.0f, -22.0f}, 2.2f);
    cutBox(gateSpring + glm::vec3(0.0f, -1.1f, 0.0f),
           glm::vec3(1.4f, 1.1f, 1.2f), 0.0f, 0.7f);
    cutPointedArch(gateSpring, 90.0f, 2.8f, 1.2f, 3.0f, 0.6f);
    for (float side : {-1.0f, 1.0f}) {
        addDoor(gateSpring + glm::vec3(side * 1.45f, -1.1f, 0.9f), 0.0f,
                1.35f, 2.1f, palette_.woodDark, true);
    }

    // Central tower over the dividing wall.
    const glm::vec3 central = at(kCentralTower, 0.0f);
    addBox(central + glm::vec3(0.0f, 0.5f * kCentralTowerHeight, 0.0f),
           glm::vec3(kCentralTowerHalf, 0.5f * kCentralTowerHeight,
                     kCentralTowerHalf),
           0.0f, palette_.towerStone, palette_.stonePainter, 2.00f);
    addPyramidRoof(central + glm::vec3(0.0f, kCentralTowerHeight, 0.0f),
                   kCentralTowerHalf + 0.7f, kCentralTowerHalf + 0.7f,
                   kCentralTowerRoof, palette_.woodRoof, palette_.woodPainter,
                   0.85f);

    // Timber bridge over the connecting gateway at wall-walk level.
    addBox(at(PlanPoint{-7.0f, -22.0f}, 7.10f),
           glm::vec3(2.0f, 0.10f, 0.9f), 0.0f, palette_.woodDark,
           palette_.woodPainter, 1.00f);
    for (float side : {-1.0f, 1.0f}) {
        addBox(at(PlanPoint{-7.0f, -22.0f}, 7.65f) +
                   glm::vec3(0.0f, 0.0f, side * 0.8f),
               glm::vec3(2.0f, 0.5f, 0.06f), 0.0f, palette_.woodDark,
               palette_.woodPainter, 0.90f);
    }

    // Great hall on the west side of the north courtyard: 8 x 20 m, stone
    // body and a 3 m gable roof. This stands in for the service ranges of the
    // royal castle; the documented palace itself lies south of the castelejo.
    const glm::vec3 hall = at(PlanPoint{-28.0f, -40.0f}, 0.0f);
    addBox(hall + glm::vec3(0.0f, 3.0f, 0.0f), glm::vec3(4.0f, 3.0f, 10.0f),
           0.0f, palette_.towerStone, palette_.stonePainter, 1.70f);
    addGableRoof(hall + glm::vec3(0.0f, 6.0f, 0.0f), 21.0f, 9.0f, 3.0f, 90.0f,
                 palette_.woodRoof, palette_.woodPainter, 1.50f);
    addDoor(hall + glm::vec3(4.06f, 1.35f, -2.0f), 90.0f, 1.6f, 2.6f,
            palette_.woodDark, true);
    for (float z : {-6.0f, 6.0f}) {
        addBox(hall + glm::vec3(4.06f, 4.2f, z), glm::vec3(0.10f, 0.6f, 0.5f),
               0.0f, palette_.darkStone, palette_.finePainter, 0.90f);
    }
    addBox(hall + glm::vec3(0.0f, 7.5f, -6.5f),
           glm::vec3(0.6f, 1.5f, 0.6f), 0.0f, palette_.towerStone,
           palette_.stonePainter, 1.50f);
    addBox(hall + glm::vec3(0.0f, 9.1f, -6.5f),
           glm::vec3(0.8f, 0.15f, 0.8f), 0.0f, palette_.dressedStone,
           palette_.stonePainter, 1.00f);

    // Kitchen/buttery on the east side, with its own chimney.
    const glm::vec3 kitchen = at(PlanPoint{22.0f, -42.0f}, 0.0f);
    addBox(kitchen + glm::vec3(0.0f, 2.25f, 0.0f),
           glm::vec3(3.5f, 2.25f, 6.0f), 0.0f, palette_.towerStone,
           palette_.stonePainter, 1.70f);
    addGableRoof(kitchen + glm::vec3(0.0f, 4.5f, 0.0f), 13.0f, 8.0f, 2.2f,
                 90.0f, palette_.woodRoof, palette_.woodPainter, 1.50f);
    addDoor(kitchen + glm::vec3(-3.56f, 1.2f, 1.0f), 90.0f, 1.3f, 2.3f,
            palette_.woodDark, true);
    addBox(kitchen + glm::vec3(0.0f, 5.0f, -5.5f),
           glm::vec3(0.5f, 1.2f, 0.5f), 0.0f, palette_.towerStone,
           palette_.stonePainter, 1.40f);

    // Stables/guard range on the west side of the south courtyard, open
    // timber posts facing the yard.
    const glm::vec3 stables = at(PlanPoint{-24.0f, -15.0f}, 0.0f);
    addBox(stables + glm::vec3(0.0f, 2.0f, 0.0f),
           glm::vec3(7.0f, 2.0f, 3.0f), 0.0f, palette_.towerStone,
           palette_.stonePainter, 1.60f);
    addGableRoof(stables + glm::vec3(0.0f, 4.0f, 0.0f), 15.0f, 7.0f, 2.0f,
                 0.0f, palette_.woodRoof, palette_.woodPainter, 1.50f);
    for (float x : {-6.0f, -2.0f, 2.0f, 6.0f}) {
        addBox(stables + glm::vec3(x, 1.5f, 3.3f),
               glm::vec3(0.12f, 1.5f, 0.12f), 0.0f, palette_.woodDark,
               palette_.woodPainter, 0.90f);
    }
    addBox(stables + glm::vec3(0.0f, 3.0f, 3.3f),
           glm::vec3(6.5f, 0.12f, 0.12f), 0.0f, palette_.woodDark,
           palette_.woodPainter, 1.00f);
    addDoor(stables + glm::vec3(0.0f, 1.2f, 3.06f), 0.0f, 2.2f, 2.4f,
            palette_.woodDark, true);

    // Chapel on the east side of the first courtyard, with bell-cote.
    const glm::vec3 chapel = at(PlanPoint{18.0f, -15.0f}, 0.0f);
    addBox(chapel + glm::vec3(0.0f, 2.75f, 0.0f),
           glm::vec3(3.0f, 2.75f, 4.0f), 0.0f, palette_.towerStone,
           palette_.stonePainter, 1.60f);
    addGableRoof(chapel + glm::vec3(0.0f, 5.5f, 0.0f), 9.0f, 7.0f, 2.6f,
                 90.0f, palette_.woodRoof, palette_.woodPainter, 1.40f);
    addDoor(chapel + glm::vec3(0.0f, 1.3f, 4.06f), 0.0f, 1.4f, 2.4f,
            palette_.woodDark, true);
    addBox(chapel + glm::vec3(0.0f, 4.3f, 4.06f),
           glm::vec3(0.6f, 0.6f, 0.10f), 0.0f, palette_.darkStone,
           palette_.finePainter, 0.90f);
    for (float side : {-1.0f, 1.0f}) {
        addBox(chapel + glm::vec3(side * 1.4f, 6.7f, 4.1f),
               glm::vec3(0.10f, 1.10f, 0.10f), 0.0f, palette_.woodDark,
               palette_.finePainter, 0.90f);
    }
    addBox(chapel + glm::vec3(0.0f, 7.85f, 4.1f),
           glm::vec3(1.55f, 0.10f, 0.55f), 0.0f, palette_.woodRoof,
           palette_.woodPainter, 1.00f);
    addBox(chapel + glm::vec3(0.0f, 8.35f, 4.1f),
           glm::vec3(0.05f, 0.55f, 0.05f), 0.0f, palette_.iron,
           palette_.finePainter, 0.80f);
    addBox(chapel + glm::vec3(0.0f, 8.35f, 4.1f),
           glm::vec3(0.28f, 0.05f, 0.05f), 0.0f, palette_.iron,
           palette_.finePainter, 0.80f);

    // Small workshop/tool shed against the north wall.
    const glm::vec3 shed = at(PlanPoint{-12.0f, -64.0f}, 0.0f);
    addBox(shed + glm::vec3(0.0f, 1.9f, 0.0f),
           glm::vec3(5.0f, 1.9f, 2.5f), 0.0f, palette_.towerStone,
           palette_.stonePainter, 1.60f);
    addGableRoof(shed + glm::vec3(0.0f, 3.8f, 0.0f), 11.0f, 6.0f, 1.8f, 0.0f,
                 palette_.woodRoof, palette_.woodPainter, 1.40f);
    addDoor(shed + glm::vec3(0.0f, 1.15f, 2.56f), 0.0f, 1.2f, 2.2f,
            palette_.woodDark, true);

    // Wall-walk stairs: south wall, west wall and north wall.
    addStair(at(PlanPoint{-16.0f, -6.0f}, 0.15f),
             at(PlanPoint{-8.0f, -6.0f}, 8.05f), 1.2f, 20);
    addStair(at(PlanPoint{-38.4f, -28.0f}, 0.15f),
             at(PlanPoint{-38.4f, -35.0f}, 8.05f), 1.2f, 20);
    addStair(at(PlanPoint{-10.0f, -70.2f}, 0.15f),
             at(PlanPoint{-17.0f, -70.2f}, 8.05f), 1.2f, 20);

    // Timber plank walks on the wall-walk and a door into the gatehouse.
    addBox(at(PlanPoint{-7.0f, -5.0f}, 8.06f),
           glm::vec3(1.3f, 0.08f, 0.8f), 0.0f, palette_.woodDark,
           palette_.woodPainter, 1.00f);
    addBox(at(PlanPoint{-38.4f, -36.5f}, 8.06f),
           glm::vec3(0.8f, 0.08f, 1.7f), 0.0f, palette_.woodDark,
           palette_.woodPainter, 1.00f);
    addBox(at(PlanPoint{-11.0f, -70.2f}, 8.06f),
           glm::vec3(6.0f, 0.08f, 0.8f), 0.0f, palette_.woodDark,
           palette_.woodPainter, 1.00f);
    addDoor(at(PlanPoint{-6.05f, -5.0f}, 8.9f), 90.0f, 1.1f, 1.9f,
            palette_.woodDark, true);

    // Hoardings on the south curtain and the east wall.
    addHoarding(at(PlanPoint{-18.0f, -3.6f}, 0.0f), 0.0f, 8.0f, 1.3f, 7.8f);
    addHoarding(at(PlanPoint{31.3f, -18.0f}, 0.0f), 90.0f, 8.0f, 1.3f, 7.8f);

    // A few arrow slits on the courtyard-facing tower faces.
    addArrowSlit(at(PlanPoint{-24.5f, -67.79f}, 9.0f), 0.0f, 1.1f);
    addArrowSlit(at(PlanPoint{-1.0f, -68.29f}, 9.5f), 0.0f, 1.1f);
    addArrowSlit(at(PlanPoint{-38.24f, -24.0f}, 7.0f), 90.0f, 1.0f);
    addArrowSlit(at(PlanPoint{-37.74f, -39.5f}, 7.0f), 90.0f, 1.0f);
    addArrowSlit(at(PlanPoint{30.5f, 0.56f}, 10.0f), 0.0f, 1.1f);
    addArrowSlit(at(PlanPoint{35.56f, -4.5f}, 10.0f), 90.0f, 1.1f);
    addArrowSlit(at(PlanPoint{33.86f, -28.0f}, 9.0f), 90.0f, 1.0f);

    // Gate of Betrayal (postern) in the north wall: a small round-arched
    // opening with a closed timber door.
    const glm::vec3 postern = at(PlanPoint{-10.0f, -72.15f}, 0.0f);
    cutBox(postern + glm::vec3(0.0f, 1.2f, 0.0f),
           glm::vec3(0.8f, 1.2f, 1.4f), 0.0f, 0.7f);
    cutCylinder(postern + glm::vec3(0.0f, 2.4f, 0.0f),
                glm::vec3(1.6f, 3.0f, 1.6f), 0.0f, 90.0f, 0.0f, 0.7f);
    addDoor(postern + glm::vec3(0.0f, 1.2f, -0.75f), 0.0f, 1.5f, 2.3f,
            palette_.woodDark, true);
    addBox(postern + glm::vec3(0.0f, 3.5f, 0.0f),
           glm::vec3(0.95f, 0.12f, 0.35f), 0.0f, palette_.dressedStone,
           palette_.stonePainter, 1.00f);

    // East Gateway: pointed arch through the east gate tower, with a closed
    // timber door and the postern bridge outside.
    const glm::vec3 eastGate = at(PlanPoint{30.0f, -28.0f}, 2.1f);
    cutBox(eastGate + glm::vec3(0.0f, -1.05f, 0.0f),
           glm::vec3(1.6f, 1.05f, 1.4f), 0.0f, 0.8f);
    cutPointedArch(eastGate, 0.0f, 2.8f, 1.2f, 3.2f, 0.7f);
    addDoor(eastGate + glm::vec3(3.1f, -1.0f, 0.0f), 90.0f, 1.5f, 2.0f,
            palette_.woodDark, true);
}

void Builder::addWell() {
    const glm::vec3 well = at(PlanPoint{5.0f, -38.0f}, 0.0f);
    addCylinder(well + glm::vec3(0.0f, 0.4f, 0.0f),
                glm::vec3(2.6f, 0.4f, 2.6f), 0.0f, 0.0f, 0.0f,
                palette_.dressedStone, palette_.stonePainter, 1.00f);
    cutCylinder(well + glm::vec3(0.0f, 0.4f, 0.0f),
                glm::vec3(1.9f, 0.55f, 1.9f), 0.0f, 0.0f, 0.0f, 0.6f);
    {
        const Transformation model(glm::vec3(1.0f), well + glm::vec3(0.0f, 0.8f, 0.0f),
                                   0.0f, 0.0f, 0.0f);
        TorusDistanceFunction rim(glm::vec2(1.15f, 0.12f), model, 0.5f);
        add(rim, palette_.dressedStone, palette_.stonePainter, 1.00f);
    }
    for (float x : {-1.3f, 1.3f}) {
        for (float z : {-1.3f, 1.3f}) {
            addBox(well + glm::vec3(x, 1.1f, z), glm::vec3(0.09f, 1.1f, 0.09f),
                   0.0f, palette_.woodDark, palette_.woodPainter, 0.90f);
        }
    }
    addBox(well + glm::vec3(0.0f, 2.2f, 0.0f),
           glm::vec3(1.5f, 0.08f, 0.08f), 0.0f, palette_.woodDark,
           palette_.woodPainter, 0.90f);
    addPyramidRoof(well + glm::vec3(0.0f, 2.3f, 0.0f), 1.7f, 1.7f, 1.3f,
                   palette_.woodRoof, palette_.woodPainter, 1.30f);
    addCapsule(well + glm::vec3(0.0f, 2.2f, 0.0f),
               well + glm::vec3(0.0f, 1.05f, 0.0f), 0.02f, palette_.iron,
               palette_.finePainter, 0.80f);
    addCylinder(well + glm::vec3(0.0f, 0.9f, 0.0f),
                glm::vec3(0.45f, 0.3f, 0.45f), 0.0f, 0.0f, 0.0f,
                palette_.woodDark, palette_.woodPainter, 0.85f);
}

void Builder::addCisternMouth() {
    const TowerSpec& cistern = kTowers[6];
    const glm::vec3 top = at(cistern.center, cistern.bodyHeight);
    addCylinder(top + glm::vec3(0.0f, 0.35f, 0.0f),
                glm::vec3(1.8f, 0.35f, 1.8f), 0.0f, 0.0f, 0.0f,
                palette_.dressedStone, palette_.stonePainter, 1.00f);
    cutCylinder(top + glm::vec3(0.0f, 0.35f, 0.0f),
                glm::vec3(1.2f, 0.45f, 1.2f), 0.0f, 0.0f, 0.0f, 0.5f);
    for (float z : {-0.35f, 0.0f, 0.35f}) {
        addBox(top + glm::vec3(0.0f, 0.72f, z), glm::vec3(0.7f, 0.03f, 0.03f),
               0.0f, palette_.iron, palette_.finePainter, 0.75f);
    }
}

}  // namespace

void CasteloSaoJorgeModel::stamp(
    Octree& octree, Octree::OctreeNodeDataHandler& updateHandler,
    Octree::OctreeNodeDataHandler& deleteHandler, const glm::vec3& base) {
    const Palette palette;
    Builder builder(octree, updateHandler, deleteHandler, base, palette);

    std::cout << "\tCasteloSaoJorgeModel: 80.5 x 78.7 m castelejo, 10 wall "
                 "turrets + gatehouse keep + central tower"
              << std::endl;

    // Bedrock/plinth: the castle sits on a stone platform so the moat has a
    // bottom and the coarse Lisbon DEM cannot poke through the courtyard.
    builder.addBox(base + glm::vec3(-2.0f, -2.0f, -33.1f),
                   glm::vec3(45.0f, 2.0f, 43.9f), 0.0f, palette.plinthStone,
                   palette.roughPainter, 3.0f);
    builder.addBox(base + glm::vec3(-3.5f, -4.0f, -31.0f),
                   glm::vec3(54.0f, 1.5f, 54.0f), 0.0f, palette.darkStone,
                   palette.roughPainter, 4.0f);

    // Gatehouse and curtain walls first, then towers so their masonry merges
    // into the wall ends. Crenellations are part of the wall primitive.
    for (int i = 0; i < kTowerCount; ++i) {
        builder.addWallSegment(kTowers[i], kTowers[(i + 1) % kTowerCount]);
    }
    for (const TowerSpec& tower : kTowers) builder.addTower(tower);

    builder.addGatehouseDetails();
    builder.addBarbicanAndMoat();
    builder.addInterior();
    builder.addWell();

    std::cout << "\tCasteloSaoJorgeModel: " << builder.stamps()
              << " SDF stamps, wall-walk " << kWallWalkHeight << " m, keep "
              << kGateHouseHeight << " m, highest " << kHighestTowerHeight
              << " m" << std::endl;
}

std::vector<treeimpostor::Solid> CasteloSaoJorgeModel::impostorSolids() {
    std::vector<treeimpostor::Solid> solids;
    solids.reserve(64);

    auto boxSolid = [](const glm::vec3& center, const glm::vec3& half,
                       const glm::vec3& color) {
        treeimpostor::Solid s;
        s.shape = treeimpostor::Solid::Shape::Box;
        s.center = center;
        s.halfExtents = half;
        s.color = color;
        return s;
    };
    auto ellipsoidSolid = [](const glm::vec3& center, const glm::vec3& radii,
                             const glm::vec3& color) {
        treeimpostor::Solid s;
        s.shape = treeimpostor::Solid::Shape::Ellipsoid;
        s.center = center;
        s.halfExtents = radii;
        s.color = color;
        return s;
    };

    const glm::vec3 stone(0.62f, 0.58f, 0.50f);
    const glm::vec3 dressed(0.68f, 0.64f, 0.55f);
    const glm::vec3 wood(0.30f, 0.20f, 0.11f);
    const glm::vec3 roof(0.47f, 0.24f, 0.13f);

    // Curtain walls: axis-aligned boxes conservatively cover the slightly
    // angled west/north segments at billboard distance.
    for (int i = 0; i < kTowerCount; ++i) {
        const TowerSpec& a = kTowers[i];
        const TowerSpec& b = kTowers[(i + 1) % kTowerCount];
        const glm::vec2 d(b.center.x - a.center.x, b.center.z - a.center.z);
        const glm::vec2 mid(0.5f * (a.center.x + b.center.x),
                            0.5f * (a.center.z + b.center.z));
        solids.push_back(boxSolid(
            glm::vec3(mid.x, 0.5f * (kWallWalkHeight + kMerlonHeight), mid.y),
            glm::vec3(0.5f * std::abs(d.x) + 1.0f,
                      0.5f * (kWallWalkHeight + kMerlonHeight),
                      0.5f * std::abs(d.y) + 1.0f),
            stone));
    }

    // Towers: body box plus a pyramidal/ellipsoidal roof or a flat parapet.
    for (const TowerSpec& t : kTowers) {
        const float total = t.roof == TowerRoof::Pyramid
                                ? t.bodyHeight + t.roofHeight + 0.9f
                                : t.bodyHeight + 2.0f;
        solids.push_back(boxSolid(
            glm::vec3(t.center.x, 0.5f * total, t.center.z),
            glm::vec3(t.halfX + 0.2f, 0.5f * total, t.halfZ + 0.2f), stone));
        if (t.roof == TowerRoof::Pyramid) {
            solids.push_back(ellipsoidSolid(
                glm::vec3(t.center.x,
                          t.bodyHeight + 0.45f * t.roofHeight, t.center.z),
                glm::vec3(t.halfX + 0.8f, 0.55f * t.roofHeight,
                          t.halfZ + 0.8f),
                roof));
        }
    }
    // Central dividing tower.
    solids.push_back(boxSolid(
        glm::vec3(kCentralTower.x, 0.5f * (kCentralTowerHeight + kCentralTowerRoof),
                  kCentralTower.z),
        glm::vec3(kCentralTowerHalf + 0.2f,
                  0.5f * (kCentralTowerHeight + kCentralTowerRoof),
                  kCentralTowerHalf + 0.2f),
        stone));
    solids.push_back(ellipsoidSolid(
        glm::vec3(kCentralTower.x, kCentralTowerHeight + 0.5f * kCentralTowerRoof,
                  kCentralTower.z),
        glm::vec3(kCentralTowerHalf + 0.6f, 0.55f * kCentralTowerRoof,
                  kCentralTowerHalf + 0.6f),
        roof));

    // Gatehouse gallery and the barbican/forework.
    solids.push_back(boxSolid(glm::vec3(0.0f, 15.7f, 0.75f),
                              glm::vec3(4.2f, 1.6f, 1.6f), wood));
    solids.push_back(boxSolid(glm::vec3(0.0f, 2.6f, 9.5f),
                              glm::vec3(23.0f, 2.6f, 0.8f), stone));
    solids.push_back(boxSolid(glm::vec3(42.0f, 2.6f, -28.0f),
                              glm::vec3(0.8f, 2.6f, 8.0f), stone));
    solids.push_back(boxSolid(glm::vec3(38.0f, 0.15f, -28.0f),
                              glm::vec3(4.5f, 0.65f, 1.5f), dressed));
    for (float side : {-1.0f, 1.0f}) {
        solids.push_back(boxSolid(glm::vec3(side * 23.0f, 2.1f, 5.75f),
                                  glm::vec3(0.8f, 2.1f, 3.8f), stone));
    }
    solids.push_back(boxSolid(glm::vec3(0.0f, 0.15f, 4.75f),
                              glm::vec3(1.9f, 0.65f, 4.75f), dressed));

    // Interior ranges, court walls and the well roof.
    solids.push_back(boxSolid(glm::vec3(-28.0f, 4.5f, -40.0f),
                              glm::vec3(4.5f, 4.5f, 10.5f), stone));
    solids.push_back(ellipsoidSolid(glm::vec3(-28.0f, 7.5f, -40.0f),
                                    glm::vec3(5.0f, 2.0f, 11.0f), roof));
    solids.push_back(boxSolid(glm::vec3(22.0f, 3.2f, -42.0f),
                              glm::vec3(4.0f, 3.2f, 6.5f), stone));
    solids.push_back(ellipsoidSolid(glm::vec3(22.0f, 5.8f, -42.0f),
                                    glm::vec3(4.8f, 1.5f, 7.0f), roof));
    solids.push_back(boxSolid(glm::vec3(-24.0f, 3.0f, -15.0f),
                              glm::vec3(7.5f, 3.0f, 3.5f), stone));
    solids.push_back(ellipsoidSolid(glm::vec3(-24.0f, 5.2f, -15.0f),
                                    glm::vec3(8.0f, 1.4f, 4.0f), roof));
    solids.push_back(boxSolid(glm::vec3(18.0f, 3.8f, -15.0f),
                              glm::vec3(3.5f, 3.8f, 4.5f), stone));
    solids.push_back(ellipsoidSolid(glm::vec3(18.0f, 6.5f, -15.0f),
                                    glm::vec3(4.2f, 1.6f, 5.0f), roof));
    solids.push_back(boxSolid(glm::vec3(-12.0f, 2.6f, -64.0f),
                              glm::vec3(5.5f, 2.6f, 3.0f), stone));
    solids.push_back(ellipsoidSolid(glm::vec3(-12.0f, 4.6f, -64.0f),
                                    glm::vec3(5.5f, 1.2f, 3.4f), roof));
    solids.push_back(ellipsoidSolid(glm::vec3(5.0f, 1.5f, -38.0f),
                                    glm::vec3(1.8f, 1.8f, 1.8f), wood));

    // Dividing wall and its two timber galleries.
    solids.push_back(boxSolid(glm::vec3(-4.0f, 4.0f, -22.0f),
                              glm::vec3(34.0f, 4.0f, 1.0f), stone));
    solids.push_back(boxSolid(glm::vec3(-18.0f, 8.6f, -3.6f),
                              glm::vec3(4.2f, 1.2f, 1.4f), wood));
    solids.push_back(boxSolid(glm::vec3(31.3f, 8.6f, -18.0f),
                              glm::vec3(1.4f, 1.2f, 4.2f), wood));

    return solids;
}
