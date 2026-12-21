#pragma once

#include <algorithm>
#include <cmath>
#include <iostream>

#include "src/geometry/procedural/lab/LabViewerSettings.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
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
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"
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

        float rootHalfExtent = 512.0f;
        if (const SceneDocument* document = sceneDocument()) {
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "rootHalfExtent", number) &&
                number > 0.0) {
                rootHalfExtent = static_cast<float>(number);
            }
        }
        opaque.setMin(glm::vec3(-rootHalfExtent));
        opaque.setLength(2.0f * rootHalfExtent);
        opaque.reset();
        // The lab is an isolated viewer: clear and explicitly mark the unused
        // Transparent/Water and Video layers empty so their reset roots are not
        // published as all-INFINITY surface roots in the raymarch table.
        for (size_t i = 1; i < octrees.size(); ++i) {
            Octree* extra = octrees[i];
            if (!extra) continue;
            extra->setMin(glm::vec3(-rootHalfExtent));
            extra->setLength(2.0f * rootHalfExtent);
            extra->reset();
            if (extra->root) {
                extra->root->setType(SpaceType::Empty);
                extra->root->setBrush(DISCARD_BRUSH_INDEX);
            }
        }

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
                Transformation model(
                    glm::vec3(kLabPlaneHalfExtentXZ, kLabPlaneHalfThickness,
                              kLabPlaneHalfExtentXZ) * scale,
                    glm::vec3(0.0f), rot.x, rot.y, rot.z);
                RoundedBoxDistanceFunction shape(
                    model, kLabPlaneCornerRadius * scale.x, tileSize);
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
            // screen horizontally (world X = screen right). Fit the camera
            // distance to the rotated plane box for the default 16:9 aspect
            // and 60 deg vertical FOV, leaving a small framing margin.
            constexpr float kPitchDownDeg = 32.5f;
            constexpr float kVerticalFovDeg = 60.0f;
            constexpr float kAspect = 16.0f / 9.0f;
            constexpr float kFitMargin = 0.82f;
            const float pitch = glm::radians(kPitchDownDeg);
            const float sinPitch = std::sin(pitch);
            const float cosPitch = std::cos(pitch);
            const float tanY = std::tan(glm::radians(kVerticalFovDeg * 0.5f));
            const float tanX = tanY * kAspect;
            const glm::quat rotation = Transformation::getRotation(
                viewer_.objectRotationDeg.x, viewer_.objectRotationDeg.y,
                viewer_.objectRotationDeg.z);
            const glm::mat3 rotationMatrix = glm::mat3_cast(rotation);
            const glm::vec3 halfExtents(
                kLabPlaneHalfExtentXZ * s, kLabPlaneHalfThickness * s,
                kLabPlaneHalfExtentXZ * s);
            float distance = 0.0f;
            for (int sx = -1; sx <= 1; sx += 2) {
                for (int sy = -1; sy <= 1; sy += 2) {
                    for (int sz = -1; sz <= 1; sz += 2) {
                        const glm::vec3 p =
                            rotationMatrix * glm::vec3(sx * halfExtents.x,
                                                       sy * halfExtents.y,
                                                       sz * halfExtents.z);
                        const float depthOffset =
                            p.y * sinPitch + p.z * cosPitch;
                        const float viewY = p.y * cosPitch - p.z * sinPitch;
                        const float needX =
                            std::abs(p.x) / (kFitMargin * tanX);
                        const float needY =
                            std::abs(viewY) / (kFitMargin * tanY);
                        distance = std::max(
                            distance,
                            std::max(needX, needY) + depthOffset);
                    }
                }
            }
            distance = std::max(distance, 1.0f);
            pose = makeSceneCameraPose(
                glm::vec3(0.0f, distance * sinPitch,
                          distance * cosPitch),
                0.0f, -kPitchDownDeg, 0.0f);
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
