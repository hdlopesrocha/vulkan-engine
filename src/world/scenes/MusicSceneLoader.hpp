#pragma once

#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/MusicScene.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/CapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"

// SceneLoaderCallback that stamps the MusicScene capsule layout. Pattern
// materials are configured by MyApp before the background build starts.
class MusicSceneLoader : public SceneLoaderCallback {
public:
    void setPatternMaterialBase(size_t base) { patternMaterialBase_ = base; }

    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers
    ) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& layer = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        // The raymarch starts from the layer root cube; the framing camera
        // (z = 950) must be inside it or outside-root rays skip geometry.
        {
            constexpr float kRootHalfExtent = 1024.0f;
            layer.setMin(glm::vec3(-kRootHalfExtent));
            layer.setLength(2.0f * kRootHalfExtent);
            layer.reset();
        }

        const int tileSize = 8;
        Simplifier simplifier(0.05f);
        // Capsule layout is declared as objects in assets/scenes/music.vkscene;
        // fall back to the built-in descriptor for synthetic/legacy loads.
        std::vector<MusicScene::Capsule> declared;
        if (const SceneDocument* document = sceneDocument()) {
            for (const geojson::Value& object : document->objects) {
                if (!object.isObject()) continue;
                std::string shape;
                if (sceneJsonReadString(object, "shape", shape) &&
                    shape != "capsule") {
                    continue;
                }
                MusicScene::Capsule capsule;
                if (!sceneJsonReadVec3(sceneJsonMember(object, "a"), capsule.a) ||
                    !sceneJsonReadVec3(sceneJsonMember(object, "b"), capsule.b)) {
                    continue;
                }
                double number = 0.0;
                if (sceneJsonReadNumber(object, "radius", number) && number > 0.0)
                    capsule.radius = static_cast<float>(number);
                if (sceneJsonReadNumber(object, "pattern", number))
                    capsule.pattern = std::max(
                        1, static_cast<int>(std::llround(number)));
                declared.push_back(capsule);
            }
        }
        const int capsuleCount = declared.empty()
                                     ? MusicScene::kCapsuleCount
                                     : static_cast<int>(declared.size());
        const auto& builtin = MusicScene::capsules();
        for (int i = 0; i < capsuleCount; ++i) {
            const MusicScene::Capsule& c =
                declared.empty() ? builtin[static_cast<size_t>(i)]
                                 : declared[static_cast<size_t>(i)];
            Transformation model(glm::vec3(1.0f), glm::vec3(0.0f), 0.0f, 0.0f, 0.0f);
            CapsuleDistanceFunction capsule(c.a, c.b, c.radius, model, tileSize);
            const int patternSlot = (c.pattern - 1) % MusicScene::kPatternCount;
            layer.apply(AddSignedDistanceOperation(), capsule,
                        SimpleBrush(static_cast<int>(patternMaterialBase_) + patternSlot),
                        TriplanarMappingPainter(), tileSize, simplifier,
                        update, remove);
            std::cout << "\tmusic scene: horizontal capsule " << i
                      << " pattern " << c.pattern << std::endl;
        }
    }

    SceneCameraPose cameraPose() const override {
        return MusicScene::cameraPose();
    }

private:
    size_t patternMaterialBase_ = 0;
};
