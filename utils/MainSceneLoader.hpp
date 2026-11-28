#pragma once

#include <iostream>
#include <chrono>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>

#include "Scene.hpp"
#include "TestShape.hpp"
#include "../space/Octree.hpp"

// math types
#include "../math/geometry/BoundingBox.hpp"
#include "../math/geometry/BoundingSphere.hpp"
#include "../math/geometry/Transformation.hpp"
#include "../math/CachedHeightMapSurface.hpp"
#include "../math/HeightMap.hpp"
#include "../math/GradientPerlinSurface.hpp"

// SDF primitives
#include "../sdf/primitives/HeightMapDistanceFunction.hpp"
#include "../sdf/primitives/BoxDistanceFunction.hpp"
#include "../sdf/primitives/SphereDistanceFunction.hpp"
#include "../sdf/primitives/CapsuleDistanceFunction.hpp"
#include "../sdf/primitives/OctahedronDistanceFunction.hpp"
#include "../sdf/primitives/PyramidDistanceFunction.hpp"
#include "../sdf/primitives/TetrahedronDistanceFunction.hpp"
#include "../sdf/primitives/DodecahedronDistanceFunction.hpp"
#include "../sdf/primitives/IcosahedronDistanceFunction.hpp"
#include "../sdf/primitives/StarTetrahedronDistanceFunction.hpp"
#include "../sdf/primitives/StarOctahedronDistanceFunction.hpp"
#include "../sdf/primitives/StarDodecahedronDistanceFunction.hpp"
#include "../sdf/primitives/StarIcosahedronDistanceFunction.hpp"
#include "../sdf/primitives/StarHexahedronDistanceFunction.hpp"
#include "../sdf/primitives/TorusDistanceFunction.hpp"
#include "../sdf/primitives/ConeDistanceFunction.hpp"
#include "../sdf/primitives/CylinderDistanceFunction.hpp"
#include "../sdf/primitives/TaperedCylinderDistanceFunction.hpp"
#include "../sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "../sdf/primitives/OctreeDifferenceFunction.hpp"

// SDF sweep
#include "../sdf/operations/SweepSignedDistanceFunction.hpp"
#include "../sdf/operations/InterpolatedDistanceFunction.hpp"
#include "../sdf/operations/TwistDistanceFunction.hpp"
#include "../sdf/operations/BendDistanceFunction.hpp"
#include "../sdf/operations/ExtrudeDistanceFunction.hpp"
#include "../sdf/operations/RevolveDistanceFunction.hpp"
#include "../sdf/primitives/Circle2DDistanceFunction.hpp"
#include "../sdf/primitives/Box2DDistanceFunction.hpp"

// SDF operations
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "../sdf/operations/PaintSignedDistanceOperation.hpp"

// SDF effects
#include "../sdf/effects/PerlinDistortDistanceEffect.hpp"
#include "../sdf/effects/PerlinCarveDistanceEffect.hpp"
#include "../sdf/effects/SineDistortDistanceEffect.hpp"
#include "../sdf/effects/VoronoiCarveDistanceEffect.hpp"
#include "../sdf/primitives/RoadSpline.hpp"
#include "../sdf/primitives/RoadDistanceFunction.hpp"
#include "../sdf/primitives/TriangleStripDistanceFunction.hpp"
#include "../sdf/primitives/SvgShape.hpp"
#include "../sdf/primitives/SvgPolygonDistanceFunction.hpp"
#include "../sdf/primitives/ObjDistanceFunction.hpp"


#include "../brushPainters/LandBrush.hpp"
#include "../brushPainters/SimpleBrush.hpp"
#include "../brushPainters/SvgBrush.hpp"
#include "../brushPainters/NormalBrush.hpp"


// Minimal deterministic scene for the true-displacement tests/benchmarks:
// a flat slab plus a sphere, both on mapping-enabled material 7. It avoids the
// full procedural catalogue's ~30 s CPU build while still exercising a flat
// displaced surface, silhouettes, triplanar mapping and shadow casting.
class DisplacementTestLoader : public SceneLoaderCallback {
public:
    void loadScene(std::vector<Octree*>& octrees,
                   std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
                   std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& layer = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        const int tileSize = 32;
        Simplifier simplifier(0.05f);

        // Flat slab: 512 x 64 x 512, top face at y = 32.
        {
            BoundingBox box(glm::vec3(-256.0f, -32.0f, -256.0f),
                            glm::vec3( 256.0f,  32.0f,  256.0f));
            Transformation model(box.getLength() * 0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function(model, tileSize);
            layer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7),
                        TriplanarMappingPainter(), tileSize, simplifier, update, remove);
            std::cout << "\ttest scene: displaced slab" << std::endl;
        }
        // Sphere: silhouette / normal / shadow test.
        {
            Transformation model(glm::vec3(128.0f), glm::vec3(0.0f, 160.0f, 0.0f),
                                 0, 0, 0);
            SphereDistanceFunction function(model, tileSize);
            layer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7),
                        TriplanarMappingPainter(), tileSize, simplifier, update, remove);
            std::cout << "\ttest scene: displaced sphere" << std::endl;
        }
    }
};

// Focused deterministic scene for secondary-SDF displacement: a neutral slab
// and two swept directional spheres (triangular and hexagonal patterns). The
// objects use the same swept-envelope construction as the catalogue entries;
// the patterns themselves are GPU-only material state.
class PatternTestLoader : public SceneLoaderCallback {
public:
    void loadScene(std::vector<Octree*>& octrees,
                   std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
                   std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& layer = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        const int tileSize = 24;
        Simplifier simplifier(0.05f);
        {
            BoundingBox box(glm::vec3(-256.0f, -64.0f, -256.0f),
                            glm::vec3( 256.0f,   0.0f,  256.0f));
            Transformation model(box.getLength() * 0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function(model, tileSize);
            layer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7),
                        TriplanarMappingPainter(), tileSize, simplifier, update, remove);
            std::cout << "\tpattern test: slab" << std::endl;
        }
        static const char* labels[] = {
            "triangles", "hexagons", "perlin", "voronoi",
            "tetrahedron", "cube", "octahedron", "dodecahedron",
            "icosahedron"
        };
        // Nine swept spheres in a 3x3 grid, ordered like the pattern enum.
        for (int i = 0; i < 9; ++i) {
            const float x = static_cast<float>(i % 3 - 1) * 150.0f;
            const float z = static_cast<float>(i / 3 - 1) * 150.0f;
            Transformation model(glm::vec3(64.0f),
                                 glm::vec3(x, 64.0f, z),
                                 0.0f, 0.0f, 0.0f);
            TaperedCapsuleDistanceFunction trail(
                glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                0.0f, 1.0f, model, tileSize);
            layer.apply(AddSignedDistanceOperation(), trail,
                        SimpleBrush(44 + i), TriplanarMappingPainter(),
                        tileSize, simplifier, update, remove);
            std::cout << "\tpattern test: swept sphere " << labels[i] << std::endl;
        }
    }
};

class MainSceneLoader : public SceneLoaderCallback {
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
    // Brush index of the first MaterialKind::Video material (set by MyApp after
    // the material palette is built). Negative disables the demo video cube.
    int videoBrushIndex = -1;
    void setVideoBrushIndex(int index) { videoBrushIndex = index; }
    // Brush index of the solid-layer cube demonstrating SdfGiven coordinates.
    int sdfGivenBrushIndex = -1;
    void setSdfGivenBrushIndex(int index) { sdfGivenBrushIndex = index; }
    MainSceneLoader() {};
    ~MainSceneLoader() = default;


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


    // Apply one catalogue entry. All test objects share the same grid layout
    // (getCenter()); the material and SDF primitive differ per shape.
    void applyTestObject(
        TestShape shape,
        Octree& opaqueLayer,
        Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
        Octree::OctreeNodeDataHandler& opaqueDeleteHandler,
        Octree& videoLayer,
        Octree::OctreeNodeDataHandler& videoUpdateHandler,
        Octree::OctreeNodeDataHandler& videoDeleteHandler
    ) {
        int tileSize = 8;
        const glm::vec3 objectSize(128.0f, 128.0f, 128.0f);
        const glm::vec3 objectMargin(32.0f, 32.0f, 32.0f);
        const glm::vec3 objectOrigin(0.0f, 256.0f, 0.0f);
        const float noisePeriod = 10.0f*tileSize; 
        const float noiseFreq = 1.0f/noisePeriod;
        const float noiseAmp = tileSize*2.0f;

        glm::vec3 center = getCenter(shape, objectOrigin, objectSize, objectMargin);
        Transformation model = Transformation(objectSize*0.5f, center, 0,0,0);

        switch (shape) {
            case TestShape::Tetrahedron: {
                std::cout << "\topaqueLayer.add(tetrahedron)"<< std::endl;
                TetrahedronDistanceFunction function = TetrahedronDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Octrahedron: {
                std::cout << "\topaqueLayer.add(octahedron)"<< std::endl;
                OctahedronDistanceFunction function = OctahedronDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Pyramid: {
                std::cout << "\topaqueLayer.add(pyramid)"<< std::endl;
                PyramidDistanceFunction function = PyramidDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Torus: {
                std::cout << "\topaqueLayer.add(torus)"<< std::endl;
                TorusDistanceFunction function = TorusDistanceFunction(glm::vec2(0.5, 0.25), model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(3), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Cone: {
                std::cout << "\topaqueLayer.add(cone)"<< std::endl;
                ConeDistanceFunction function = ConeDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Cylinder: {
                std::cout << "\topaqueLayer.add(cylinder)"<< std::endl;
                CylinderDistanceFunction function = CylinderDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(4), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::TaperedCylinder: {
                std::cout << "\topaqueLayer.add(taperedCylinder)"<< std::endl;
                TaperedCylinderDistanceFunction function(0.25f, 0.5f, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(11), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::TaperedCapsule: {
                std::cout << "\topaqueLayer.add(taperedCapsule)"<< std::endl;
                TaperedCapsuleDistanceFunction function(
                    glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 0.5f, 0.25f,
                    model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(11), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Mirror: {
                std::cout << "\topaqueLayer.add(mirror)"<< std::endl;
                glm::vec3 len = glm::vec3(objectSize.x*0.125f, objectSize.y, objectSize.z);
                BoundingBox mirror(center - len * 0.5f, center + len * 0.5f);
                Transformation customModel = Transformation(mirror, 0.0f, 0.0f, 0.0f);
                BoxDistanceFunction function = BoxDistanceFunction(customModel, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(6), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::PerlinDistort: {
                std::cout << "\topaqueLayer.add(perlinDistort)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                PerlinDistortDistanceEffect distortedFunction = PerlinDistortDistanceEffect(function, noiseAmp, noiseFreq, kEffectOffset, kEffectBrightness, kEffectContrast, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), distortedFunction, SimpleBrush(15), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::PerlinCarve: {
                std::cout << "\topaqueLayer.add(perlinCarve)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                PerlinCarveDistanceEffect carvedFunction = PerlinCarveDistanceEffect(function, noiseAmp, noiseFreq, kEffectOffset, kEffectBrightness, kEffectContrast, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), carvedFunction, SimpleBrush(15), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::SineDistort: {
                std::cout << "\topaqueLayer.add(sineDistort)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                SineDistortDistanceEffect carvedFunction = SineDistortDistanceEffect(function, noiseAmp, noiseFreq, kEffectOffset, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), carvedFunction, SimpleBrush(15), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::VoronoiDistort: {
                std::cout << "\topaqueLayer.add(voronoiDistort)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                VoronoiCarveDistanceEffect distortFunction = VoronoiCarveDistanceEffect(function, noiseAmp, noisePeriod, kEffectOffset, kEffectBrightness, kEffectContrast, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), distortFunction, SimpleBrush(15), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::VoronoiDistortInverse: {
                std::cout << "\topaqueLayer.add(voronoiDistortInverse)"<< std::endl;
                SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
                VoronoiCarveDistanceEffect distortFunction = VoronoiCarveDistanceEffect(function, noiseAmp, noisePeriod, kEffectOffset, kEffectBrightness, -kEffectContrast, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), distortFunction, SimpleBrush(15), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::SvgExtrusion: {
                std::cout << "\topaqueLayer.add(svg extrusion \u2229 box)" << std::endl;
                SvgShape svgShape;
                std::string svgError;
                std::string svgResolved;
                if (SvgShape::loadFromFileResolved("svg/test_logo.svg", svgShape, svgError, &svgResolved)) {
                    auto svgShapePtr = std::make_shared<const SvgShape>(std::move(svgShape));
                    std::cout << "\t\tsvg '" << svgResolved << "': " << svgShapePtr->contours.size()
                              << " contours" << std::endl;
                    SvgPolygonDistanceFunction function(svgShapePtr, model, tileSize);
                    SvgBrush brush(/*materialIndex=*/15, glm::vec3(0.0f, 0.5f, 0.5f));
                    opaqueLayer.apply(AddSignedDistanceOperation(), function, brush, TriplanarMappingPainter(),
                                      tileSize * 0.5f, simplifier, opaqueUpdateHandler,
                                      opaqueDeleteHandler);
                } else {
                    std::cerr << "\tsvg brush skipped: " << svgError << std::endl;
                }
                break;
            }
            case TestShape::SdfGivenCube: {
            if (sdfGivenBrushIndex >= 0) {
                std::cout << "\topaqueLayer.add(sdfGiven cube)" << std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(sdfGivenBrushIndex), TriplanarMappingPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
            }
                break;
            }

            case TestShape::VideoCube: {
                std::cout << "\tvideoLayer.add(cube)" << std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                videoLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(videoBrushIndex), TriplanarMappingPainter(),
                                 tileSize, simplifier, videoUpdateHandler, videoDeleteHandler);
            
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
                opaqueLayer.apply(AddSignedDistanceOperation(), sweepFn, SimpleBrush(16), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::SweptDirectionalSphereTriangles:
            case TestShape::SweptDirectionalSphereHexagons:
            case TestShape::SweptDirectionalSpherePerlin:
            case TestShape::SweptDirectionalSphereVoronoi:
            case TestShape::SweptDirectionalSphereTetrahedron:
            case TestShape::SweptDirectionalSphereCube:
            case TestShape::SweptDirectionalSphereOctahedron:
            case TestShape::SweptDirectionalSphereDodecahedron:
            case TestShape::SweptDirectionalSphereIcosahedron: {
                const int patternIndex = static_cast<int>(shape) -
                    static_cast<int>(TestShape::SweptDirectionalSphereTriangles);
                static const char* patternLabels[] = {
                    "triangles", "hexagons", "perlin", "voronoi",
                    "tetrahedron", "cube", "octahedron", "dodecahedron",
                    "icosahedron"
                };
                std::cout << "\topaqueLayer.add(swept directional sphere, "
                          << patternLabels[patternIndex] << ")" << std::endl;
                // Zero-radius tip at the bottom, usual sphere radius at the top:
                // the tapered capsule is the swept envelope of a sphere growing
                // from r=0 to r=objectSize/2 along +Y.
                Transformation trailModel(objectSize * 0.5f, center, 0.0f, 0.0f, 0.0f);
                TaperedCapsuleDistanceFunction trail(
                    glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                    0.0f, 1.0f, trailModel, tileSize);
                // Dedicated pattern materials 44..52 are configured in the
                // shared scene material table so the secondary SDF stays
                // GPU-only (never stored in the octree). Those examples use
                // SecondarySdfOperation::Intersection against the swept-sphere
                // primary SDF.
                const int patternMaterial = 44 + patternIndex;
                opaqueLayer.apply(AddSignedDistanceOperation(), trail,
                                  SimpleBrush(patternMaterial), TriplanarMappingPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::CubeProjectionX: {
                std::cout << "\topaqueLayer.add(cube projection X)"<< std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), ProjectionXMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::CubeProjectionY: {
                std::cout << "\topaqueLayer.add(cube projection Y)"<< std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), ProjectionYMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::CubeProjectionZ: {
                std::cout << "\topaqueLayer.add(cube projection Z)"<< std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), ProjectionZMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::CubeAngular: {
                std::cout << "\topaqueLayer.add(cube angular)"<< std::endl;
                BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), AngularMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Interpolation: {
                std::cout << "\topaqueLayer.add(interpolation octahedron <-> cube t=0.5)" << std::endl;
                OctahedronDistanceFunction source(model, tileSize);
                BoxDistanceFunction target(model, tileSize);
                InterpolatedDistanceFunction mixed(source, target, 0.5f, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), mixed, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::ObjMesh: {
                std::cout << "\topaqueLayer.add(obj mesh models/bunny.obj)" << std::endl;
                // Texture coordinates from the OBJ are ignored; the brush uses
                // triplanar mapping like every other catalogue entry.
                ObjDistanceFunction function("models/bunny.obj", model, tileSize);
                if (!function.empty()) {
                    opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                }
                break;
            }
            case TestShape::Twist: {
                std::cout << "\topaqueLayer.add(twist box)" << std::endl;
                Transformation twistBoxModel(
                    glm::vec3(objectSize.x * 0.25f, objectSize.y * 0.5f,
                              objectSize.z * 0.25f),
                    center, 0, 0, 0);
                BoxDistanceFunction base(twistBoxModel, tileSize);
                // Half a turn over the full object height, measured from the
                // primitive center (q.y in [-64, 64]).
                TwistDistanceFunction function(
                    base, glm::radians(180.0f) / objectSize.y, model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function,
                                  SimpleBrush(7), TriplanarMappingPainter(),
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
                                  SimpleBrush(7), TriplanarMappingPainter(),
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
                                  SimpleBrush(11), TriplanarMappingPainter(),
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
                                  SimpleBrush(11), TriplanarMappingPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
                break;
            }
            case TestShape::Dodecahedron: {
                std::cout << "\topaqueLayer.add(dodecahedron)" << std::endl;
                DodecahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::Icosahedron: {
                std::cout << "\topaqueLayer.add(icosahedron)" << std::endl;
                IcosahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::StarTetrahedron: {
                std::cout << "\topaqueLayer.add(starTetrahedron)" << std::endl;
                StarTetrahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::StarOctahedron: {
                std::cout << "\topaqueLayer.add(starOctahedron)" << std::endl;
                StarOctahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::StarDodecahedron: {
                std::cout << "\topaqueLayer.add(starDodecahedron)" << std::endl;
                StarDodecahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::StarIcosahedron: {
                std::cout << "\topaqueLayer.add(starIcosahedron)" << std::endl;
                StarIcosahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            case TestShape::StarHexahedron: {
                std::cout << "\topaqueLayer.add(starHexahedron)" << std::endl;
                StarHexahedronDistanceFunction function(model, tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
                break;
            }
            default:
                std::cerr << "\tunknown test shape " << static_cast<int>(shape) << std::endl;
                break;
        }
    }

    void applyTestObjects(
        Octree& opaqueLayer,
        Octree::OctreeNodeDataHandler& opaqueUpdateHandler,
        Octree::OctreeNodeDataHandler& opaqueDeleteHandler,
        Octree& videoLayer,
        Octree::OctreeNodeDataHandler& videoUpdateHandler,
        Octree::OctreeNodeDataHandler& videoDeleteHandler
    ) {
        // Call every catalogue entry; the switch in applyTestObject owns the
        // per-shape work (including the conditional SdfGiven/video demos).
        for (int i = 0; i < static_cast<int>(TestShape::Count); ++i) {
            applyTestObject(static_cast<TestShape>(i), opaqueLayer, opaqueUpdateHandler,
                            opaqueDeleteHandler, videoLayer, videoUpdateHandler, videoDeleteHandler);
        }
    }

    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers
        ) {
        // Dynamic layers: layer 0 = opaque terrain, layer 1 = transparent
        // water when present. Extra layers start empty (brushes populate them).
        if (octrees.empty() || !octrees[0]) return;
        Octree& opaqueLayer = *octrees[0];
        Octree::OctreeNodeDataHandler opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler opaqueDeleteHandler;
        if (!updateHandlers.empty()) opaqueUpdateHandler = updateHandlers[0];
        if (!deleteHandlers.empty()) opaqueDeleteHandler = deleteHandlers[0];
        Octree* transparentPtr = octrees.size() > 1 ? octrees[1] : nullptr;
        
        Octree::OctreeNodeDataHandler transparentUpdateHandler;
        Octree::OctreeNodeDataHandler transparentDeleteHandler;
        if (updateHandlers.size() > 1) transparentUpdateHandler = updateHandlers[1];
        if (deleteHandlers.size() > 1) transparentDeleteHandler = deleteHandlers[1];
        const bool hasTransparent = (transparentPtr != nullptr);
        Octree& transparentLayer = hasTransparent ? *transparentPtr : opaqueLayer;

          Octree& videoLayer = *octrees[2];
            Octree::OctreeNodeDataHandler videoUpdateHandler;
            Octree::OctreeNodeDataHandler videoDeleteHandler;
            if (updateHandlers.size() > 2) videoUpdateHandler = updateHandlers[2];
            if (deleteHandlers.size() > 2) videoDeleteHandler = deleteHandlers[2];

        int tileSize = 32;
        int tiles= 256;
        int height = 2048;
        glm::vec4 translate(0.0f);
        glm::vec4 scale(1.0f);

        BoundingBox mapBox = BoundingBox(glm::vec3(-tileSize*tiles*0.5,-height*0.5,-tileSize*tiles*0.5), glm::vec3(tileSize*tiles*0.5,height*0.5,tileSize*tiles*0.5));

        {
            std::cout << "\tGradientPerlinSurface"<< std::endl;
            GradientPerlinSurface heightFunction = GradientPerlinSurface(height, 1.0/(256.0f*tileSize), -64);
            std::cout << "\tCachedHeightMapSurface"<< std::endl;
            CachedHeightMapSurface cache = CachedHeightMapSurface(heightFunction, mapBox, tileSize);
            std::cout << "\tHeightMap"<< std::endl;
            HeightMap heightMap = HeightMap(cache, mapBox, tileSize);
            std::cout << "\tHeightMapDistanceFunction"<< std::endl;
            HeightMapDistanceFunction function = HeightMapDistanceFunction(&heightMap, tileSize);
            
            std::cout << "\topaqueLayer.add(heightmap)"<< std::endl;
            opaqueLayer.apply(AddSignedDistanceOperation(), function, LandBrush(), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.add(sphere)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingSphere sphere = BoundingSphere(min+3.0f*len/4.0f, 256);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(5), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.del(sphere)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingSphere sphere = BoundingSphere(min+len, 128);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), function, SimpleBrush(20), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.del(sphere)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingSphere sphere = BoundingSphere(min+3.0f*len/4.0f, 128);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), function, SimpleBrush(4), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            Transformation model = Transformation();
            std::cout << "\topaqueLayer.del(capsule)"<< std::endl;
            glm::vec3 a = glm::vec3(0,0, -3000);
            glm::vec3 b = glm::vec3(0,500,0);
            float r = 256.0f;
            CapsuleDistanceFunction function(a, b, r, model, tileSize);
            PerlinDistortDistanceEffect distortedFunction = PerlinDistortDistanceEffect(function, 64.0f, 0.1f/32.0f, kEffectOffset, kEffectBrightness, kEffectContrast, model, tileSize);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), distortedFunction, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(sphere)"<< std::endl;
            glm::vec3 center = glm::vec3(1500+512.0f,512.0f,500+512.0f);
            BoundingSphere sphere = BoundingSphere(center, 64);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            transparentLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }

        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(sphere)"<< std::endl;
            glm::vec3 center = glm::vec3(1500+256.0f,256.0f,500+512.0f + 256.0f);
            BoundingSphere sphere = BoundingSphere(center, 128);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            transparentLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(2), TriplanarMappingPainter(), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,-1000);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(), tileSize*4, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            glm::vec3 min = glm::vec3(2500,0,-1000);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(), tileSize*0.25, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
    
        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(water)"<< std::endl;
            BoundingBox waterBox = mapBox;
            float bias = tileSize*2.0;
            waterBox.setMax(mapBox.getMax() - glm::vec3(bias));
            waterBox.setMin(mapBox.getMin() + glm::vec3(bias));
            waterBox.setMaxY(0);
            waterBox.setMinY(mapBox.getMinY()*0.5f);
            NormalBrush waterBrush = NormalBrush(
                0, 
                glm::vec3(0.5f, 0.5f, 0.5f)
            );
            OctreeDifferenceFunction function(&opaqueLayer, waterBox, bias);
            transparentLayer.apply(AddSignedDistanceOperation(), function, waterBrush, TriplanarMappingPainter(), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }
    


        glm::vec3 fireSpotPosition(0.0f, 1200.0f, 0.0f);
        float fireSpotHeight = 64.0f;
        float fireSpotRadius = 128.0f;

        {
            std::cout << "\topaqueLayer.add(fire)"<< std::endl;
            BoundingSphere sphere = BoundingSphere(fireSpotPosition, fireSpotRadius);
            Transformation model = Transformation(glm::vec3(sphere.radius,fireSpotHeight,sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(4), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }


        {
            std::cout << "\topaqueLayer.add(road)"<< std::endl;
            std::vector<RoadSpline::ControlPoint> ctrlPts;
            glm::vec3 up(0.0f, 1.0f, 0.0f);
            int numPts = 32;
            for (int i = 0; i <= numPts; ++i) {
                float t = (float)i / (float)numPts;
                float angle = t * 2.0f * glm::pi<float>();
                float x = fireSpotRadius * glm::cos(angle);
                float y = fireSpotHeight;
                float z = fireSpotRadius * glm::sin(angle);
                ctrlPts.emplace_back(fireSpotPosition + glm::vec3(x, y, z), up);
            }

            RoadSpline roadSpline(ctrlPts);
            int numSegs = 24;
            float overlap = 0.05f;
            float halfDiag = glm::length(glm::vec2(fireSpotRadius, fireSpotRadius)) * 0.5f;
            for (int i = 0; i < numSegs; ++i) {
                float t0 = (float)i / (float)numSegs;
                float t1 = (float)(i + 1) / (float)numSegs;
                float tMin = std::max(0.0f, t0 - overlap / (float)numSegs);
                float tMax = std::min(1.0f, t1 + overlap / (float)numSegs);
                bool startCap = false;
                bool endCap   = false;
                BoundingSphere segSphere = roadSpline.boundingSphereInRange(tMin, tMax, halfDiag);
                RoadDistanceFunction roadFunc(&roadSpline, 32.0f, 96.0f,
                                              tMin, tMax, startCap, endCap,
                                              segSphere.center, segSphere.radius, Transformation(), tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), roadFunc,
                                  SimpleBrush(14), TriplanarMappingPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
            }
        }
        glm::vec3 ringPosition(0.0f, 1000.0f, 0.0f);
        glm::vec3 ringSize(256.0f, 16.0f, 256.0f);
        float fireTileSize = tileSize * 0.125f;

        if (hasTransparent) {
            int numSegs = 24;
            float angleStep = 2.0f * glm::pi<float>() / numSegs;
            float overlap = 0.05f;
            float unitInner = 1.00f - 512.0f / 1024.0f;
            float unitOuter = 1.00f;
            float unitHalfThick = 64.0f / 1024.0f;
            float worldScale = 1024.0f;

            Transformation tsModel = Transformation(glm::vec3(worldScale),
                ringPosition, 0, 0, 0);
            for (int i = 0; i < numSegs; ++i) {
                std::cout << "\ttransparentLayer.add(triangleStrip " << i << ")" << std::endl;
                float a0 = i * angleStep;
                float a1 = (i + 1) * angleStep;

                glm::vec3 v0(unitInner * glm::cos(a0), 0.0f, unitInner * glm::sin(a0));
                glm::vec3 v1(unitOuter * glm::cos(a0), 0.0f, unitOuter * glm::sin(a0));
                glm::vec3 v2(unitInner * glm::cos(a1), 0.0f, unitInner * glm::sin(a1));
                glm::vec3 v3(unitOuter * glm::cos(a1), 0.0f, unitOuter * glm::sin(a1));

                float aMin = a0 - overlap * angleStep;
                float aMax = a1 + overlap * angleStep;
                float hh = unitHalfThick * worldScale;
                float y = ringPosition.y;
                BoundingBox aabb;
                aabb.setMin(glm::vec3(std::numeric_limits<float>::max()));
                aabb.setMax(glm::vec3(std::numeric_limits<float>::lowest()));
                int samples = 4;
                for (int j = 0; j <= samples; ++j) {
                    float a = aMin + (aMax - aMin) * ((float)j / (float)samples);
                    float rInner = unitInner * worldScale;
                    float rOuter = unitOuter * worldScale;
                    glm::vec3 inner(rInner * glm::cos(a), y - hh, rInner * glm::sin(a));
                    glm::vec3 outer(rOuter * glm::cos(a), y + hh, rOuter * glm::sin(a));
                    aabb.setMin(glm::min(aabb.getMin(), inner));
                    aabb.setMin(glm::min(aabb.getMin(), outer));
                    aabb.setMax(glm::max(aabb.getMax(), inner));
                    aabb.setMax(glm::max(aabb.getMax(), outer));
                }
                glm::vec3 segCenter = aabb.getCenter();
                float segRadius = glm::length(aabb.getLength()) * 0.5f;

                TriangleStripDistanceFunction tsFunc(v0, v1, v2, v3, unitHalfThick,
                                                        segCenter, segRadius, tsModel, tileSize);
                transparentLayer.apply(AddSignedDistanceOperation(), tsFunc,
                                    SimpleBrush(0), TriplanarMappingPainter(),
                                    fireTileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
            }
        }


        {
            std::cout << "\topaqueLayer.paint(box)"<< std::endl;
            glm::vec3 min = glm::vec3(2500+128,256-128,-1000+128);
            glm::vec3 len = glm::vec3(256.0f, 512.0f, 512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(PaintSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            std::cout << "\topaqueLayer.paint(box)"<< std::endl;
            glm::vec3 min = glm::vec3(1500+128,256-128,-1000+128);
            glm::vec3 len = glm::vec3(256.0f, 512.0f, 512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(PaintSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }


        applyTestObjects(opaqueLayer, opaqueUpdateHandler, opaqueDeleteHandler,
                         videoLayer, videoUpdateHandler, videoDeleteHandler);

    }


};
