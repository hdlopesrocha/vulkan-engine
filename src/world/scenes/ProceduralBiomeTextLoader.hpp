#pragma once

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/ProceduralBiomeTextLayout.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/text/TextObject.hpp"
#include "src/core/types/BrushIndex.hpp"

// Dedicated cinematic scene for the "procedural" biome-text film. The word is
// built as a multi-glyph font SDF (text::TextObject -> TextDistanceFunction)
// stamped into the opaque octree with the reserved lab brush. The live 8-biome
// procedural Lab composition (set 0 binding 46) is owned/applied by
// ProceduralBiomeTextRuntime, so time-varying biome bands and flowing textures
// shade the letter geometry without rebuilding the octree.
class ProceduralBiomeTextLoader : public SceneLoaderCallback {
public:
    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        using namespace biome_text_layout;
        if (octrees.empty() || !octrees[0]) return;
        Octree& opaque = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        const float rootHalf = kRootHalfExtent;
        const glm::vec3 rootMin(-rootHalf);
        opaque.setMin(rootMin);
        opaque.setLength(2.0f * rootHalf);
        opaque.reset();
        for (size_t i = 1; i < octrees.size(); ++i) {
            Octree* extra = octrees[i];
            if (!extra) continue;
            extra->setMin(rootMin);
            extra->setLength(2.0f * rootHalf);
            extra->reset();
            if (extra->root) {
                extra->root->setType(SpaceType::Empty);
                extra->root->setBrush(DISCARD_BRUSH_INDEX);
            }
        }

        const Simplifier simplifier(0.02f);
        const TriplanarMappingPainter painter(glm::vec2(0.01f));

        // Stone ground slab the word stands on, extended toward the camera so
        // the foreground below the plinth is real ground instead of sky void.
        {
            const glm::vec3 center(0.0f, 0.2f, 6.0f);
            const glm::vec3 half(50.0f, 1.2f, 44.0f);
            Transformation model(half, center, 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction shape(model, kGroundTileSize);
            opaque.apply(AddSignedDistanceOperation(), shape, SimpleBrush(57),
                         painter, kGroundTileSize, simplifier, update, remove);
            std::cout << "\tprocedural biome text: ground slab stamped (base 57)\n";
        }
        // A few dark natural rock masses frame the backdrop.
        auto stampRock = [&](const glm::vec3& center, const glm::vec3& radii,
                             int base) {
            Transformation model(radii, center, 0.0f, 0.0f, 0.0f);
            SphereDistanceFunction shape(model, 1.5f);
            opaque.apply(AddSignedDistanceOperation(), shape, SimpleBrush(base),
                         painter, 1.5f, simplifier, update, remove);
        };
        stampRock(glm::vec3(-29.0f, 2.4f, -14.0f), glm::vec3(9.0f, 6.0f, 8.0f), 12);
        stampRock(glm::vec3(30.0f, 3.0f, -17.0f), glm::vec3(11.0f, 7.5f, 9.5f), 15);
        stampRock(glm::vec3(12.0f, 1.4f, -24.0f), glm::vec3(14.0f, 5.0f, 8.0f), 14);
        stampRock(glm::vec3(-38.0f, 1.0f, -26.0f), glm::vec3(16.0f, 5.5f, 9.0f), 57);

        // Build the multi-glyph font SDF at the shared word dimensions.
        text::TextObject textObject;
        text::TextObject::Config& cfg = textObject.config();
        cfg.enabled = true;
        cfg.fontPath = kFont;
        cfg.text = kText;
        cfg.heightMeters = 10.0f;
        cfg.widthMeters = 0.0f;
        cfg.depthMeters = kWordDepth;
        cfg.position = glm::vec3(0.0f);
        if (!textObject.rebuild()) {
            std::cerr << "\tprocedural biome text: text build failed: "
                      << textObject.error() << std::endl;
            return;
        }
        const text::TextStats probe = textObject.stats();
        const float naturalHeightEm = std::max(probe.naturalHeightEm, 1.0e-4f);
        cfg.heightMeters = kWordHeight / naturalHeightEm;
        cfg.widthMeters = kWordWidth;
        cfg.depthMeters = kWordDepth;
        cfg.position = glm::vec3(0.0f, kWordCenterY, kWordCenterZ);
        if (!textObject.rebuild()) {
            std::cerr << "\tprocedural biome text: text rebuild failed: "
                      << textObject.error() << std::endl;
            return;
        }
        const text::TextDistanceFunction* field = textObject.cpuSdf();
        if (!field) {
            std::cerr << "\tprocedural biome text: no CPU text field\n";
            return;
        }
        const BoundingBox& bounds = textObject.bounds();
        std::cout << "\tprocedural biome text: word=\"" << kText << "\" glyphs="
                  << textObject.stats().glyphCount << " width="
                  << textObject.stats().widthMeters << " height="
                  << textObject.stats().heightMeters << " depth="
                  << textObject.stats().depthMeters << " boundsMin=("
                  << bounds.getMin().x << "," << bounds.getMin().y << ","
                  << bounds.getMin().z << ") boundsMax=(" << bounds.getMax().x
                  << "," << bounds.getMax().y << "," << bounds.getMax().z
                  << ") brush=" << makeLabBrush() << std::endl;
        opaque.apply(AddSignedDistanceOperation(), *field, SimpleBrush(makeLabBrush()),
                     painter, kTileSize, simplifier, update, remove);
    }

    SceneCameraPose cameraPose() const override {
        SceneCameraPose pose = makeSceneCameraPose(
            glm::vec3(0.0f, 6.4f, 48.0f), 0.0f, -0.6f, 0.0f);
        pose.farPlane = 800.0f;
        return pose;
    }
};
