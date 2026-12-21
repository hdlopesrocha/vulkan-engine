#pragma once

#include <cmath>
#include <cstdlib>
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
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/core/types/BrushIndex.hpp"

// Dedicated universal procedural SDF material validation scene. Nine test
// pads in a 3x3 world-space grid exercise the procedural material catalogue
// through the normal octree raymarcher and procedural brush MSB encoding:
//   0 Brick wall (running-bond brick, base 57)
//   1 Pebble ground (repeated pebble SDF, base 49)
//   2 Geological surface (rock strata/chunks, base 7 + boulder)
//   3 Grass and soil (curved SDF blades, base 3)
//   4 Snow accumulation surface (procedural snow, base 9; dynamic weather snow
//     accumulates over it when the Weather system enables snow)
//   5 Mud and wet ground (base 70 + rocky mud 48)
//   6 Mixed material composition (four patches with distinct procedural SDFs)
//   7 Repetition stress test (large repeated brick surface, base 57)
//   8 Chunk/LOD continuity pad (broad rock slab, base 7)
// `VULKAN_SDF_MATERIAL_TEST=0..8` frames one pad for headless captures.
class SdfMaterialTestLoader : public SceneLoaderCallback {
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
        int tile = 16;
        if (const SceneDocument* document = sceneDocument()) {
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "rootHalfExtent", number) &&
                number > 0.0) {
                rootHalfExtent = static_cast<float>(number);
            }
            if (sceneJsonReadNumber(document->sceneConfiguration, "tileSize",
                                    number) && number >= 1.0) {
                tile = static_cast<int>(std::llround(number));
            }
        }
        layer.setMin(glm::vec3(-rootHalfExtent));
        layer.setLength(2.0f * rootHalfExtent);
        layer.reset();

        Simplifier simplifier(0.05f);
        auto addBox = [&](glm::vec3 center, glm::vec3 size, int baseBrush,
                          const char* label) {
            BoundingBox box(center - size * 0.5f, center + size * 0.5f);
            Transformation model(size * 0.5f, center, 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction shape(model, tile);
            layer.apply(AddSignedDistanceOperation(), shape,
                        SimpleBrush(makeProceduralBrush(baseBrush)),
                        TriplanarMappingPainter(), tile, simplifier, update,
                        remove);
            std::cout << "\tsdf material test: " << label << " (base "
                      << baseBrush << ")" << std::endl;
        };
        auto addSphere = [&](glm::vec3 center, float radius, int baseBrush,
                             const char* label) {
            Transformation model(glm::vec3(radius), center, 0.0f, 0.0f, 0.0f);
            SphereDistanceFunction shape(model, tile);
            layer.apply(AddSignedDistanceOperation(), shape,
                        SimpleBrush(makeProceduralBrush(baseBrush)),
                        TriplanarMappingPainter(), tile, simplifier, update,
                        remove);
            std::cout << "\tsdf material test: " << label << " (base "
                      << baseBrush << ")" << std::endl;
        };

        bool usedDocumentObjects = false;
        if (const SceneDocument* document = sceneDocument()) {
            if (!document->objects.empty()) {
                usedDocumentObjects = true;
                for (const geojson::Value& object : document->objects) {
                    if (!object.isObject()) continue;
                    std::string shapeName;
                    sceneJsonReadString(object, "shape", shapeName);
                    std::string label;
                    if (!sceneJsonReadString(object, "label", label))
                        sceneJsonReadString(object, "id", label);
                    if (label.empty()) label = shapeName;
                    int baseBrush = 7;
                    if (const geojson::Value* brush =
                            sceneJsonMember(object, "brush");
                        brush && brush->isObject()) {
                        double number = 0.0;
                        if (sceneJsonReadNumber(*brush, "base", number))
                            baseBrush = static_cast<int>(std::llround(number));
                        else if (sceneJsonReadNumber(*brush, "index", number))
                            baseBrush = static_cast<int>(std::llround(number));
                    }
                    glm::vec3 center(0.0f);
                    sceneJsonReadVec3(sceneJsonMember(object, "center"), center);
                    double number = 0.0;
                    if (shapeName == "box") {
                        glm::vec3 halfExtents(1.0f);
                        if (!sceneJsonReadVec3(
                                sceneJsonMember(object, "halfExtents"),
                                halfExtents)) {
                            continue;
                        }
                        addBox(center, halfExtents * 2.0f, baseBrush,
                               label.c_str());
                    } else if (shapeName == "sphere") {
                        if (!sceneJsonReadNumber(object, "radius", number) ||
                            number <= 0.0) {
                            continue;
                        }
                        addSphere(center, static_cast<float>(number), baseBrush,
                                  label.c_str());
                    }
                }
            }
        }
        if (usedDocumentObjects) return;

        constexpr float kS = 215.0f; // grid spacing (m)
        constexpr float kSlab = 190.0f;
        // 0: brick wall + brick floor.
        addBox(glm::vec3(-kS, 12.0f, -kS), glm::vec3(kSlab, 24.0f, kSlab), 57,
               "brick floor");
        addBox(glm::vec3(-kS, 100.0f, -kS), glm::vec3(kSlab, 150.0f, 24.0f),
               57, "brick wall");
        // 1: pebble ground.
        addBox(glm::vec3(-kS, 12.0f, 0.0f), glm::vec3(kSlab, 24.0f, kSlab),
               49, "pebble ground");
        // 2: geological rock slab + boulder.
        addBox(glm::vec3(-kS, 12.0f, kS), glm::vec3(kSlab, 24.0f, kSlab), 7,
               "rock slab");
        addSphere(glm::vec3(-kS, 52.0f, kS), 58.0f, 7, "rock boulder");
        // 3: grass and soil pad with a low soil mound.
        addBox(glm::vec3(0.0f, 12.0f, -kS), glm::vec3(kSlab, 24.0f, kSlab), 3,
               "grass/soil pad");
        addSphere(glm::vec3(0.0f, 26.0f, -kS), 42.0f, 3, "grass mound");
        // 4: snow accumulation pad + rounded snow drifts.
        addBox(glm::vec3(0.0f, 12.0f, 0.0f), glm::vec3(kSlab, 24.0f, kSlab), 9,
               "snow pad");
        addSphere(glm::vec3(-52.0f, 34.0f, 18.0f), 34.0f, 9, "snow drift A");
        addSphere(glm::vec3(58.0f, 28.0f, -24.0f), 28.0f, 9, "snow drift B");
        // 5: wet cracked mud + rocky mud stones.
        addBox(glm::vec3(0.0f, 12.0f, kS), glm::vec3(kSlab, 24.0f, kSlab), 70,
               "wet mud pad");
        addSphere(glm::vec3(-35.0f, 32.0f, kS + 25.0f), 30.0f, 48,
                  "mud stone");
        addSphere(glm::vec3(42.0f, 26.0f, kS - 30.0f), 24.0f, 72,
                  "wet pebble");
        // 6: mixed procedural composition: four quadrants with distinct SDFs.
        addBox(glm::vec3(kS - 48.0f, 12.0f, -kS - 48.0f),
               glm::vec3(94.0f, 24.0f, 94.0f), 57, "mixed brick");
        addBox(glm::vec3(kS + 48.0f, 12.0f, -kS - 48.0f),
               glm::vec3(94.0f, 24.0f, 94.0f), 49, "mixed pebbles");
        addBox(glm::vec3(kS - 48.0f, 12.0f, -kS + 48.0f),
               glm::vec3(94.0f, 24.0f, 94.0f), 3, "mixed grass");
        addBox(glm::vec3(kS + 48.0f, 12.0f, -kS + 48.0f),
               glm::vec3(94.0f, 24.0f, 94.0f), 70, "mixed mud");
        // 7: repetition stress wall (large repeated brick field).
        addBox(glm::vec3(kS, 12.0f, 0.0f), glm::vec3(kSlab, 24.0f, kSlab), 57,
               "repetition stress slab");
        addBox(glm::vec3(kS, 96.0f, 0.0f), glm::vec3(kSlab, 150.0f, 24.0f),
               57, "repetition stress wall");
        // 8: broad chunk/LOD continuity pad (rock strata crossing chunks).
        addBox(glm::vec3(kS, 12.0f, kS), glm::vec3(kSlab, 24.0f, kSlab), 7,
               "chunk/LOD rock pad");
    }

    SceneCameraPose cameraPose() const override {
        int selected = -1;
        if (const char* env = std::getenv("VULKAN_SDF_MATERIALS_TEST")) {
            selected = std::atoi(env);
        } else if (const char* envAlt = std::getenv("VULKAN_SDF_MATERIAL_TEST")) {
            selected = std::atoi(envAlt);
        }
        float gridSpacing = 215.0f;
        int padCount = 9;
        glm::vec3 padOffset(240.0f, 185.0f, 240.0f);
        float padYaw = 45.0f;
        float padPitch = -32.0f;
        float overviewYaw = 45.0f;
        float overviewPitch = -36.0f;
        glm::vec3 overviewPosition(860.0f, 700.0f, 860.0f);
        if (const SceneDocument* document = sceneDocument()) {
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration, "gridSpacing",
                                    number) && number > 0.0)
                gridSpacing = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration, "padCount",
                                    number) && number >= 1.0)
                padCount = static_cast<int>(std::llround(number));
            if (const geojson::Value* padCamera =
                    document->configMember("padCamera");
                padCamera && padCamera->isObject()) {
                sceneJsonReadVec3(sceneJsonMember(*padCamera, "offset"),
                                  padOffset);
                if (sceneJsonReadNumber(*padCamera, "yawDeg", number))
                    padYaw = static_cast<float>(number);
                if (sceneJsonReadNumber(*padCamera, "pitchDeg", number))
                    padPitch = static_cast<float>(number);
            }
            if (document->camera.valid) {
                overviewPosition = document->camera.position;
                overviewYaw = document->camera.yawDeg;
                overviewPitch = document->camera.pitchDeg;
            }
        }
        if (selected >= 0 && selected < padCount) {
            const float gx =
                static_cast<float>(selected % 3 - 1) * gridSpacing;
            const float gz =
                static_cast<float>(selected / 3 - 1) * gridSpacing;
            SceneCameraPose pose = makeSceneCameraPose(
                glm::vec3(gx + padOffset.x, padOffset.y, gz + padOffset.z),
                padYaw, padPitch, 0.0f);
            pose.farPlane = 8000.0f;
            return pose;
        }
        SceneCameraPose pose = makeSceneCameraPose(
            overviewPosition, overviewYaw, overviewPitch, 0.0f);
        pose.farPlane = 8000.0f;
        return pose;
    }
};
