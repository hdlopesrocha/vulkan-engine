#pragma once

#include <cmath>
#include <iostream>
#include <string>

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"

// Dedicated ray-marched lighting test scene. Its geometry and lights are
// declared in assets/scenes/lighting-test.vkscene; this loader interprets the
// object list (box, sphere, capsule, cylinder, torus) through the normal octree
// SDF path. Lights are applied separately from the same document.
class LightingTestLoader : public SceneLoaderCallback {
public:
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& layer = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        float rootHalfExtent = 1024.0f;
        int defaultTile = 8;
        if (const SceneDocument* document = sceneDocument()) {
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "rootHalfExtent", number) &&
                number > 0.0) {
                rootHalfExtent = static_cast<float>(number);
            }
            if (sceneJsonReadNumber(document->sceneConfiguration, "tileSize",
                                    number) && number >= 1.0) {
                defaultTile = static_cast<int>(std::llround(number));
            }
        }
        // The framing camera at z = 980 must be inside the root cube; the
        // default [0,30] root would clip every ray outside it.
        layer.setMin(glm::vec3(-rootHalfExtent));
        layer.setLength(2.0f * rootHalfExtent);
        layer.reset();

        const Simplifier simplifier(0.05f);
        auto add = [&](SignedDistanceFunction& shape, int material,
                       const std::string& label, int tile) {
            layer.apply(AddSignedDistanceOperation(), shape,
                        SimpleBrush(material), TriplanarMappingPainter(),
                        tile, simplifier, update, remove);
            std::cout << "\tlighting test: " << label << std::endl;
        };
        auto configVec3 = [](const geojson::Value& object, const char* key,
                             glm::vec3& out) {
            return sceneJsonReadVec3(sceneJsonMember(object, key), out);
        };
        auto readBrush = [](const geojson::Value& object, int fallback) {
            const geojson::Value* brush = sceneJsonMember(object, "brush");
            if (!brush || !brush->isObject()) return fallback;
            double number = 0.0;
            if (sceneJsonReadNumber(*brush, "index", number))
                return static_cast<int>(std::llround(number));
            return fallback;
        };

        const geojson::Value* objects = nullptr;
        if (const SceneDocument* document = sceneDocument()) {
            objects = document->configMember("objects");
            if (objects && !objects->isArray()) objects = nullptr;
        }
        if (objects) {
            for (const geojson::Value& object : objects->array) {
                if (!object.isObject()) continue;
                std::string shapeName;
                sceneJsonReadString(object, "shape", shapeName);
                std::string label;
                if (!sceneJsonReadString(object, "label", label))
                    sceneJsonReadString(object, "id", label);
                if (label.empty()) label = shapeName;
                double number = 0.0;
                int tile = defaultTile;
                if (sceneJsonReadNumber(object, "tileSize", number) &&
                    number >= 1.0) {
                    tile = std::max(1, static_cast<int>(std::llround(number)));
                }
                const int brush = readBrush(object, 7);
                glm::vec3 center(0.0f), rotation(0.0f);
                configVec3(object, "center", center);
                configVec3(object, "rotationDeg", rotation);

                if (shapeName == "box") {
                    glm::vec3 halfExtents(1.0f);
                    glm::vec3 minimum(0.0f), maximum(0.0f);
                    if (configVec3(object, "min", minimum) &&
                        configVec3(object, "max", maximum)) {
                        center = (minimum + maximum) * 0.5f;
                        halfExtents = (maximum - minimum) * 0.5f;
                    } else if (!configVec3(object, "halfExtents",
                                           halfExtents)) {
                        continue;
                    }
                    Transformation model(halfExtents, center, rotation.x,
                                         rotation.y, rotation.z);
                    BoxDistanceFunction shape(model, tile);
                    add(shape, brush, label, tile);
                } else if (shapeName == "sphere") {
                    if (!sceneJsonReadNumber(object, "radius", number) ||
                        number <= 0.0) {
                        continue;
                    }
                    Transformation model(
                        glm::vec3(static_cast<float>(number)), center,
                        rotation.x, rotation.y, rotation.z);
                    SphereDistanceFunction shape(model, tile);
                    add(shape, brush, label, tile);
                } else if (shapeName == "capsule") {
                    glm::vec3 a(0.0f), b(0.0f);
                    if (!configVec3(object, "a", a) ||
                        !configVec3(object, "b", b) ||
                        !sceneJsonReadNumber(object, "radius", number)) {
                        continue;
                    }
                    Transformation model(glm::vec3(1.0f), glm::vec3(0.0f),
                                         rotation.x, rotation.y, rotation.z);
                    CapsuleDistanceFunction shape(
                        a, b, static_cast<float>(number), model, tile);
                    add(shape, brush, label, tile);
                } else if (shapeName == "cylinder") {
                    glm::vec3 halfExtents(1.0f);
                    if (!configVec3(object, "halfExtents", halfExtents))
                        continue;
                    Transformation model(halfExtents, center, rotation.x,
                                         rotation.y, rotation.z);
                    CylinderDistanceFunction shape(model, tile);
                    add(shape, brush, label, tile);
                } else if (shapeName == "torus") {
                    glm::vec2 radii(0.60f, 0.18f);
                    const geojson::Value* radiiNode =
                        sceneJsonMember(object, "normalizedRadii");
                    if (radiiNode && radiiNode->isArray() &&
                        radiiNode->array.size() >= 2) {
                        const geojson::Value& r0 = radiiNode->array[0];
                        const geojson::Value& r1 = radiiNode->array[1];
                        if (sceneJsonIsFiniteNumber(r0) &&
                            sceneJsonIsFiniteNumber(r1)) {
                            radii = glm::vec2(static_cast<float>(r0.number),
                                              static_cast<float>(r1.number));
                        }
                    }
                    if (!sceneJsonReadNumber(object, "radius", number) ||
                        number <= 0.0) {
                        continue;
                    }
                    Transformation model(
                        glm::vec3(static_cast<float>(number)), center,
                        rotation.x, rotation.y, rotation.z);
                    TorusDistanceFunction shape(radii, model, tile);
                    add(shape, brush, label, tile);
                }
            }
            return;
        }

        // Fallback for synthetic options without a scene document.
        const int groundTile = 16;
        {
            BoundingBox box(glm::vec3(-600.0f, -40.0f, -600.0f),
                            glm::vec3(600.0f, 0.0f, 600.0f));
            Transformation model(box.getLength() * 0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction ground(model, groundTile);
            add(ground, 7, "ground slab", groundTile);
        }
        {
            Transformation model(glm::vec3(72.0f), glm::vec3(-230.0f, 82.0f, 0.0f),
                                 0.0f, 0.0f, 0.0f);
            SphereDistanceFunction sphere(model, defaultTile);
            add(sphere, 8, "sphere", defaultTile);
        }
        {
            Transformation model(glm::vec3(120.0f, 90.0f, 90.0f),
                                 glm::vec3(0.0f, 45.0f, 0.0f),
                                 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction boxShape(model, defaultTile);
            add(boxShape, 9, "centre box", defaultTile);
        }
        {
            Transformation model(glm::vec3(110.0f, 70.0f, 60.0f),
                                 glm::vec3(250.0f, 80.0f, 30.0f),
                                 30.0f, 15.0f, 0.0f);
            BoxDistanceFunction tilted(model, defaultTile);
            add(tilted, 10, "tilted box", defaultTile);
        }
        {
            Transformation model(glm::vec3(1.0f), glm::vec3(-90.0f, 0.0f, -220.0f),
                                 0.0f, 0.0f, 0.0f);
            CapsuleDistanceFunction capsule(glm::vec3(0.0f, -70.0f, 0.0f),
                                            glm::vec3(0.0f, 70.0f, 0.0f),
                                            38.0f, model, defaultTile);
            add(capsule, 11, "vertical capsule", defaultTile);
        }
        {
            Transformation model(glm::vec3(140.0f, 60.0f, 140.0f),
                                 glm::vec3(130.0f, 34.0f, -220.0f),
                                 0.0f, 90.0f, 0.0f);
            CylinderDistanceFunction cylinder(model, defaultTile);
            add(cylinder, 12, "side cylinder", defaultTile);
        }
        {
            Transformation model(glm::vec3(150.0f), glm::vec3(0.0f, 150.0f, 240.0f),
                                 0.0f, 90.0f, 0.0f);
            TorusDistanceFunction torus(glm::vec2(0.60f, 0.18f), model,
                                        defaultTile);
            add(torus, 13, "torus", defaultTile);
        }
    }

    SceneCameraPose cameraPose() const override {
        SceneCameraPose pose = makeSceneCameraPose(glm::vec3(0.0f, 320.0f, 980.0f),
                                                   0.0f, -14.0f, 0.0f);
        pose.farPlane = 8000.0f;
        return pose;
    }
};
