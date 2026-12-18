#pragma once

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"

// Focused deterministic scene for secondary-SDF displacement: a neutral slab
// and fourteen swept directional spheres, one per non-texture pattern. The
// objects use the same swept-envelope construction as the catalogue entries;
// the patterns themselves are GPU-only material state.
class PatternTestLoader : public SceneLoaderCallback {
public:
    void setPatternMaterialBase(size_t base) { patternMaterialBase_ = base; }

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
            "icosahedron", "sphere", "cone", "cylinder",
            "stellated icosahedron", "ridged noise"
        };
        static_assert(sizeof(labels) / sizeof(labels[0]) ==
                          static_cast<size_t>(secondary_sdf::kCount - 1),
                      "pattern test labels must cover every non-texture pattern");
        // Fourteen swept spheres in a 3x5 grid, ordered like the pattern enum.
        for (int i = 0; i < secondary_sdf::kCount - 1; ++i) {
            const float x = static_cast<float>(i % 3 - 1) * 150.0f;
            const float z = static_cast<float>(i / 3 - 2) * 140.0f;
            Transformation model(glm::vec3(64.0f),
                                 glm::vec3(x, 64.0f, z),
                                 0.0f, 0.0f, 0.0f);
            TaperedCapsuleDistanceFunction trail(
                glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                0.0f, 1.0f, model, tileSize);
            layer.apply(AddSignedDistanceOperation(), trail,
                        SimpleBrush(static_cast<int>(patternMaterialBase_) + i),
                        TriplanarMappingPainter(), tileSize, simplifier,
                        update, remove);
            std::cout << "\tpattern test: swept sphere " << labels[i] << std::endl;
        }
    }

    SceneCameraPose cameraPose() const override {
        return makeSceneCameraPose(glm::vec3(0.0f, 240.0f, 700.0f),
                                   0.0f, -15.0f, 0.0f);
    }

private:
    size_t patternMaterialBase_ = 0;
};
