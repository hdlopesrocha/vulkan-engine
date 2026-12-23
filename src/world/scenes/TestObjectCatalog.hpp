#pragma once

#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>

#include "src/world/scenes/Scene.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/world/scenes/TestShapeMaterials.hpp"
#include <array>
#include "src/core/types/TestTextConfig.hpp"
#include "src/geometry/text/FontFace.hpp"
#include "src/geometry/text/GlyphDistanceFunction.hpp"
#include "src/geometry/text/GlyphProfile2D.hpp"
#include "src/core/types/TestShape.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/octree/Octree.hpp"

// math types
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"

// SDF primitives
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/OctahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/PyramidDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TetrahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/DodecahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/IcosahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/StarTetrahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/StarOctahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/StarDodecahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/StarIcosahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/StarHexahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/ConeDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TriangularPrismDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/HexagonalPrismDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/PrismDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CappedTorusDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/ChainLinkDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/Vesica2DDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RevolvedVesicaDistanceFunction.hpp"

// SDF constructions
#include "src/geometry/sdf/operations/SweepSignedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/InterpolatedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/TwistDistanceFunction.hpp"
#include "src/geometry/sdf/operations/BendDistanceFunction.hpp"
#include "src/geometry/sdf/operations/ExtrudeDistanceFunction.hpp"
#include "src/geometry/sdf/operations/RevolveDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/Circle2DDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/Box2DDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/composition/CompositeBrush.hpp"
#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"
#include "src/geometry/sdf/composition/CompositeBrushSdf.hpp"
#include "src/geometry/sdf/composition/CompositeOperationType.hpp"
#include "src/geometry/sdf/composition/CompositePrimitive.hpp"
#include "src/geometry/sdf/effects/PerlinDistortDistanceEffect.hpp"
#include "src/geometry/sdf/effects/PerlinCarveDistanceEffect.hpp"
#include "src/geometry/sdf/effects/RidgedNoiseDistortDistanceEffect.hpp"
#include "src/geometry/sdf/effects/RidgedNoiseCarveDistanceEffect.hpp"
#include "src/geometry/sdf/effects/SineDistortDistanceEffect.hpp"
#include "src/geometry/sdf/effects/VoronoiCarveDistanceEffect.hpp"
#include "src/geometry/sdf/effects/RockChopDistanceEffect.hpp"
#include "src/geometry/sdf/primitives/SvgShape.hpp"
#include "src/geometry/sdf/primitives/SvgPolygonDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/ObjDistanceFunction.hpp"

// Procedural tree (space colonization -> tapered-capsule branches).
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreePresets.hpp"
#include "src/world/trees/TreeShapeCatalog.hpp"

#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/brush/SvgBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/brushes/textureCoordinates/ProjectionXMappingPainter.hpp"
#include "src/geometry/brushes/textureCoordinates/ProjectionYMappingPainter.hpp"
#include "src/geometry/brushes/textureCoordinates/ProjectionZMappingPainter.hpp"
#include "src/geometry/brushes/textureCoordinates/AngularMappingPainter.hpp"

// Catalogue of procedural test objects shared by HeightmapIslandTerrain (full
// catalogue grid) and the Test scene document (one selected shape at the origin).
// It is a data/helper base, not a SceneContentBuilder.
class TestObjectCatalog {
public:
    // Identity effect parameters: brightness/contrast are passed explicitly so
    // the test-catalogue effects show their raw shape without an extra
    // brightness shift or contrast scale. The offset is also neutral.
    static constexpr float kEffectBrightness = 0.0f;
    static constexpr float kEffectContrast = 1.0f;
    inline static const glm::vec3 kEffectOffset{0.0f};

    // angle=0.95 (cos≈18°): normals within 18° → flat surface → full distance tolerance.
    // distance=0.2: flat patches may have up to 20% cube-size SDF error (curved gets 10%).
    Simplifier simplifier = Simplifier(0.05f);
    // Triplanar UV scale stamped onto catalogue geometry. Default 1.0 follows
    // the real-world one-cycle-per-metre convention; Main's
    // HeightmapIslandTerrain explicitly sets 0.01 for its historical 100 m
    // cycle.
    float painterScale = 1.0f;
    void setPainterScale(float scale) {
        if (std::isfinite(scale) && scale > 0.0f) painterScale = scale;
    }
    TriplanarMappingPainter triplanarPainter() const {
        return TriplanarMappingPainter(glm::vec2(painterScale));
    }
    // First dedicated Normal-blended VideoSphere material (video slot 0); the
    // three sphere shapes use videoBrushIndex + 0/1/2.
    int videoBrushIndex = -1;
    void setVideoBrushIndex(int index) { videoBrushIndex = index; }
    // Brush index of the solid-layer cube demonstrating SdfGiven coordinates.
    int sdfGivenBrushIndex = -1;
    void setSdfGivenBrushIndex(int index) { sdfGivenBrushIndex = index; }
    // Brush index bound to the shared Grass/Sand TextureMaterialMixer.
    int textureMixerBrushIndex = -1;
    void setTextureMixerBrushIndex(int index) { textureMixerBrushIndex = index; }
    // Per-role Test-scene material picks (loaded or MSB-procedural brush).
    std::array<int, 2> materialBrushes{
        kNoTestMaterialOverride, kNoTestMaterialOverride};
    void setMaterialBrushes(const std::array<int, 2>& brushes) {
        materialBrushes = brushes;
    }
    int materialBrush(int role, int defaultBrush) const {
        if (role >= 0 && role < 2 &&
            materialBrushes[static_cast<size_t>(role)] != kNoTestMaterialOverride)
            return materialBrushes[static_cast<size_t>(role)];
        return defaultBrush;
    }
    // Live tree-generation inputs, snapshotted from the UI before the content
    // build (test scene only; ignored by the other catalogue entries).
    tree::TreeParameters treeParams;
    void setTreeParams(const tree::TreeParameters& params) { treeParams = params; }
    // Single-glyph inputs for TestShape::Text (font/character/dimensions).
    TestTextConfig testText;
    void setTextConfig(const TestTextConfig& config) { testText = config; }
    TestObjectCatalog() = default;
    ~TestObjectCatalog() = default;


    // Full world extent of one test shape and its framing grid spacing.
    inline static const glm::vec3 kObjectSize{128.0f, 128.0f, 128.0f};
    inline static const glm::vec3 kObjectMargin{32.0f, 32.0f, 32.0f};
    inline static const glm::vec3 kObjectGridOrigin{0.0f, 256.0f, 0.0f};
    static constexpr int kTileSize = 8;

    // Optional viewer transform for the Procedural Texture Lab (scale and
    // Euler rotation in degrees). Defaults keep every existing catalogue
    // layout bit-identical.
    glm::vec3 catalogObjectScale{1.0f, 1.0f, 1.0f};
    glm::vec3 catalogObjectRotationDeg{0.0f, 0.0f, 0.0f};
    void setCatalogObjectTransform(const glm::vec3& scale,
                                   const glm::vec3& rotationDeg) {
        catalogObjectScale = glm::max(scale, glm::vec3(0.05f));
        catalogObjectRotationDeg = rotationDeg;
    }

    // Grid placement of the catalogue entries: 4 per row along X, rows along
    // Z, and a new Y layer every 16 entries. `size` is the full object extent;
    // `margin` is the gap between grid cells.
    glm::vec3 getCenter(TestShape shape, const glm::vec3& testObjectOrigin, const glm::vec3& size, const glm::vec3& margin) {
        // Arrange the catalogue on a cubic grid: `elementsPerRow` cells per
        // edge, filling X fastest, then Z, then stacking the layers along Y.
        const int elementsPerRow = 4;
        const int shIndex = static_cast<int>(shape);
        const float x = static_cast<float>(shIndex % elementsPerRow);
        const float z = static_cast<float>((shIndex / elementsPerRow) % elementsPerRow);
        const float y = static_cast<float>(shIndex / (elementsPerRow * elementsPerRow));
        const glm::vec3 step = margin + size;
        return testObjectOrigin + step * glm::vec3(x, y, z);
    }


    // Build one extruded glyph from the existing font-to-SDF subsystem and
    // stamp it into the octree exactly like the other TestShapes. The glyph
    // keeps its own SDF and tight AABB; no triangle mesh or parallel font path
    // is introduced.
    void applyTextGlyph(
        const glm::vec3& center,
        Octree& opaqueLayer,
        Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
        Octree::OctreeNodeDataHandler& opaqueDeleteHandler
    ) {
        if (testText.character.empty()) {
            std::cerr << "\ttext glyph skipped: empty character\n";
            return;
        }
        text::FontFace font;
        std::string error;
        if (!font.load(testText.fontPath, error)) {
            std::cerr << "\ttext glyph skipped: " << error << "\n";
            return;
        }

        std::vector<text::ShapedGlyph> shaped;
        if (!font.shapeLine(testText.character, shaped, error)) {
            std::cerr << "\ttext glyph skipped: " << error << "\n";
            return;
        }
        text::GlyphOutline outline;
        glm::vec2 outlineCenter{0.0f};
        uint32_t glyphId = 0;
        for (const text::ShapedGlyph& glyph : shaped) {
            if (glyph.glyphId == 0u) continue; // .notdef
            if (font.glyphOutline(glyph.glyphId, outline, error) &&
                !outline.empty()) {
                glyphId = glyph.glyphId;
                outlineCenter = outline.center();
                break;
            }
        }
        if (glyphId == 0u) {
            std::cerr << "\ttext glyph skipped: no vector outline for '"
                      << testText.character << "'\n";
            return;
        }

        const glm::vec2 half = outline.halfExtent();
        const float naturalHeight = std::max(half.y * 2.0f, 1.0e-4f);
        const float naturalWidth = std::max(half.x * 2.0f, 1.0e-4f);
        const float height = std::max(testText.heightMeters, 0.01f);
        const float uniform = height / naturalHeight;
        // width=0 preserves the font's natural aspect; a positive width is an
        // explicit horizontal stretch. Both are actual glyph bounding-box
        // dimensions in metres.
        float xStretch = 1.0f;
        if (testText.widthMeters > 0.0f) {
            xStretch = testText.widthMeters / (naturalWidth * uniform);
            xStretch = std::clamp(xStretch, 1.0e-3f, 1.0e3f);
        }
        const float depth = std::max(testText.depthMeters, 0.01f);
        // Local Z maps [-1,1] onto the requested full depth, so depth stays
        // independent of the horizontal/vertical glyph scale.
        const Transformation model(
            glm::vec3(uniform * xStretch, uniform, depth * 0.5f), center,
            0.0f, 0.0f, 0.0f);
        // A glyph needs more detail than the generic 8 m test tile, but the
        // octree surface cost grows as 1/tile². Target ~20 cells across the
        // glyph height, clamped to 0.05..8 m: enough for counters/holes while
        // a very small requested glyph still gets resolvable cells.
        const float textTile = std::clamp(height / 20.0f, 0.05f,
                                          static_cast<float>(kTileSize));
        auto outlinePtr = std::make_shared<text::GlyphOutline>(std::move(outline));
        // No bias padding: the glyph AABB is already the exact rotated
        // outline extent plus the requested extrusion depth.
        text::GlyphDistanceFunction function(outlinePtr, outlineCenter, model,
                                             1.0f, 0.0f);

        const glm::vec3 extent = function.bounds().getLength();
        std::cout << "\topaqueLayer.add(text glyph '" << testText.character
                  << "' id=" << glyphId << " bounds=" << extent.x << "x"
                  << extent.y << "x" << extent.z << " m)" << std::endl;
        opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)),
                          triplanarPainter(), textTile, simplifier,
                          opaqueUpdateHandler, opaqueDeleteHandler);
    }

    // Revolve the font glyph "X" around its local vertical axis. The 2D
    // profile is the glyph's centered em outline (GlyphProfile2D); profile
    // radial x samples the right half of the symmetric X, and the model scale
    // maps the glyph box onto the 128 m catalogue object.
    void applyRevolveX(
        const glm::vec3& center,
        Octree& opaqueLayer,
        Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
        Octree::OctreeNodeDataHandler& opaqueDeleteHandler
    ) {
        text::FontFace font;
        std::string error;
        if (!font.load(testText.fontPath, error)) {
            std::cerr << "\trevolved text glyph skipped: " << error << "\n";
            return;
        }
        std::vector<text::ShapedGlyph> shaped;
        if (!font.shapeLine("X", shaped, error)) {
            std::cerr << "\trevolved text glyph skipped: " << error << "\n";
            return;
        }
        text::GlyphOutline outline;
        glm::vec2 outlineCenter{0.0f};
        uint32_t glyphId = 0;
        for (const text::ShapedGlyph& glyph : shaped) {
            if (glyph.glyphId == 0u) continue;
            if (font.glyphOutline(glyph.glyphId, outline, error) &&
                !outline.empty()) {
                glyphId = glyph.glyphId;
                outlineCenter = outline.center();
                break;
            }
        }
        if (glyphId == 0u) {
            std::cerr << "\trevolved text glyph skipped: no vector outline for 'X'\n";
            return;
        }

        auto outlinePtr = std::make_shared<text::GlyphOutline>(std::move(outline));
        auto profile = std::make_shared<text::GlyphProfile2D>(outlinePtr, outlineCenter);
        const glm::vec2 half = outlinePtr->halfExtent();
        const float hx = std::max(half.x, 1.0e-4f);
        const float hy = std::max(half.y, 1.0e-4f);
        // scale.x maps the radial profile coordinate, scale.y the axial one;
        // keep the glyph's natural aspect ratio and fit its tallest axis into
        // the catalogue box.
        const float glyphScale = std::min((kObjectSize.x * 0.5f) / hx,
                                          (kObjectSize.y * 0.5f) / hy);
        const Transformation revolveModel(
            glm::vec3(glyphScale, glyphScale, 1.0f),
            center, 0.0f, 0.0f, 0.0f);
        const float tile = static_cast<float>(kTileSize) * 0.5f;
        RevolveDistanceFunction function(profile, revolveModel, tile,
                                         glm::vec3(0.0f, 1.0f, 0.0f));
        std::cout << "\topaqueLayer.add(revolved text glyph 'X' id=" << glyphId
                  << ")" << std::endl;
        opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 11)),
                          triplanarPainter(), tile, simplifier,
                          opaqueUpdateHandler, opaqueDeleteHandler);
    }

    // Apply one catalogue entry. All test objects share the same grid layout
    // (getCenter()); the material and SDF primitive differ per shape.
    void applyTestObjectAt(
        TestShape shape,
        const glm::vec3& center,
        Octree& opaqueLayer,
        Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
        Octree::OctreeNodeDataHandler& opaqueDeleteHandler,
        Octree& videoLayer,
        Octree::OctreeNodeDataHandler& videoUpdateHandler,
        Octree::OctreeNodeDataHandler& videoDeleteHandler
    ) {
        const int tileSize = kTileSize;
        const glm::vec3 objectSize = kObjectSize * catalogObjectScale;
        const float noisePeriod = 10.0f*tileSize;
        const float noiseFreq = 1.0f/noisePeriod;
        const float noiseAmp = tileSize*2.0f;
        // The Voronoi carve evaluates the nearest-cell-feature distance (F1)
        // in units of its cell size. The shared noisePeriod is a Perlin
        // period (10 * tileSize = 80): on the 128-unit test object it spans
        // barely one cell, so the carve collapsed into a single smooth bulge
        // and the shapes read as an ordinary sphere. Give the Voronoi effect
        // its own cell size (~4 cells across the object) so the cell walls
        // and the inverse pits are actually visible.
        const float voronoiCellSize = tileSize*4.0f;
        // Rock test shape: a cube chopped by a position-seeded set of planes.
        const float rockNoiseAmp = tileSize*0.5f;
        const float rockNoiseFreq = 1.0f/(tileSize*2.5f);
        const float rockSmoothRadius = tileSize*0.3f;
        const float rockCutInset = 0.22f;
        const int rockCutCount = 12;

        Transformation model = Transformation(objectSize*0.5f, center,
            catalogObjectRotationDeg.x, catalogObjectRotationDeg.y,
            catalogObjectRotationDeg.z);

        switch (shape) {
            case TestShape::Cube: {
                std::cout << "\topaqueLayer.add(cube)" << std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(materialBrush(0, 7)),
                                  triplanarPainter(), tileSize, simplifier,
                                  opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Tetrahedron: {
                std::cout << "\topaqueLayer.add(tetrahedron)"<< std::endl;
                TetrahedronDistanceFunction function = TetrahedronDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Octrahedron: {
                std::cout << "\topaqueLayer.add(octahedron)"<< std::endl;
                OctahedronDistanceFunction function = OctahedronDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Pyramid: {
                std::cout << "\topaqueLayer.add(pyramid)"<< std::endl;
                PyramidDistanceFunction function = PyramidDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Torus: {
                std::cout << "\topaqueLayer.add(torus)"<< std::endl;
                TorusDistanceFunction function = TorusDistanceFunction(glm::vec2(0.5, 0.25), model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 3)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Cone: {
                std::cout << "\topaqueLayer.add(cone)"<< std::endl;
                ConeDistanceFunction function = ConeDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Cylinder: {
                std::cout << "\topaqueLayer.add(cylinder)"<< std::endl;
                CylinderDistanceFunction function = CylinderDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 4)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::TaperedCylinder: {
                std::cout << "\topaqueLayer.add(taperedCylinder)"<< std::endl;
                TaperedCylinderDistanceFunction function(0.25f, 0.5f, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 11)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::TaperedCapsule: {
                std::cout << "\topaqueLayer.add(taperedCapsule)"<< std::endl;
                TaperedCapsuleDistanceFunction function(
                    glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 0.5f, 0.25f,
                    model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 11)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Mirror: {
                std::cout << "\topaqueLayer.add(mirror)"<< std::endl;
                glm::vec3 len = glm::vec3(objectSize.x*0.125f, objectSize.y, objectSize.z);
                BoundingBox mirror(center - len * 0.5f, center + len * 0.5f);
                Transformation customModel = Transformation(mirror, 0.0f, 0.0f, 0.0f);
                BoxDistanceFunction function = BoxDistanceFunction(customModel, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 6)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::PerlinDistort: {
                std::cout << "\topaqueLayer.add(perlinDistort)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                PerlinDistortDistanceEffect distortedFunction = PerlinDistortDistanceEffect(function, noiseAmp, noiseFreq, kEffectOffset, kEffectBrightness, kEffectContrast, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), distortedFunction, SimpleBrush(materialBrush(0, 15)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::PerlinCarve: {
                std::cout << "\topaqueLayer.add(perlinCarve)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                PerlinCarveDistanceEffect carvedFunction = PerlinCarveDistanceEffect(function, noiseAmp, noiseFreq, kEffectOffset, kEffectBrightness, kEffectContrast, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), carvedFunction, SimpleBrush(materialBrush(0, 15)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::RidgedNoiseDistort: {
                std::cout << "\topaqueLayer.add(ridgedNoiseDistort)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                RidgedNoiseDistortDistanceEffect distortedFunction = RidgedNoiseDistortDistanceEffect(function, noiseAmp, noiseFreq, kEffectOffset, kEffectBrightness, kEffectContrast, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), distortedFunction, SimpleBrush(materialBrush(0, 15)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::RidgedNoiseCarve: {
                std::cout << "\topaqueLayer.add(ridgedNoiseCarve)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                // Only the sharp ridge crests carve into the sphere; the
                // shared brush default (0.1) would keep almost the whole
                // normalized ridge field and read as a uniform roughening.
                RidgedNoiseCarveDistanceEffect carvedFunction = RidgedNoiseCarveDistanceEffect(function, noiseAmp, noiseFreq, kEffectOffset, kEffectBrightness, kEffectContrast, model, tileSize);
                carvedFunction.threshold = 0.45f;
                opaqueLayer.apply(AddSignedDistanceOperation(), carvedFunction, SimpleBrush(materialBrush(0, 15)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::SineDistort: {
                std::cout << "\topaqueLayer.add(sineDistort)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                SineDistortDistanceEffect carvedFunction = SineDistortDistanceEffect(function, noiseAmp, noiseFreq, kEffectOffset, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), carvedFunction, SimpleBrush(materialBrush(0, 15)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::VoronoiDistort: {
                std::cout << "\topaqueLayer.add(voronoiDistort)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                VoronoiCarveDistanceEffect distortFunction = VoronoiCarveDistanceEffect(function, noiseAmp, voronoiCellSize, kEffectOffset, kEffectBrightness, kEffectContrast, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), distortFunction, SimpleBrush(materialBrush(0, 15)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::VoronoiDistortInverse: {
                std::cout << "\topaqueLayer.add(voronoiDistortInverse)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                VoronoiCarveDistanceEffect distortFunction = VoronoiCarveDistanceEffect(function, noiseAmp, voronoiCellSize, kEffectOffset, kEffectBrightness, -kEffectContrast, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), distortFunction, SimpleBrush(materialBrush(0, 15)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::SvgExtrusion: {
                std::cout << "\topaqueLayer.add(svg extrusion \u2229 box)" << std::endl;
                SvgShape svgShape;
                std::string svgError;
                std::string svgResolved;
                if (SvgShape::loadFromFileResolved("assets/svg/test_logo.svg", svgShape, svgError, &svgResolved)) {
                    auto svgShapePtr = std::make_shared<const SvgShape>(std::move(svgShape));
                    std::cout << "\t\tsvg '" << svgResolved << "': " << svgShapePtr->contours.size()
                              << " contours" << std::endl;
                    SvgPolygonDistanceFunction function(svgShapePtr, model, tileSize);
                    SvgBrush brush(materialBrush(0, 15), glm::vec3(0.0f, 0.5f, 0.5f));
                    opaqueLayer.apply(AddSignedDistanceOperation(), function, brush, triplanarPainter(),
                                      tileSize * 0.5f, simplifier, opaqueUpdateHandler,
                                      opaqueDeleteHandler);
                } else {
                    std::cerr << "\tsvg brush skipped: " << svgError << std::endl;
                }
                break;
            }
            case TestShape::SdfGivenCube: {
                const int sdfBrush = materialBrush(0, sdfGivenBrushIndex);
                if (isValidBrush(sdfBrush)) {
                std::cout << "\topaqueLayer.add(sdfGiven cube)" << std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(sdfBrush), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                }
                break;
            }

            case TestShape::VideoCube: {
                // No octree geometry: VideoRenderer's analytic displaced-box
                // pass is the only draw. It preserves the original 128 m
                // catalogue box, Screen-blended material and video slot 0.
                std::cout << "\tvideo cube (dedicated video raymarch pass)"
                          << std::endl;
                break;
            }
            case TestShape::SweptOctrahedron: {
                std::cout << "\topaqueLayer.add(swept octahedron)"<< std::endl;
                glm::vec3 centerB = center + glm::vec3(0.0f, objectSize.y, 0.0f);
                Transformation modelB = Transformation(objectSize * 0.125f, centerB, 45, 0, 0);
                Transformation sweepModel = Transformation(objectSize*0.5f, (center + centerB) * 0.5f, 0, 0, 0);
                OctahedronDistanceFunction fn1(model, tileSize);
                OctahedronDistanceFunction fn2(modelB, tileSize);
                SweepSignedDistanceFunction<OctahedronDistanceFunction> sweepFn(fn1, fn2, sweepModel, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), sweepFn, SimpleBrush(materialBrush(0, 16)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::DirectionalSphereTriangles:
            case TestShape::DirectionalSphereHexagons:
            case TestShape::DirectionalSpherePerlin:
            case TestShape::DirectionalSphereVoronoi:
            case TestShape::DirectionalSphereTetrahedron:
            case TestShape::DirectionalSphereCube:
            case TestShape::DirectionalSphereOctahedron:
            case TestShape::DirectionalSphereDodecahedron:
            case TestShape::DirectionalSphereIcosahedron:
            case TestShape::DirectionalSphereRidged: {
                const int patternIndex = static_cast<int>(shape) -
                    static_cast<int>(TestShape::DirectionalSphereTriangles);
                static const char* patternLabels[] = {
                    "triangles", "hexagons", "perlin", "voronoi",
                    "tetrahedron", "cube", "octahedron", "dodecahedron",
                    "icosahedron", "ridged noise"
                };
                // Pattern materials are laid out in secondary_sdf id order
                // (id 1 at slot 0). The catalogue only has entries for these
                // ten ids, so map explicitly instead of assuming the enum is
                // contiguous with the full pattern list.
                static const int patternIds[] = {
                    secondary_sdf::kTriangles, secondary_sdf::kHexagons,
                    secondary_sdf::kPerlin, secondary_sdf::kVoronoi,
                    secondary_sdf::kTetrahedron, secondary_sdf::kCube,
                    secondary_sdf::kOctahedron, secondary_sdf::kDodecahedron,
                    secondary_sdf::kIcosahedron, secondary_sdf::kRidgedNoise
                };
                static_assert(
                    sizeof(patternIds) / sizeof(patternIds[0]) ==
                        static_cast<size_t>(TestShape::DirectionalSphereRidged) -
                            static_cast<size_t>(TestShape::DirectionalSphereTriangles) + 1,
                    "directional-sphere pattern map must cover the enum group");
                static_assert(
                    sizeof(patternLabels) / sizeof(patternLabels[0]) ==
                        sizeof(patternIds) / sizeof(patternIds[0]),
                    "directional-sphere labels must match the pattern map");
                std::cout << "\topaqueLayer.add(directional sphere, "
                          << patternLabels[patternIndex] << ")" << std::endl;

                Transformation trailModel(objectSize * 0.5f, center, 0.0f, 0.0f, 0.0f);
                SphereDistanceFunction trail(trailModel, static_cast<float>(tileSize));
                // Dedicated pattern materials (the first fourteen slots after
                // the app-only video/demo materials) are configured in the
                // shared scene material table. Every pattern, including the
                // animated Voronoi cells and ridged noise, is evaluated live
                // on the GPU; the octree stores only the base swept sphere.
                const int patternMaterial =
                    static_cast<int>(scenePatternMaterialBase()) +
                    patternIds[patternIndex] - 1;
                const int chosenPatternBrush =
                    materialBrushes[0] != kNoTestMaterialOverride
                        ? materialBrushes[0] : patternMaterial;
                opaqueLayer.apply(AddSignedDistanceOperation(), trail,
                                  SimpleBrush(chosenPatternBrush), triplanarPainter(),
                                  static_cast<float>(tileSize), simplifier,
                                  opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::CubeProjectionX: {
                std::cout << "\topaqueLayer.add(cube projection X)"<< std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), ProjectionXMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::CubeProjectionY: {
                std::cout << "\topaqueLayer.add(cube projection Y)"<< std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), ProjectionYMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::CubeProjectionZ: {
                std::cout << "\topaqueLayer.add(cube projection Z)"<< std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), ProjectionZMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::CubeAngular: {
                std::cout << "\topaqueLayer.add(cube angular)"<< std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), AngularMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Interpolation: {
                std::cout << "\topaqueLayer.add(interpolation octahedron <-> cube t=0.5)" << std::endl;
                OctahedronDistanceFunction source(model, tileSize);
                BoxDistanceFunction target(model, tileSize);
                InterpolatedDistanceFunction mixed(source, target, 0.5f, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), mixed, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::ObjMesh: {
                std::cout << "\topaqueLayer.add(obj mesh assets/models/bunny.obj)" << std::endl;
                // Texture coordinates from the OBJ are ignored; the brush uses
                // triplanar mapping like every other catalogue entry.
                ObjDistanceFunction function("assets/models/bunny.obj", model, tileSize);
                if (!function.empty()) {
                    opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                }
                break;
            }
            case TestShape::Twist: {
                std::cout << "\topaqueLayer.add(twisted cube)" << std::endl;
                // A cube 3/4 of the catalogue box, twisted half a turn over
                // its full height around its vertical center axis.
                const float halfExtent = objectSize.x * 0.375f;
                Transformation twistCubeModel(
                    glm::vec3(halfExtent), center, 0, 0, 0);
                BoxDistanceFunction base(twistCubeModel, tileSize);
                const float fullHeight = 2.0f * halfExtent;
                TwistDistanceFunction function(
                    base, glm::radians(180.0f) / fullHeight, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(materialBrush(0, 7)), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::Bend: {
                std::cout << "\topaqueLayer.add(bend box)" << std::endl;
                Transformation bendBoxModel(
                    glm::vec3(objectSize.x * 0.5f, objectSize.y * 0.15f,
                              objectSize.z * 0.15f),
                    center, 0, 0, 0);
                BoxDistanceFunction base(bendBoxModel, tileSize);
                // 120 degrees of bend across the long X axis.
                BendDistanceFunction function(
                    base, glm::radians(120.0f) / objectSize.x, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(materialBrush(0, 7)), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::Extrude: {
                std::cout << "\topaqueLayer.add(extruded circle)" << std::endl;
                auto profile = std::make_shared<Circle2DDistanceFunction>(1.0f);
                Transformation extrusionModel(
                    glm::vec3(objectSize.x * 0.35f, objectSize.z * 0.35f,
                              objectSize.y * 0.4f),
                    center, 0, 0, 0);
                ExtrudeDistanceFunction function(profile, extrusionModel, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(materialBrush(0, 11)), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::Revolve: {
                std::cout << "\topaqueLayer.add(revolved tube profile)" << std::endl;
                // Profile: a radial/axial box -> a thick tube when revolved.
                auto profile = std::make_shared<Box2DDistanceFunction>(
                    glm::vec2(0.60f, 0.0f), glm::vec2(0.25f, 0.40f));
                Transformation revolveModel(
                    glm::vec3(objectSize.x * 0.5f, objectSize.y * 0.5f, 1.0f),
                    center, 0, 0, 0);
                RevolveDistanceFunction function(profile, revolveModel, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(materialBrush(0, 11)), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::RevolveX: {
                applyRevolveX(center, opaqueLayer, opaqueUpdateHandler,
                              opaqueDeleteHandler);
                break;
            }
            case TestShape::RevolvedVesica: {
                std::cout << "\topaqueLayer.add(revolved vesica)" << std::endl;
                const Transformation revolveModel(
                    glm::vec3(objectSize.x * 0.5f, objectSize.y * 0.5f, 1.0f),
                    center, 0, 0, 0);
                RevolvedVesicaDistanceFunction function(
                    1.0f, 0.5f, revolveModel, tileSize,
                    glm::vec3(0.0f, 1.0f, 0.0f));
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(materialBrush(0, 11)), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::TriangularPrism: {
                std::cout << "\topaqueLayer.add(triangular prism)" << std::endl;
                TriangularPrismDistanceFunction function(
                    1.0f, 1.0f, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(materialBrush(0, 7)), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::HexagonalPrism: {
                std::cout << "\topaqueLayer.add(hexagonal prism)" << std::endl;
                HexagonalPrismDistanceFunction function(
                    1.0f, 1.0f, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(materialBrush(0, 4)), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::CappedTorus: {
                std::cout << "\topaqueLayer.add(capped torus)" << std::endl;
                CappedTorusDistanceFunction function(
                    glm::vec2(0.5f, 0.2f), glm::radians(270.0f), model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(materialBrush(0, 11)), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::ChainLink: {
                std::cout << "\topaqueLayer.add(chain link)" << std::endl;
                ChainLinkDistanceFunction function(
                    0.42f, 0.28f, 0.16f, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(materialBrush(0, 7)), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::Prism3:
            case TestShape::Prism4:
            case TestShape::Prism5:
            case TestShape::Prism6:
            case TestShape::Prism7:
            case TestShape::Prism8:
            case TestShape::Prism9:
            case TestShape::Prism10: {
                const int sides = 3 + (static_cast<int>(shape) -
                                       static_cast<int>(TestShape::Prism3));
                std::cout << "\topaqueLayer.add(prism N=" << sides << ")" << std::endl;
                PrismDistanceFunction function(
                    sides, 1.0f, 1.0f, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(materialBrush(0, 7)), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::Rock: {
                std::cout << "\topaqueLayer.add(rock)" << std::endl;
                // Any base SDF can be chopped; the catalogue uses a cube so
                // the cuts are easy to read. The effect seeds its plane set
                // and noise offset from the stamp position, so a catalogue
                // grid produces a different rock in every cell.
                BoxDistanceFunction function(model, tileSize);
                RockChopDistanceEffect rock(function, rockNoiseAmp,
                                            rockNoiseFreq, rockSmoothRadius,
                                            rockCutCount, rockCutInset, model,
                                            tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), rock,
                                  SimpleBrush(materialBrush(0, 7)), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::GeneratedTree:
            case TestShape::TreePaper3a:
            case TestShape::TreePaper3b:
            case TestShape::TreePaper3c:
            case TestShape::TreePaper3d:
            case TestShape::ShrubPaper4a:
            case TestShape::ShrubPaper4b:
            case TestShape::TreePaper5a:
            case TestShape::TreePaper5b:
            case TestShape::TreePaper6a:
            case TestShape::TreePaper6b:
            case TestShape::ShrubPaper7:
            case TestShape::TreePaper8:
            case TestShape::TreePaper9:
            case TestShape::TreePaper12:
            case TestShape::TreeCorkYoung:
            case TestShape::TreeCorkMiddleAged:
            case TestShape::TreeCorkOld: {
                // The skeleton is generated in normalized space (root at the
                // origin, ~2 units tall). Anchor the root at the bottom face
                // of the 128-unit test box so the crown grows through the
                // whole object and the default framing shows the full tree.
                const tree::TreePreset preset = treePresetForShape(shape);
                tree::TreeParameters params = treeParams;
                if (preset != tree::TreePreset::Count &&
                    params == tree::TreeParameters{}) {
                    // Catalogue used outside the app (or a tab without a
                    // snapshot): fall back to the archetype's parameters.
                    params = tree::treePresetParameters(preset);
                }
                std::cout << "\topaqueLayer.add(generated tree: "
                          << kTestShapeNames[static_cast<size_t>(shape)] << ")"
                          << std::endl;
                tree::TreeHandler handler;
                handler.params = params;
                handler.generate();
                const glm::vec3 treeRoot =
                    center - glm::vec3(0.0f, objectSize.y * 0.5f, 0.0f);
                Transformation treeModel(objectSize * 0.5f, treeRoot, 0, 0, 0);
                handler.applyToOctree(opaqueLayer, opaqueUpdateHandler,
                                      opaqueDeleteHandler, treeModel,
                                      materialBrush(0, kSceneLayerBark006),
                                      simplifier, glm::vec2(painterScale));
                std::cout << "\t\tseed " << params.seed << ": "
                          << handler.stats.nodes << " nodes, "
                          << handler.stats.segments << " segments, "
                          << handler.stats.iterations << " iterations, "
                          << handler.stats.foliageClusters << " foliage"
                          << (handler.stats.capped ? ", node cap reached" : "")
                          << std::endl;
                break;
            }
            case TestShape::Dodecahedron: {
                std::cout << "\topaqueLayer.add(dodecahedron)" << std::endl;
                DodecahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Icosahedron: {
                std::cout << "\topaqueLayer.add(icosahedron)" << std::endl;
                IcosahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::StarTetrahedron: {
                std::cout << "\topaqueLayer.add(starTetrahedron)" << std::endl;
                StarTetrahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::StarOctahedron: {
                std::cout << "\topaqueLayer.add(starOctahedron)" << std::endl;
                StarOctahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::StarDodecahedron: {
                std::cout << "\topaqueLayer.add(starDodecahedron)" << std::endl;
                StarDodecahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::StarIcosahedron: {
                std::cout << "\topaqueLayer.add(starIcosahedron)" << std::endl;
                StarIcosahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::StarHexahedron: {
                std::cout << "\topaqueLayer.add(starHexahedron)" << std::endl;
                StarHexahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(materialBrush(0, 7)), triplanarPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::CompositeBrush: {
                // Two primitive brushes combined by a recursive smooth union.
                // The composition is applied to the octree through the shared
                // CompositeBrushSdf adapter, not a bespoke SDF implementation.
                std::cout << "\topaqueLayer.add(composite brush)" << std::endl;
                CompositeBrush composite;
                CompositePrimitive sphere;
                sphere.sdfType = 0; // sphere
                sphere.translate = center + glm::vec3(-30.0f, 0.0f, 0.0f);
                sphere.scale = glm::vec3(52.0f);
                sphere.materialIndex = 3;
                CompositePrimitive box;
                box.sdfType = 1; // box
                box.translate = center + glm::vec3(30.0f, 0.0f, 0.0f);
                box.scale = glm::vec3(44.0f);
                box.materialIndex = 7;
                const uint32_t a = composite.addPrimitive(sphere);
                const uint32_t b = composite.addPrimitive(box);
                const BrushOperand operands[] = {BrushOperand::primitive(a),
                                                 BrushOperand::primitive(b)};
                const uint32_t op = composite.addOperation(
                    CompositeOperationType::SmoothUnion, operands,
                    SmoothOperationParameters{16.0f});
                composite.setRoot(BrushOperand::operation(op));
                if (validateCompositeBrush(composite)) {
                    CompositeBrushSdf function(composite);
                    opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                      SimpleBrush(materialBrush(0, 7)), triplanarPainter(),
                                      tileSize, simplifier, opaqueUpdateHandler,
                                      opaqueDeleteHandler);
                }
                break;
            }
            case TestShape::GrassSandSphere: {
                // A sphere painted with the app-owned 50/50 Grass/Sand
                // TextureMaterialMixer brush: one material per node is enough,
                // because the mixer record supplies both weights to the GPU.
                std::cout << "\topaqueLayer.add(grass/sand sphere)" << std::endl;
                const int brush = textureMixerBrushIndex >= 0
                    ? textureMixerBrushIndex : materialBrush(0, 7);
                SphereDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(brush), triplanarPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::CompositeBlend: {
                // Linear blend of two different primitive brushes (sphere and
                // box), each authored with its own material id, at factor 0.5.
                std::cout << "\topaqueLayer.add(composite blend)" << std::endl;
                CompositeBrush composite;
                CompositePrimitive sphere;
                sphere.sdfType = 0;
                sphere.translate = center + glm::vec3(-26.0f, 0.0f, 0.0f);
                sphere.scale = glm::vec3(56.0f);
                sphere.materialIndex = 3; // grass
                CompositePrimitive box;
                box.sdfType = 1;
                box.translate = center + glm::vec3(26.0f, 0.0f, 0.0f);
                box.scale = glm::vec3(48.0f);
                box.materialIndex = 8; // sand
                const uint32_t a = composite.addPrimitive(sphere);
                const uint32_t b = composite.addPrimitive(box);
                const BrushOperand operands[] = {BrushOperand::primitive(a),
                                                 BrushOperand::primitive(b)};
                const uint32_t op = composite.addOperation(
                    CompositeOperationType::Blend, operands, BlendParameters{0.5f});
                composite.setRoot(BrushOperand::operation(op));
                if (validateCompositeBrush(composite)) {
                    CompositeBrushSdf function(composite);
                    // Paint the blended field with the shared Grass/Sand mixer
                    // brush when available, so two different material brushes
                    // contribute to the final surface.
                    const int brush = textureMixerBrushIndex >= 0
                        ? textureMixerBrushIndex : materialBrush(0, 7);
                    opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                      SimpleBrush(brush), triplanarPainter(),
                                      tileSize, simplifier, opaqueUpdateHandler,
                                      opaqueDeleteHandler);
                }
                break;
            }
            case TestShape::VideoSphere1:
            case TestShape::VideoSphere2:
            case TestShape::VideoSphere3: {
                // One reserved video material per clip. The shape itself
                // selects the video-array slot (0..2) from its enum position,
                // so the Test dropdown exposes one catalogue entry per clip
                // instead of a single entry containing a row of spheres. The
                // dedicated pass in VideoRenderer reads the same brush-map slot
                // and draws the displaced analytic sphere; no octree geometry
                // is stamped here.
                //
                // Without the video service there is no clip to sample: skip
                // the shape with an explicit error instead of silently
                // painting a rock stand-in, which made the test objects look
                // like solid stone.
                const int slot = static_cast<int>(shape) -
                    static_cast<int>(TestShape::VideoSphere1);
                if (videoBrushIndex < 0) {
                    std::cerr << "\tvideo sphere " << (slot + 1)
                              << " skipped: no MaterialKind::Video material "
                                 "(rebuild with the FFmpeg dev libraries)\n";
                    break;
                }
                std::cout << "\tvideo sphere " << (slot + 1)
                          << " (dedicated video raymarch pass)" << std::endl;
                // No octree/raster geometry: VideoRenderer's dedicated
                // fullscreen raymarch pass draws the analytic sphere, folds the
                // Albedo height field into the SDF (silhouette included) and
                // samples the video material. Keeping the sphere out of the
                // layer avoids a second, undisplaced rendering.
                break;
            }
            case TestShape::VideoCube1:
            case TestShape::VideoCube2:
            case TestShape::VideoCube3: {
                // Cube counterpart of the analytic video spheres: one reserved
                // Normal-blended video material/slot per entry. The catalogue
                // stamps no geometry; VideoRenderer's cube SDF raymarch pass is
                // the only draw.
                const int slot = static_cast<int>(shape) -
                    static_cast<int>(TestShape::VideoCube1);
                if (videoBrushIndex < 0) {
                    std::cerr << "\tvideo cube " << (slot + 1)
                              << " skipped: no MaterialKind::Video material "
                                 "(rebuild with the FFmpeg dev libraries)\n";
                    break;
                }
                std::cout << "\tvideo cube " << (slot + 1)
                          << " (dedicated video raymarch pass)" << std::endl;
                break;
            }
            case TestShape::Text: {
                applyTextGlyph(center, opaqueLayer, opaqueUpdateHandler,
                               opaqueDeleteHandler);
                break;
            }
            default:
                std::cerr << "\tunknown test shape " << static_cast<int>(shape) << std::endl;
                break;
        }
    }

    void applyTestObject(
        TestShape shape,
        Octree& opaqueLayer,
        Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
        Octree::OctreeNodeDataHandler& opaqueDeleteHandler,
        Octree& videoLayer,
        Octree::OctreeNodeDataHandler& videoUpdateHandler,
        Octree::OctreeNodeDataHandler& videoDeleteHandler
    ) {
        applyTestObjectAt(shape,
                          getCenter(shape, kObjectGridOrigin, kObjectSize, kObjectMargin),
                          opaqueLayer, opaqueUpdateHandler, opaqueDeleteHandler,
                          videoLayer, videoUpdateHandler, videoDeleteHandler);
    }

    // Clear the target layer(s) and stamp exactly one catalogue shape at the
    // world origin. Used by the Test scene document's single-shape mode.
    void applySelectedShape(
        TestShape shape,
        Octree& opaqueLayer,
        Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
        Octree::OctreeNodeDataHandler& opaqueDeleteHandler,
        Octree& videoLayer,
        Octree::OctreeNodeDataHandler& videoUpdateHandler,
        Octree::OctreeNodeDataHandler& videoDeleteHandler
    ) {
        opaqueLayer.reset();
        if (&videoLayer != &opaqueLayer) videoLayer.reset();
        applyTestObjectAt(shape, glm::vec3(0.0f), opaqueLayer,
                          opaqueUpdateHandler, opaqueDeleteHandler,
                          videoLayer, videoUpdateHandler, videoDeleteHandler);
    }

};
