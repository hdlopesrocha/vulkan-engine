#pragma once

#include <algorithm>
#include <iostream>

#include "src/geometry/procedural/lab/LabViewerSettings.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/ConeDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/DodecahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/IcosahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/OctahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/PyramidDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RoundedBoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/StarIcosahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TetrahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/TestObjectCatalog.hpp"

// Procedural Texture Lab scene loader. It stamps exactly one viewer object at
// the origin with the reserved lab brush (MSB procedural bit + base 253); the
// actual multi-material composition is evaluated live by the shared 3D
// procedural SDF evaluator from the compact lab GPU table (binding 46).
// Material-only edits update that table without rebuilding this octree; shape,
// object scale and object rotation trigger a rebuild through the normal scene
// request path.
class ProceduralTextureLabLoader : public SceneLoaderCallback {
public:
    explicit ProceduralTextureLabLoader(
        const LabViewerSettings& viewer = {})
        : viewer_(viewer) {}

    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& opaque = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        constexpr float kRootHalfExtent = 512.0f;
        opaque.setMin(glm::vec3(-kRootHalfExtent));
        opaque.setLength(2.0f * kRootHalfExtent);
        opaque.reset();

        const glm::vec3 scale = glm::vec3(
            std::clamp(viewer_.objectScale, 0.1f, 4.0f));
        const glm::vec3 rot = viewer_.objectRotationDeg;
        const int tileSize = TestObjectCatalog::kTileSize;
        const Simplifier simplifier(0.05f);
        const int brush = makeLabBrush();

        std::cout << "\tprocedural texture lab: shape="
                  << labShapeName(viewer_.shape)
                  << " scale=" << scale.x << " brush=" << brush << std::endl;

        bool custom = false;
        switch (viewer_.shape) {
            case LabShape::RoundedCube: {
                Transformation model(glm::vec3(64.0f) * scale, glm::vec3(0.0f),
                                     rot.x, rot.y, rot.z);
                RoundedBoxDistanceFunction shape(model, 9.0f * scale.x, tileSize);
                opaque.apply(AddSignedDistanceOperation(), shape,
                             SimpleBrush(brush), TriplanarMappingPainter(),
                             tileSize, simplifier, update, remove);
                custom = true;
                break;
            }
            case LabShape::Plane: {
                Transformation model(glm::vec3(64.0f, 4.0f, 64.0f) * scale,
                                     glm::vec3(0.0f), rot.x, rot.y, rot.z);
                RoundedBoxDistanceFunction shape(model, 2.0f * scale.x, tileSize);
                opaque.apply(AddSignedDistanceOperation(), shape,
                             SimpleBrush(brush), TriplanarMappingPainter(),
                             tileSize, simplifier, update, remove);
                custom = true;
                break;
            }
            case LabShape::Extend: {
                Transformation model(glm::vec3(92.0f, 26.0f, 40.0f) * scale,
                                     glm::vec3(0.0f), rot.x, rot.y, rot.z);
                RoundedBoxDistanceFunction shape(model, 11.0f * scale.x, tileSize);
                opaque.apply(AddSignedDistanceOperation(), shape,
                             SimpleBrush(brush), TriplanarMappingPainter(),
                             tileSize, simplifier, update, remove);
                custom = true;
                break;
            }
            case LabShape::Sphere: {
                Transformation model(glm::vec3(64.0f) * scale, glm::vec3(0.0f),
                                     rot.x, rot.y, rot.z);
                SphereDistanceFunction shape(model, tileSize);
                opaque.apply(AddSignedDistanceOperation(), shape,
                             SimpleBrush(brush), TriplanarMappingPainter(),
                             tileSize, simplifier, update, remove);
                custom = true;
                break;
            }
            default:
                break;
        }
        if (!custom) {
            TestObjectCatalog catalog;
            catalog.setCatalogObjectTransform(scale, rot);
            catalog.setMaterialBrushes({brush, kNoTestMaterialOverride});
            TestShape shape = TestShape::Cube;
            switch (viewer_.shape) {
                case LabShape::Cube: shape = TestShape::Cube; break;
                case LabShape::Torus: shape = TestShape::Torus; break;
                case LabShape::Cone: shape = TestShape::Cone; break;
                case LabShape::Cylinder: shape = TestShape::Cylinder; break;
                case LabShape::Pyramid: shape = TestShape::Pyramid; break;
                case LabShape::Rock: shape = TestShape::Rock; break;
                case LabShape::Tetrahedron: shape = TestShape::Tetrahedron; break;
                case LabShape::Octahedron: shape = TestShape::Octrahedron; break;
                case LabShape::Dodecahedron: shape = TestShape::Dodecahedron; break;
                case LabShape::Icosahedron: shape = TestShape::Icosahedron; break;
                case LabShape::StarIcosahedron: shape = TestShape::StarIcosahedron; break;
                default: shape = TestShape::Cube; break;
            }
            catalog.applySelectedShape(shape, opaque, update, remove,
                                       opaque, update, remove);
        }
    }

    SceneCameraPose cameraPose() const override {
        const float s = std::clamp(viewer_.objectScale, 0.1f, 4.0f);
        SceneCameraPose pose;
        if (viewer_.shape == LabShape::Plane) {
            // Front-on view so the left-to-right biome gradient spans the
            // screen horizontally (world X = screen right).
            pose = makeSceneCameraPose(
                glm::vec3(0.0f, 140.0f, 220.0f) * s, 0.0f, -32.5f, 0.0f);
        } else {
            pose = makeSceneCameraPose(
                glm::vec3(120.0f, 100.0f, 150.0f) * s, 38.7f, -30.7f, 0.0f);
        }
        pose.farPlane = 8000.0f;
        return pose;
    }

    const LabViewerSettings& viewer() const { return viewer_; }

private:
    LabViewerSettings viewer_;
};
