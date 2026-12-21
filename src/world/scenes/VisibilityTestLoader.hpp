#pragma once

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

// Deterministic validation scene for the ray visibility and opacity
// accumulation system: three overlapping solid plates using the appended RGBA8
// alpha test material in front of an opaque rock backdrop, plus an opaque
// foreground frame. Selected by VULKAN_VISIBILITY_TEST=1 or by loading
// visibility-test.vkscene; the document supplies objects, alphaMaterial,
// optionalWater/waterCamera and root/tile configuration, and the tiny raymarch
// table builds quickly.
class VisibilityTestLoader : public SceneLoaderCallback {
public:
    static int alphaMaterialIndex() {
        // sceneTextureTriples() appends the RGBA8 test triple at startup when
        // VULKAN_VISIBILITY_TEST is set or VULKAN_SCENE points at the
        // visibility-test .vkscene document (see SceneMaterialTable.cpp).
        // Return -1 when the material is unavailable so the loader does not
        // paint with an unrelated last texture.
        const std::vector<SceneTextureTriple> triples = sceneTextureTriples();
        if (!triples.empty() &&
            triples.back().albedo.find("VisibilityTest/") != std::string::npos) {
            return static_cast<int>(triples.size()) - 1;
        }
        return -1;
    }

    void loadScene(std::vector<Octree*>& octrees,
                   std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
                   std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& layer = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        float rootHalfExtent = 1024.0f;
        int tileSize = 8;
        int configuredAlpha = -1;
        bool waterEnabled =
            std::getenv("VULKAN_VISIBILITY_TEST_WATER") != nullptr;
        const SceneDocument* document = sceneDocument();
        if (document) {
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "rootHalfExtent", number) &&
                number > 0.0) {
                rootHalfExtent = static_cast<float>(number);
            }
            if (sceneJsonReadNumber(document->sceneConfiguration, "tileSize",
                                    number) && number >= 1.0) {
                tileSize = static_cast<int>(std::llround(number));
            }
            if (const geojson::Value* alpha =
                    document->configMember("alphaMaterial");
                alpha && sceneJsonIsFiniteNumber(*alpha) &&
                alpha->number >= 0.0) {
                configuredAlpha =
                    static_cast<int>(std::llround(alpha->number));
            }
            bool docWater = false;
            if (sceneJsonReadBool(document->sceneConfiguration,
                                  "optionalWater", docWater)) {
                waterEnabled = waterEnabled || docWater;
            }
        }
        // 1024 m half-extent keeps every stamped box's conservative bounding
        // sphere inside the root cube, so the octree never doubles the root
        // and the test table stays small.
        layer.setMin(glm::vec3(-rootHalfExtent));
        layer.setLength(2.0f * rootHalfExtent);
        layer.reset();
        if (octrees.size() > 1 && octrees[1]) {
            octrees[1]->setMin(glm::vec3(-rootHalfExtent));
            octrees[1]->setLength(2.0f * rootHalfExtent);
            octrees[1]->reset();
        }

        int alphaMat = configuredAlpha;
        if (alphaMat < 0) alphaMat = alphaMaterialIndex();
        const int alphaBrush = alphaMat >= 0 ? alphaMat : 7;
        if (alphaMat < 0) {
            std::cerr << "[VisibilityTest] alpha material unavailable "
                         "(set VULKAN_VISIBILITY_TEST or load the visibility "
                         "document at startup); using opaque fallback\n";
        }
        Simplifier simplifier(0.05f);

        auto stampBox = [&](glm::vec3 mn, glm::vec3 mx, int material,
                            const char* label) {
            BoundingBox box(mn, mx);
            Transformation model(box.getLength() * 0.5f, box.getCenter(),
                                 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction function(model, tileSize);
            layer.apply(AddSignedDistanceOperation(), function,
                        SimpleBrush(material), TriplanarMappingPainter(),
                        tileSize, simplifier, update, remove);
            std::cout << "\tvisibility test: " << label << std::endl;
        };

        bool usedDocumentObjects = false;
        if (document) {
            if (!document->objects.empty()) {
                usedDocumentObjects = true;
                for (const geojson::Value& object : document->objects) {
                    if (!object.isObject()) continue;
                    std::string shapeName;
                    if (sceneJsonReadString(object, "shape", shapeName) &&
                        shapeName != "box") {
                        continue;
                    }
                    glm::vec3 minimum(0.0f), maximum(0.0f);
                    if (!sceneJsonReadVec3(sceneJsonMember(object, "min"),
                                           minimum) ||
                        !sceneJsonReadVec3(sceneJsonMember(object, "max"),
                                           maximum)) {
                        continue;
                    }
                    int material = 7;
                    if (const geojson::Value* brush =
                            sceneJsonMember(object, "brush");
                        brush && brush->isObject()) {
                        std::string kind;
                        sceneJsonReadString(*brush, "kind", kind);
                        if (kind == "alpha") {
                            material = alphaBrush;
                        } else {
                            double number = 0.0;
                            if (sceneJsonReadNumber(*brush, "index", number))
                                material = static_cast<int>(std::llround(number));
                        }
                    }
                    std::string label;
                    if (!sceneJsonReadString(object, "label", label))
                        sceneJsonReadString(object, "id", label);
                    if (label.empty()) label = "box";
                    stampBox(minimum, maximum, material, label.c_str());
                }
            }
        }

        if (!usedDocumentObjects) {
            // Opaque backdrop behind every transparent layer.
            stampBox(glm::vec3(-260.0f, -200.0f, -280.0f),
                     glm::vec3( 260.0f,  200.0f, -240.0f), 7, "opaque backdrop");
            // Three overlapping solid plates with alpha-transparent texture:
            // front-to-back the camera at +Z crosses plate 1, plate 2, plate 3,
            // then the opaque backdrop.
            stampBox(glm::vec3(-200.0f, -150.0f,  112.0f),
                     glm::vec3( 200.0f,  150.0f,  128.0f), alphaBrush, "alpha plate 1");
            stampBox(glm::vec3(-200.0f, -150.0f,   12.0f),
                     glm::vec3( 200.0f,  150.0f,   28.0f), alphaBrush, "alpha plate 2");
            stampBox(glm::vec3(-200.0f, -150.0f,  -92.0f),
                     glm::vec3( 200.0f,  150.0f,  -76.0f), alphaBrush, "alpha plate 3");
            // Opaque foreground occluders framing the transparent stack so both
            // the opaque fast path and transparent accumulation are visible at once.
            stampBox(glm::vec3(-320.0f, -220.0f, 180.0f),
                     glm::vec3(-240.0f,  220.0f, 220.0f), 7, "opaque left post");
            stampBox(glm::vec3( 240.0f, -220.0f, 180.0f),
                     glm::vec3( 320.0f,  220.0f, 220.0f), 7, "opaque right post");
        }

        // Optional continuation test: a water-root slab behind the transparent
        // solid plates and in front of the opaque backdrop. Layer 1 is the
        // scene's transparent/water layer; the raymarch table marks it as a
        // water root from the layer renderer type. This exercises the compact
        // primary continuation across a transparent solid -> later water
        // boundary without changing the default validation image.
        if (waterEnabled && octrees.size() > 1 && octrees[1] != nullptr) {
            Octree& waterLayer = *octrees[1];
            Octree::OctreeNodeDataHandler waterUpdate = update;
            Octree::OctreeNodeDataHandler waterRemove = remove;
            if (updateHandlers.size() > 1) waterUpdate = updateHandlers[1];
            if (deleteHandlers.size() > 1) waterRemove = deleteHandlers[1];
            auto stampWater = [&](glm::vec3 mn, glm::vec3 mx, int material,
                                  const char* label) {
                BoundingBox box(mn, mx);
                Transformation model(box.getLength() * 0.5f, box.getCenter(),
                                     0.0f, 0.0f, 0.0f);
                BoxDistanceFunction function(model, tileSize);
                waterLayer.apply(AddSignedDistanceOperation(), function,
                                 SimpleBrush(material), TriplanarMappingPainter(),
                                 tileSize, simplifier, waterUpdate, waterRemove);
                std::cout << "\tvisibility test: " << label << std::endl;
            };
            // Behind plate 3 (-92..-76) and in front of the backdrop
            // (-280..-240); the top is the water interface the compact path
            // shades when the alpha plates let the primary ray through.
            // Horizontal top interface (water roots reject vertical sides) at
            // y=0 behind plate 3, with the slab extending downward. The
            // optional camera below looks down through the alpha plates and
            // crosses this top face after them.
            stampWater(glm::vec3(-400.0f, -200.0f, -150.0f),
                       glm::vec3( 400.0f,    0.0f, -100.0f), 0,
                       "water continuation slab (VULKAN_VISIBILITY_TEST_WATER)");
        }
    }

    SceneCameraPose cameraPose() const override {
        bool water = std::getenv("VULKAN_VISIBILITY_TEST_WATER") != nullptr;
        glm::vec3 position(0.0f, 300.0f, 520.0f);
        float yawDeg = 0.0f;
        float pitchDeg = -25.0f;
        float rollDeg = 0.0f;
        if (const SceneDocument* document = sceneDocument()) {
            bool docWater = false;
            if (sceneJsonReadBool(document->sceneConfiguration,
                                  "optionalWater", docWater)) {
                water = water || docWater;
            }
            if (const geojson::Value* camera =
                    document->configMember("waterCamera");
                camera && camera->isObject()) {
                sceneJsonReadVec3(sceneJsonMember(*camera, "position"),
                                  position);
                double number = 0.0;
                if (sceneJsonReadNumber(*camera, "yawDeg", number))
                    yawDeg = static_cast<float>(number);
                if (sceneJsonReadNumber(*camera, "pitchDeg", number))
                    pitchDeg = static_cast<float>(number);
                if (sceneJsonReadNumber(*camera, "rollDeg", number))
                    rollDeg = static_cast<float>(number);
            }
        }
        if (water) {
            // Look down through the alpha plates onto the optional water top
            // face behind them.
            return makeSceneCameraPose(position, yawDeg, pitchDeg, rollDeg);
        }
        return makeSceneCameraPose(glm::vec3(0.0f, 0.0f, 520.0f),
                                   0.0f, 0.0f, 0.0f);
    }
};
