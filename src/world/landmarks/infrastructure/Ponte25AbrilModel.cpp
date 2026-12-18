#include "src/world/landmarks/infrastructure/Ponte25AbrilModel.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"

namespace {

using Handler = Octree::OctreeNodeDataHandler;

constexpr float kTowerLegOffset = 14.0f;
constexpr float kPanel = 62.4f;  // ~4 real panels; keeps the stamp bounded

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

}  // namespace

void Ponte25AbrilModel::stamp(Octree& octree,
                              Octree::OctreeNodeDataHandler& updateHandler,
                              Octree::OctreeNodeDataHandler& deleteHandler,
                              const glm::vec3& center, float yawRadians) {
    const Simplifier simplifier(0.05f);
    const float c = std::cos(yawRadians);
    const float s = std::sin(yawRadians);
    auto toWorld = [&](const glm::vec3& p) {
        return center + glm::vec3(c * p.x + s * p.z, p.y,
                                  -s * p.x + c * p.z);
    };
    const float yawDegrees = glm::degrees(yawRadians);

    const SimpleBrush steel(kSceneLayerCrystalMetal001,
                            glm::vec3(25.0f, 0.95f, 1.0f));
    const SimpleBrush cable(kSceneLayerCrystalMetal001,
                            glm::vec3(22.0f, 0.95f, 0.9f));
    const SimpleBrush concrete(kSceneLayerConcreteBlocks013,
                               glm::vec3(0.07f, 0.08f, 0.66f));
    const SimpleBrush asphalt(kSceneLayerAsphalt001,
                              glm::vec3(0.0f, 0.0f, 0.22f));
    const SimpleBrush rail(kSceneLayerMetalPattern008,
                           glm::vec3(0.55f, 0.05f, 0.35f));
    const TriplanarMappingPainter painter(glm::vec2(0.18f));

    auto add = [&](const SignedDistanceFunction& function,
                   const BrushPainter& brush, float tile) {
        octree.apply(AddSignedDistanceOperation(), function, brush, painter,
                     tile, simplifier, updateHandler, deleteHandler);
    };
    auto addBox = [&](const glm::vec3& localCenter, const glm::vec3& half,
                      const BrushPainter& brush, float tile) {
        const Transformation model(half, toWorld(localCenter), yawDegrees,
                                   0.0f, 0.0f);
        BoxDistanceFunction box(model, tile);
        add(box, brush, tile);
    };
    auto addCapsule = [&](const glm::vec3& localA, const glm::vec3& localB,
                          float r1, float r2, const BrushPainter& brush,
                          float tile) {
        const Transformation model;
        CapsuleDistanceFunction capsule(toWorld(localA), toWorld(localB),
                                        0.5f * (r1 + r2), model, tile);
        add(capsule, brush, tile);
    };

    const float southAnchor = kSouthAnchorageX;
    const float northAnchor = kNorthAnchorageX;
    const float centerX = 0.5f * (southAnchor + northAnchor);
    const float halfLength = 0.5f * (northAnchor - southAnchor);

    std::cout << "\tPonte25AbrilModel: deck and stiffening truss" << std::endl;

    // Road deck (asphalt) on top of the truss, plus the lower railway deck.
    addBox(glm::vec3(centerX, kRoadY, 0.0f),
           glm::vec3(halfLength, 0.50f, kDeckHalfWidth), asphalt, 1.5f);
    addBox(glm::vec3(centerX, kRoadY - 0.7f, 0.0f),
           glm::vec3(halfLength, 0.55f, kTrussHalfWidth + 1.5f), steel, 1.5f);
    addBox(glm::vec3(centerX, kClearance + 0.35f, 0.0f),
           glm::vec3(halfLength, 0.28f, 6.0f), rail, 2.0f);

    // The Warren truss with verticals. Four real panels per modelled panel
    // keep the number of octree stamps bounded while preserving the rhythm.
    const float topY = kRoadY - 1.2f;
    const float bottomY = kClearance + 0.2f;
    for (int plane = -1; plane <= 1; plane += 2) {
        const float z = static_cast<float>(plane) * kTrussHalfWidth;
        addBox(glm::vec3(centerX, topY, z),
               glm::vec3(halfLength, 0.70f, 0.70f), steel, 1.5f);
        addBox(glm::vec3(centerX, bottomY, z),
               glm::vec3(halfLength, 0.70f, 0.70f), steel, 1.5f);

        int panel = 0;
        for (float x = southAnchor; x < northAnchor - 1.0f;
             x += kPanel, ++panel) {
            const float x1 = std::min(x + kPanel, northAnchor);
            addCapsule(glm::vec3(x, bottomY, z), glm::vec3(x, topY, z),
                       0.90f, 0.90f, steel, 1.2f);
            const bool rising = (panel & 1) == 0;
            addCapsule(glm::vec3(x, rising ? bottomY : topY, z),
                       glm::vec3(x1, rising ? topY : bottomY, z),
                       0.90f, 0.90f, steel, 1.2f);
            addBox(glm::vec3(0.5f * (x + x1), bottomY, 0.0f),
                   glm::vec3(0.65f, 0.65f, kDeckHalfWidth - 2.0f), steel, 1.5f);
            addBox(glm::vec3(0.5f * (x + x1), topY, 0.0f),
                   glm::vec3(0.55f, 0.55f, kTrussHalfWidth), steel, 1.5f);
        }
    }

    std::cout << "\tPonte25AbrilModel: towers and piers" << std::endl;

    for (float side : {-1.0f, 1.0f}) {
        const float towerX = side * kMainSpanHalf;
        // Main piers below the water line.
        for (float legZ : {-kTowerLegOffset, kTowerLegOffset}) {
            const Transformation pierModel(
                glm::vec3(7.5f, 14.0f, 7.5f),
                toWorld(glm::vec3(towerX, -14.0f, legZ)), yawDegrees,
                0.0f, 0.0f);
            BoxDistanceFunction pier(pierModel, 4.0f);
            add(pier, concrete, 4.0f);

            // Three tapered tower stages: 6x6 m at the base, ~4.4x4.4 m at
            // the saddle. The 1999 raising is represented by the top stage.
            struct Stage { float y0, y1, half; };
            const Stage stages[] = {
                {0.0f, 70.0f, 3.0f},
                {70.0f, 140.0f, 2.6f},
                {140.0f, kTowerHeight, 2.2f},
            };
            for (const Stage& stage : stages) {
                addBox(glm::vec3(towerX, 0.5f * (stage.y0 + stage.y1), legZ),
                       glm::vec3(stage.half, 0.5f * (stage.y1 - stage.y0),
                                 stage.half),
                       steel, 1.5f);
            }
        }

        // Five X-braces above the deck and two below, as on the real towers.
        const float braceLevels[] = {22.0f, 52.0f, 96.0f, 132.0f, 168.0f};
        for (float y : braceLevels) {
            addCapsule(glm::vec3(towerX, y - 10.0f, -kTowerLegOffset),
                       glm::vec3(towerX, y + 10.0f, kTowerLegOffset),
                       0.8f, 0.8f, steel, 1.5f);
            addCapsule(glm::vec3(towerX, y + 10.0f, -kTowerLegOffset),
                       glm::vec3(towerX, y - 10.0f, kTowerLegOffset),
                       0.8f, 0.8f, steel, 1.5f);
        }
        addBox(glm::vec3(towerX, kTowerHeight - 2.0f, 0.0f),
               glm::vec3(2.8f, 1.2f, kTowerLegOffset), steel, 2.0f);
        addBox(glm::vec3(towerX, kClearance + 3.0f, 0.0f),
               glm::vec3(2.5f, 1.0f, kTowerLegOffset), steel, 2.0f);
    }

    std::cout << "\tPonte25AbrilModel: main cables and suspenders" << std::endl;

    const float mainSagY = kRoadY + 1.5f;
    auto cableY = [&](float x) {
        const float t = std::clamp(x / kMainSpanHalf, -1.0f, 1.0f);
        return mainSagY + (kTowerHeight - mainSagY) * t * t;
    };
    constexpr int kCableSegments = 16;
    for (int plane = -1; plane <= 1; plane += 2) {
        const float z = static_cast<float>(plane) * kTrussHalfWidth;
        for (int pair = 0; pair < 2; ++pair) {
            const float lift = pair == 0 ? 0.0f : 3.7f;
            const float radius = pair == 0 ? 0.30f : 0.22f;
            for (int i = 0; i < kCableSegments; ++i) {
                const float x0 = -kMainSpanHalf +
                                 (2.0f * kMainSpanHalf) * static_cast<float>(i) /
                                     static_cast<float>(kCableSegments);
                const float x1 = -kMainSpanHalf +
                                 (2.0f * kMainSpanHalf) *
                                     static_cast<float>(i + 1) /
                                     static_cast<float>(kCableSegments);
                addCapsule(glm::vec3(x0, cableY(x0) + lift, z),
                           glm::vec3(x1, cableY(x1) + lift, z),
                           radius, radius, cable, 1.5f);
            }

            // Side-span/backstay cables: tower top over the cable bents to the
            // anchorage. North has two backstay bents, south one.
        }

        for (int sgn = -1; sgn <= 1; sgn += 2) {
            const float towerX = sgn * kMainSpanHalf;
            const float bentX = sgn * (kMainSpanHalf + kSideSpan);
            const float anchorX = sgn > 0 ? northAnchor : southAnchor;
            const float bentY = 82.0f;
            const float anchorY = 75.0f;
            for (int pair = 0; pair < 2; ++pair) {
                const float lift = pair == 0 ? 0.0f : 3.7f;
                const float radius = pair == 0 ? 0.30f : 0.22f;
                addCapsule(glm::vec3(towerX, kTowerHeight + lift, z),
                           glm::vec3(bentX, bentY + lift, z),
                           radius, radius, cable, 1.5f);
                addCapsule(glm::vec3(bentX, bentY + lift, z),
                           glm::vec3(anchorX, anchorY + lift, z),
                           radius, radius, cable, 1.5f);
            }
        }

        // Vertical suspenders transfer the deck load to the original cable.
        for (float x = -kMainSpanHalf + kPanel; x < kMainSpanHalf - 1.0f;
             x += kPanel) {
            const float y = cableY(x);
            addCapsule(glm::vec3(x, kRoadY + 0.6f, z),
                       glm::vec3(x, y, z), 0.24f, 0.24f, cable, 0.9f);
        }
    }

    // Anchorages and the steel cable bents.
    for (int sgn = -1; sgn <= 1; sgn += 2) {
        const float anchorX = sgn > 0 ? northAnchor : southAnchor;
        addBox(glm::vec3(anchorX, 32.0f, 0.0f),
               glm::vec3(13.0f, 52.0f, 15.0f), concrete, 3.0f);
        const float bentX = sgn * (kMainSpanHalf + kSideSpan);
        addBox(glm::vec3(bentX, 41.0f, 0.0f),
               glm::vec3(2.0f, 41.0f, kTowerLegOffset), concrete, 3.0f);
    }

    std::cout << "\tPonte25AbrilModel: " << kMainSpan << " m main span, "
              << kTowerHeight << " m towers" << std::endl;
}

std::vector<treeimpostor::Solid> Ponte25AbrilModel::impostorSolids() {
    std::vector<treeimpostor::Solid> solids;
    solids.reserve(160);

    const glm::vec3 steelColor(0.86f, 0.27f, 0.07f);
    const glm::vec3 cableColor(0.72f, 0.22f, 0.06f);

    // Main-span deck and truss chords.
    solids.push_back(boxSolid(glm::vec3(0.0f, kRoadY, 0.0f),
                              glm::vec3(kMainSpanHalf, 0.30f,
                                        kDeckHalfWidth), steelColor));
    for (int plane = -1; plane <= 1; plane += 2) {
        const float z = static_cast<float>(plane) * kTrussHalfWidth;
        solids.push_back(boxSolid(glm::vec3(0.0f, kRoadY - 1.2f, z),
                                  glm::vec3(kMainSpanHalf, 0.55f, 0.55f),
                                  steelColor));
        solids.push_back(boxSolid(glm::vec3(0.0f, kClearance + 0.2f, z),
                                  glm::vec3(kMainSpanHalf, 0.55f, 0.55f),
                                  steelColor));
    }

    const float topY = kRoadY - 1.2f;
    const float bottomY = kClearance + 0.2f;
    const float mainSagY = kRoadY + 1.5f;
    auto cableY = [&](float x) {
        const float t = std::clamp(x / kMainSpanHalf, -1.0f, 1.0f);
        return mainSagY + (kTowerHeight - mainSagY) * t * t;
    };
    int panel = 0;
    for (float x = -kMainSpanHalf; x < kMainSpanHalf - 1.0f;
         x += kPanel, ++panel) {
        const float x1 = std::min(x + kPanel, kMainSpanHalf);
        for (int plane = -1; plane <= 1; plane += 2) {
            const float z = static_cast<float>(plane) * kTrussHalfWidth;
            solids.push_back(capsuleSolid(glm::vec3(x, bottomY, z),
                                          glm::vec3(x, topY, z),
                                          0.42f, 0.42f, steelColor));
            const bool rising = (panel & 1) == 0;
            solids.push_back(capsuleSolid(
                glm::vec3(x, rising ? bottomY : topY, z),
                glm::vec3(x1, rising ? topY : bottomY, z),
                0.38f, 0.38f, steelColor));
            solids.push_back(capsuleSolid(
                glm::vec3(x, kRoadY + 0.6f, z),
                glm::vec3(x, cableY(x), z),
                0.10f, 0.10f, cableColor));
        }
    }

    // Towers: two legs, three stages, X-braces and the top strut. The lower
    // underwater pier is intentionally omitted from the billboard.
    for (float side : {-1.0f, 1.0f}) {
        const float towerX = side * kMainSpanHalf;
        for (float legZ : {-kTowerLegOffset, kTowerLegOffset}) {
            const float stageTop[] = {70.0f, 140.0f, kTowerHeight};
            const float stageHalf[] = {3.0f, 2.6f, 2.2f};
            float y0 = 0.0f;
            for (int i = 0; i < 3; ++i) {
                solids.push_back(boxSolid(
                    glm::vec3(towerX, 0.5f * (y0 + stageTop[i]), legZ),
                    glm::vec3(stageHalf[i], 0.5f * (stageTop[i] - y0),
                              stageHalf[i]),
                    steelColor));
                y0 = stageTop[i];
            }
        }
        const float braceLevels[] = {22.0f, 52.0f, 96.0f, 132.0f, 168.0f};
        for (float y : braceLevels) {
            solids.push_back(capsuleSolid(
                glm::vec3(towerX, y - 10.0f, -kTowerLegOffset),
                glm::vec3(towerX, y + 10.0f, kTowerLegOffset),
                0.75f, 0.75f, steelColor));
            solids.push_back(capsuleSolid(
                glm::vec3(towerX, y + 10.0f, -kTowerLegOffset),
                glm::vec3(towerX, y - 10.0f, kTowerLegOffset),
                0.75f, 0.75f, steelColor));
        }
        solids.push_back(boxSolid(glm::vec3(towerX, kTowerHeight - 2.0f, 0.0f),
                                  glm::vec3(2.8f, 1.2f, kTowerLegOffset),
                                  steelColor));
    }

    // Main cables and suspenders.
    constexpr int kSegments = 16;
    for (int plane = -1; plane <= 1; plane += 2) {
        const float z = static_cast<float>(plane) * kTrussHalfWidth;
        for (int pair = 0; pair < 2; ++pair) {
            const float lift = pair == 0 ? 0.0f : 3.7f;
            const float radius = pair == 0 ? 0.30f : 0.22f;
            for (int i = 0; i < kSegments; ++i) {
                const float x0 = -kMainSpanHalf +
                                 (2.0f * kMainSpanHalf) * static_cast<float>(i) /
                                     static_cast<float>(kSegments);
                const float x1 = -kMainSpanHalf +
                                 (2.0f * kMainSpanHalf) *
                                     static_cast<float>(i + 1) /
                                     static_cast<float>(kSegments);
                solids.push_back(capsuleSolid(
                    glm::vec3(x0, cableY(x0) + lift, z),
                    glm::vec3(x1, cableY(x1) + lift, z), radius, radius,
                    cableColor));
            }
        }
    }
    return solids;
}
