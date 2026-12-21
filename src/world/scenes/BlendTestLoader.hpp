#pragma once

#include <algorithm>
#include <cmath>
#include <iostream>

#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"

// Focused visual acceptance scene for smooth secondary-SDF blending. Five
// primary spheres are centred on five adjacent pattern cells; each is painted
// with a dedicated 0/0.25/0.5/0.75/1 blend material. The primary sphere sits at
// the blended shape envelope (the source sphere radius and the cone/cylinder
// corner radius both touch it), so Intersection shows the pure source and
// destination geometry instead of a sphere-clipped or a periodic union.
//
// The loader uses pattern material slots 8..12 (icosahedron..stellated
// icosahedron), five of the fourteen reserved pattern materials. The later
// ridged-noise slot (13) is not part of this five-value blend set.
// app::SceneMaterialOverrides::applyBlendTest() overwrites their source/target/dimensions
// after the normal catalogue defaults; this class only owns geometry and the
// material indices.
class BlendTestLoader : public SceneLoaderCallback {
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

        float repeat = 200.0f;
        float primaryRadius = 49.5f;
        int patternBaseSlot = 8;
        int slabBrush = 7;
        int tileSize = 8;
        if (const SceneDocument* document = sceneDocument()) {
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration, "repeat",
                                    number) && number > 0.0)
                repeat = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "primaryRadius", number) && number > 0.0)
                primaryRadius = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "patternMaterialBaseSlot", number) &&
                number >= 0.0)
                patternBaseSlot = static_cast<int>(std::llround(number));
            if (sceneJsonReadNumber(document->sceneConfiguration, "slabBrush",
                                    number))
                slabBrush = static_cast<int>(std::llround(number));
            if (sceneJsonReadNumber(document->sceneConfiguration, "tileSize",
                                    number) && number >= 1.0)
                tileSize = std::max(1, static_cast<int>(std::llround(number)));
        }
        const float kRepeat = repeat;
        const float kPrimaryRadius = primaryRadius;
        const int kTileSize = tileSize;
        Simplifier simplifier(0.05f);

        // A simple ground plane anchors the five spheres for shadows and
        // orientation. It is not a pattern material.
        {
            BoundingBox box(glm::vec3(-1100.0f, -40.0f, -300.0f),
                            glm::vec3( 1100.0f,   0.0f,  500.0f));
            Transformation model(box.getLength() * 0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function(model, 16);
            layer.apply(AddSignedDistanceOperation(), function,
                        SimpleBrush(slabBrush),
                        TriplanarMappingPainter(), 16, simplifier, update, remove);
            std::cout << "\tblend test: slab" << std::endl;
        }

        static const char* labels[] = {
            "blend 0.00", "blend 0.25", "blend 0.50",
            "blend 0.75", "blend 1.00"
        };
        for (int i = 0; i < 5; ++i) {
            // Pattern cell centres for q = p / repeat: local zero is at
            // (n + 0.5) * repeat. The primary is a small sphere inside every
            // source/target shape, so the Union of primary and pattern is the
            // pure blended solid. Using Union (not Intersection) keeps the
            // evaluated shape outside the coarse primary solid, avoiding
            // cell-boundary misses for surfaces hidden inside a larger base.
            const glm::vec3 center((static_cast<float>(i) + 0.5f) * kRepeat,
                                   kRepeat * 0.5f,
                                   kRepeat * 0.5f);
            Transformation model(glm::vec3(kPrimaryRadius), center, 0, 0, 0);
            SphereDistanceFunction sphere(model, static_cast<float>(kTileSize));
            layer.apply(AddSignedDistanceOperation(), sphere,
                        SimpleBrush(static_cast<int>(patternMaterialBase_) +
                                    patternBaseSlot + i),
                        TriplanarMappingPainter(), kTileSize, simplifier,
                        update, remove);
            std::cout << "\tblend test: sphere " << labels[i] << std::endl;
        }

    }

    SceneCameraPose cameraPose() const override {
        return makeSceneCameraPose(glm::vec3(500.0f, 300.0f, 1000.0f),
                                   0.0f, -12.0f, 0.0f);
    }

private:
    size_t patternMaterialBase_ = 0;
};
