#include "src/world/landmarks/infrastructure/AquedutoAguasLivresModel.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <iterator>
#include <vector>

#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/IntersectedDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/ConvexPolyhedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"

namespace {

// The arcade is all warm limestone ashlar (Wall_Stone_010, source triple 0);
// the HSV variants separate weathered plinths, dressed cornice stone and the
// lantern roofs without a second texture.
constexpr int kAshlarLayer =
    AquedutoAguasLivresModel::kAshlarMaterialLayer;

constexpr float kGalleryHalf =
    0.5f * AquedutoAguasLivresModel::kStructureWidth;
constexpr float kHeadTop = AquedutoAguasLivresModel::kCorniceY;
// Local Y of a cut cylinder is its extrusion axis after the 90-degree pitch;
// this half-length clears both 3.5 m faces.
constexpr float kCylinderHalfLength =
    0.5f * AquedutoAguasLivresModel::kStructureWidth + 1.5f;

struct ArchSpec {
    float span;
    float springY;
    float rise;
    bool pointed;
};

struct Bay {
    float centerX = 0.0f;
    float halfSpan = 0.0f;
    float moduleHalf = 0.0f;  // halfSpan + half the shared pier
    float springY = 0.0f;
    float rise = 0.0f;
    bool pointed = false;
};

struct Pier {
    float centerX = 0.0f;
    float springY = 0.0f;  // lowest adjacent springing, for the impost course
};

struct Layout {
    std::vector<Bay> bays;
    std::vector<Pier> piers;
    float arcadeHalf = 0.0f;
    float endX = 0.0f;
};

// Centre-out specs: the Arco Grande (28.86 m, documented) and four smaller
// pointed arches, then two semicircular arches on each flank. The pointed
// middle / round flanks split matches the real 14 + 21 arch arrangement; the
// springs step up toward the valley sides while the walkway stays level.
Layout buildLayout() {
    constexpr ArchSpec specs[] = {
        {28.86f, 30.0f, 29.0f, true},   // Arco Grande
        {27.0f, 31.0f, 26.5f, true},
        {25.5f, 32.0f, 24.5f, true},
        {24.0f, 33.0f, 22.5f, true},
        {22.5f, 34.0f, 21.0f, true},
        {20.0f, 45.0f, 10.0f, false},
        {18.0f, 45.5f, 9.0f, false},
    };
    constexpr int kCentreOut = static_cast<int>(std::size(specs));

    std::vector<ArchSpec> ordered;
    ordered.reserve(2 * kCentreOut - 1);
    for (int i = kCentreOut - 1; i >= 1; --i) ordered.push_back(specs[i]);
    ordered.push_back(specs[0]);
    for (int i = 1; i < kCentreOut; ++i) ordered.push_back(specs[i]);

    float spanSum = 0.0f;
    for (const ArchSpec &spec : ordered) spanSum += spec.span;
    const float pierCount = static_cast<float>(ordered.size() + 1);
    const float arcadeHalf =
        0.5f * (spanSum + pierCount * AquedutoAguasLivresModel::kPierWidth);

    Layout layout;
    layout.arcadeHalf = arcadeHalf;
    layout.endX = arcadeHalf + AquedutoAguasLivresModel::kAbutmentLength;
    layout.bays.reserve(ordered.size());
    layout.piers.reserve(ordered.size() + 1);

    float cursor = -arcadeHalf;
    float previousSpring = ordered.front().springY;
    for (const ArchSpec &spec : ordered) {
        // Pier before the bay, centred between the previous opening and this
        // one. Its impost band sits at the lower of the two springings.
        Pier pier;
        pier.centerX = cursor + 0.5f * AquedutoAguasLivresModel::kPierWidth;
        pier.springY = std::min(previousSpring, spec.springY);
        layout.piers.push_back(pier);
        cursor += AquedutoAguasLivresModel::kPierWidth;

        Bay bay;
        bay.centerX = cursor + 0.5f * spec.span;
        bay.halfSpan = 0.5f * spec.span;
        bay.moduleHalf =
            bay.halfSpan + 0.5f * AquedutoAguasLivresModel::kPierWidth;
        bay.springY = spec.springY;
        bay.rise = spec.rise;
        bay.pointed = spec.pointed;
        layout.bays.push_back(bay);

        cursor += spec.span;
        previousSpring = spec.springY;
    }

    Pier endPier;
    endPier.centerX = cursor + 0.5f * AquedutoAguasLivresModel::kPierWidth;
    endPier.springY = ordered.back().springY;
    layout.piers.push_back(endPier);

    return layout;
}

// Half-width of the opening at `dy` above the springing.
float openingHalfWidth(const Bay &bay, float dy) {
    if (dy <= 0.0f) return bay.halfSpan;
    if (dy >= bay.rise) return 0.0f;
    const float a = bay.halfSpan;
    if (!bay.pointed) {
        return std::sqrt(std::max(0.0f, a * a - dy * dy));
    }
    // Two-centred pointed arch: the haunch circles sit at +/-c and have
    // radius R, so the intrados is x = sqrt(R^2 - y^2) - c.
    const float radius = (a * a + bay.rise * bay.rise) / (2.0f * a);
    const float c = radius - a;
    return std::max(0.0f, std::sqrt(std::max(0.0f,
                                           radius * radius - dy * dy)) - c);
}

treeimpostor::Solid boxSolid(const glm::vec3 &center, const glm::vec3 &half,
                             const glm::vec3 &color) {
    treeimpostor::Solid solid;
    solid.shape = treeimpostor::Solid::Shape::Box;
    solid.center = center;
    solid.halfExtents = half;
    solid.color = color;
    return solid;
}

// Four-sided pyramid roof for the ventilation lanterns.
ConvexPolyhedronMesh lanternRoofMesh() {
    ConvexPolyhedronMesh mesh;
    mesh.vertices = {
        {-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f},
        {0.5f, -0.5f, 0.5f},   {-0.5f, -0.5f, 0.5f},
        {0.0f, 0.5f, 0.0f},
    };
    mesh.faces = ConvexPolyhedronDistanceFunction::hullFaces(mesh.vertices);
    return mesh;
}

}  // namespace

void AquedutoAguasLivresModel::stamp(
    Octree &octree,
    Octree::OctreeNodeDataHandler &updateHandler,
    Octree::OctreeNodeDataHandler &deleteHandler,
    const glm::vec3 &base, float yawRadians) {
    const Simplifier simplifier(0.05f);
    const float c = std::cos(yawRadians);
    const float s = std::sin(yawRadians);
    const float yawDegrees = glm::degrees(yawRadians);
    auto toWorld = [&](const glm::vec3 &p) {
        return base + glm::vec3(c * p.x + s * p.z, p.y,
                                -s * p.x + c * p.z);
    };

    const Layout layout = buildLayout();

    const SimpleBrush ashlar(kAshlarLayer, glm::vec3(0.105f, 0.26f, 0.78f));
    const SimpleBrush plinthStone(kAshlarLayer,
                                  glm::vec3(0.100f, 0.34f, 0.56f));
    const SimpleBrush dressStone(kAshlarLayer,
                                 glm::vec3(0.105f, 0.18f, 0.88f));
    const SimpleBrush lanternStone(kAshlarLayer,
                                   glm::vec3(0.100f, 0.24f, 0.84f));
    const SimpleBrush roofStone(kAshlarLayer,
                                glm::vec3(0.085f, 0.30f, 0.62f));
    const SimpleBrush cutBrush(kAshlarLayer,
                               glm::vec3(0.100f, 0.30f, 0.60f));

    const TriplanarMappingPainter bodyPainter(glm::vec2(0.22f));
    const TriplanarMappingPainter dressPainter(glm::vec2(0.34f));
    const TriplanarMappingPainter finePainter(glm::vec2(0.55f));

    auto apply = [&](const SignedDistanceFunction &function,
                     const BrushPainter &brush,
                     const TextureCoordPainter &painter, float tile) {
        octree.apply(AddSignedDistanceOperation(), function, brush, painter,
                     tile, simplifier, updateHandler, deleteHandler);
    };
    auto cut = [&](const SignedDistanceFunction &function, float tile) {
        octree.apply(DeleteSignedDistanceOperation(), function, cutBrush,
                     bodyPainter, tile, simplifier, updateHandler,
                     deleteHandler);
    };
    auto addBox = [&](const glm::vec3 &localCenter, const glm::vec3 &half,
                      const BrushPainter &brush,
                      const TextureCoordPainter &painter, float tile) {
        const Transformation model(half, toWorld(localCenter), yawDegrees,
                                    0.0f, 0.0f);
        BoxDistanceFunction box(model, tile);
        apply(box, brush, painter, tile);
    };
    auto cutBox = [&](const glm::vec3 &localCenter, const glm::vec3 &half,
                      float tile) {
        const Transformation model(half, toWorld(localCenter), yawDegrees,
                                    0.0f, 0.0f);
        BoxDistanceFunction box(model, tile);
        cut(box, tile);
    };

    std::cout << "\tAquedutoAguasLivresModel: " << layout.bays.size()
              << " arches over " << kModelledLength << " m" << std::endl;

    // 1. Arch-head spandrels. Each head spans the full module (opening plus
    // half a pier on each side) so the arch cut always leaves masonry over
    // the pier faces.
    for (const Bay &bay : layout.bays) {
        const float height = kHeadTop - bay.springY;
        addBox(glm::vec3(bay.centerX, 0.5f * (bay.springY + kHeadTop), 0.0f),
               glm::vec3(bay.moduleHalf, 0.5f * height, kGalleryHalf),
               ashlar, bodyPainter, 1.5f);
    }

    // 2. Arch openings. Semicircular heads are one cylinder. Pointed heads
    // are two haunch cylinders, each clipped to its own half of the bay: the
    // lower half of a two-centred haunch circle lies inside the pier and must
    // not cut it.
    for (const Bay &bay : layout.bays) {
        if (!bay.pointed) {
            const Transformation model(
                glm::vec3(2.0f * bay.halfSpan, kCylinderHalfLength,
                          2.0f * bay.halfSpan),
                toWorld(glm::vec3(bay.centerX, bay.springY, 0.0f)),
                yawDegrees, 90.0f, 0.0f);
            CylinderDistanceFunction arch(model, 1.5f);
            cut(arch, 1.5f);
            continue;
        }

        const float a = bay.halfSpan;
        const float radius = (a * a + bay.rise * bay.rise) / (2.0f * a);
        const float offset = radius - a;
        for (int side : {-1, 1}) {
            // Left haunch (side -1) is the arc centred on +offset, clipped to
            // x <= centre; the right haunch mirrors it.
            const float arcCenterX =
                bay.centerX - static_cast<float>(side) * offset;
            const Transformation cylinderModel(
                glm::vec3(2.0f * radius, kCylinderHalfLength, 2.0f * radius),
                toWorld(glm::vec3(arcCenterX, bay.springY, 0.0f)),
                yawDegrees, 90.0f, 0.0f);
            CylinderDistanceFunction haunch(cylinderModel, 1.5f);

            const float clipBottom = bay.springY;
            const float clipTop = kHeadTop + 2.0f;
            const glm::vec3 clipHalf(bay.moduleHalf,
                                     0.5f * (clipTop - clipBottom),
                                     kGalleryHalf + 1.0f);
            const glm::vec3 clipCenter(
                bay.centerX +
                    0.5f * static_cast<float>(side) * bay.moduleHalf,
                0.5f * (clipTop + clipBottom), 0.0f);
            const Transformation clipModel(clipHalf, toWorld(clipCenter),
                                           yawDegrees, 0.0f, 0.0f);
            BoxDistanceFunction clip(clipModel, 1.5f);
            IntersectedDistanceFunction clippedHaunch(haunch, clip);
            cut(clippedHaunch, 1.5f);
        }
    }

    std::cout << "\tAquedutoAguasLivresModel: piers and plinths" << std::endl;

    // 3. Piers. Added after the cuts so no arch intrusion can nick them; they
    // overlap half of each adjacent head box and make the module continuous.
    for (const Pier &pier : layout.piers) {
        addBox(glm::vec3(pier.centerX, 0.5f * kHeadTop, 0.0f),
               glm::vec3(0.5f * kPierWidth, 0.5f * kHeadTop, kGalleryHalf),
               ashlar, bodyPainter, 2.0f);

        // Battered-looking base: a 1.2 m plinth and a 1.0 m base course.
        addBox(glm::vec3(pier.centerX, 0.6f, 0.0f),
               glm::vec3(0.5f * kPierWidth + 0.5f, 0.6f,
                         kGalleryHalf + 0.45f),
               plinthStone, bodyPainter, 1.5f);
        addBox(glm::vec3(pier.centerX, 1.7f, 0.0f),
               glm::vec3(0.5f * kPierWidth + 0.25f, 0.5f,
                         kGalleryHalf + 0.25f),
               plinthStone, bodyPainter, 1.5f);

        // Projecting impost string course at the lower adjacent springing.
        addBox(glm::vec3(pier.centerX, pier.springY, 0.0f),
               glm::vec3(0.5f * kPierWidth + 0.35f, 0.22f,
                         kGalleryHalf + 0.35f),
               dressStone, dressPainter, 1.2f);
    }

    // 4. End abutments: the real arcade continues beyond this representative
    // slice, so close both ends with a full-height block.
    for (int side : {-1, 1}) {
        addBox(glm::vec3(static_cast<float>(side) *
                             (layout.arcadeHalf + 0.5f * kAbutmentLength),
                         0.5f * kHeadTop, 0.0f),
               glm::vec3(0.5f * kAbutmentLength, 0.5f * kHeadTop,
                         kGalleryHalf + 0.5f),
               plinthStone, bodyPainter, 2.5f);
    }

    std::cout << "\tAquedutoAguasLivresModel: cornice, gallery and channel"
              << std::endl;

    // 5. Cornice, parapet/gallery and cap. The bottom band projects 0.4 m,
    // the main cornice 0.65 m; the 3.5 m gallery sits above them. Total top
    // is the documented 65.29 m walkway level.
    addBox(glm::vec3(0.0f, 62.15f, 0.0f),
           glm::vec3(layout.endX, 0.15f, kGalleryHalf + 0.40f),
           dressStone, dressPainter, 1.2f);
    addBox(glm::vec3(0.0f, 62.50f, 0.0f),
           glm::vec3(layout.endX, 0.20f, kGalleryHalf + 0.65f),
           dressStone, dressPainter, 1.2f);
    addBox(glm::vec3(0.0f, 63.85f, 0.0f),
           glm::vec3(layout.endX, 1.15f, kGalleryHalf),
           ashlar, bodyPainter, 2.0f);
    addBox(glm::vec3(0.0f, 65.145f, 0.0f),
           glm::vec3(layout.endX, 0.145f, kGalleryHalf + 0.20f),
           dressStone, dressPainter, 1.2f);

    // Open water channel: 1.5 m wide, 0.55 m deep, centred between the two
    // 1.0 m walkway/parapet strips. The cut runs past both abutments so the
    // trough is open at the slice ends.
    cutBox(glm::vec3(0.0f, kWalkwayY - 0.5f * kChannelDepth + 0.25f, 0.0f),
           glm::vec3(layout.endX + 0.5f, 0.5f * kChannelDepth + 0.25f,
                     0.5f * kChannelWidth),
           1.2f);

    std::cout << "\tAquedutoAguasLivresModel: ventilation lanterns"
              << std::endl;

    // 6. Four ventilation lanterns on the intervening piers, at the positions
    // visible in the photographs. They bridge the water channel as the real
    // lanterns do and carry a pyramidal stone cap.
    const ConvexPolyhedronMesh roofMesh = lanternRoofMesh();
    const float lanternX[] = {-135.93f, -48.93f, 48.93f, 135.93f};
    for (float x : lanternX) {
        addBox(glm::vec3(x, 65.47f, 0.0f),
               glm::vec3(1.40f, 0.18f, 1.40f),
               dressStone, dressPainter, 0.9f);
        addBox(glm::vec3(x, 66.50f, 0.0f),
               glm::vec3(1.00f, 0.85f, 1.00f),
               lanternStone, finePainter, 0.8f);
        addBox(glm::vec3(x, 67.475f, 0.0f),
               glm::vec3(1.15f, 0.125f, 1.15f),
               dressStone, dressPainter, 0.8f);

        // Open arched niche through the body (a rectangular cut reads as the
        // lantern opening at this scale and keeps the top beam solid).
        cutBox(glm::vec3(x, 66.40f, 0.0f),
               glm::vec3(0.35f, 0.55f, 1.2f), 0.7f);

        const Transformation roofModel(glm::vec3(2.30f, 0.90f, 2.30f),
                                       toWorld(glm::vec3(x, 68.05f, 0.0f)),
                                       yawDegrees, 0.0f, 0.0f);
        ConvexPolyhedronDistanceFunction roof(roofModel, 0.8f, roofMesh);
        apply(roof, roofStone, finePainter, 0.8f);
    }
}

std::vector<treeimpostor::Solid> AquedutoAguasLivresModel::impostorSolids() {
    const Layout layout = buildLayout();
    std::vector<treeimpostor::Solid> solids;
    solids.reserve(240);

    const glm::vec3 stone(0.73f, 0.68f, 0.57f);
    const glm::vec3 weathered(0.54f, 0.50f, 0.42f);
    const glm::vec3 dressed(0.81f, 0.76f, 0.64f);
    const glm::vec3 roof(0.48f, 0.44f, 0.37f);

    // Piers, plinths and the continuous cornice/gallery band.
    for (const Pier &pier : layout.piers) {
        solids.push_back(boxSolid(
            glm::vec3(pier.centerX, 0.5f * kHeadTop, 0.0f),
            glm::vec3(0.5f * kPierWidth, 0.5f * kHeadTop, kGalleryHalf),
            stone));
        solids.push_back(boxSolid(glm::vec3(pier.centerX, 0.6f, 0.0f),
                                  glm::vec3(0.5f * kPierWidth + 0.5f, 0.6f,
                                            kGalleryHalf + 0.45f),
                                  weathered));
    }
    for (int side : {-1, 1}) {
        solids.push_back(boxSolid(
            glm::vec3(static_cast<float>(side) *
                          (layout.arcadeHalf + 0.5f * kAbutmentLength),
                      0.5f * kHeadTop, 0.0f),
            glm::vec3(0.5f * kAbutmentLength, 0.5f * kHeadTop,
                      kGalleryHalf + 0.5f),
            stone));
    }
    solids.push_back(boxSolid(glm::vec3(0.0f, 62.50f, 0.0f),
                              glm::vec3(layout.endX, 0.50f,
                                        kGalleryHalf + 0.65f),
                              dressed));
    solids.push_back(boxSolid(glm::vec3(0.0f, 63.85f, 0.0f),
                              glm::vec3(layout.endX, 1.15f, kGalleryHalf),
                              stone));
    solids.push_back(boxSolid(glm::vec3(0.0f, 65.145f, 0.0f),
                              glm::vec3(layout.endX, 0.145f,
                                        kGalleryHalf + 0.20f),
                              dressed));

    // Spandrels: four stepped layers per haunch approximate the arch curve
    // while keeping the opening clear, then one solid block above the crown.
    // Only the box silhouette matters at impostor distance, so this is much
    // cheaper than mirroring every cut cylinder.
    constexpr int kLayers = 4;
    for (const Bay &bay : layout.bays) {
        const float crown = bay.springY + bay.rise;
        for (int layer = 0; layer < kLayers; ++layer) {
            const float t0 = static_cast<float>(layer) /
                             static_cast<float>(kLayers);
            const float t1 = static_cast<float>(layer + 1) /
                             static_cast<float>(kLayers);
            const float y0 = bay.springY + bay.rise * t0;
            const float y1 = bay.springY + bay.rise * t1;
            const float inner = std::max(
                openingHalfWidth(bay, 0.5f * (y0 + y1) - bay.springY), 0.02f);
            const float outer = bay.moduleHalf;
            const float halfX = 0.5f * (outer - inner);
            const float centerX = inner + halfX;
            for (int side : {-1, 1}) {
                solids.push_back(boxSolid(
                    glm::vec3(bay.centerX + static_cast<float>(side) * centerX,
                              0.5f * (y0 + y1), 0.0f),
                    glm::vec3(halfX, 0.5f * (y1 - y0), kGalleryHalf),
                    stone));
            }
        }
        solids.push_back(boxSolid(glm::vec3(bay.centerX,
                                            0.5f * (crown + kHeadTop), 0.0f),
                                  glm::vec3(bay.moduleHalf,
                                            0.5f * (kHeadTop - crown),
                                            kGalleryHalf),
                                  stone));
    }

    // Ventilation lanterns: stepped boxes approximate the pyramid caps.
    const float lanternX[] = {-135.93f, -48.93f, 48.93f, 135.93f};
    for (float x : lanternX) {
        solids.push_back(boxSolid(glm::vec3(x, 65.47f, 0.0f),
                                  glm::vec3(1.40f, 0.18f, 1.40f), dressed));
        solids.push_back(boxSolid(glm::vec3(x, 66.50f, 0.0f),
                                  glm::vec3(1.00f, 0.85f, 1.00f), stone));
        solids.push_back(boxSolid(glm::vec3(x, 67.475f, 0.0f),
                                  glm::vec3(1.15f, 0.125f, 1.15f), dressed));
        solids.push_back(boxSolid(glm::vec3(x, 67.72f, 0.0f),
                                  glm::vec3(1.05f, 0.12f, 1.05f), roof));
        solids.push_back(boxSolid(glm::vec3(x, 67.96f, 0.0f),
                                  glm::vec3(0.72f, 0.12f, 0.72f), roof));
        solids.push_back(boxSolid(glm::vec3(x, 68.20f, 0.0f),
                                  glm::vec3(0.38f, 0.12f, 0.38f), roof));
        solids.push_back(boxSolid(glm::vec3(x, 68.42f, 0.0f),
                                  glm::vec3(0.10f, 0.08f, 0.10f), dressed));
    }

    return solids;
}
