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

        int tileSize = 24;
        int slabBrush = 7;
        int gridColumns = 3;
        float spacingX = 150.0f;
        float spacingZ = 140.0f;
        float sweptScale = 64.0f;
        int patternCount = static_cast<int>(secondary_sdf::kCount) - 1;
        int explicitSweptBrushBase = -1;
        if (const SceneDocument* document = sceneDocument()) {
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration, "tileSize",
                                    number) && number >= 1.0)
                tileSize = std::max(1, static_cast<int>(std::llround(number)));
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "slabBrush", number))
                slabBrush = static_cast<int>(std::llround(number));
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "gridColumns", number) && number >= 1.0)
                gridColumns = std::max(1, static_cast<int>(std::llround(number)));
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "gridSpacingX", number) && number > 0.0)
                spacingX = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "gridSpacingZ", number) && number > 0.0)
                spacingZ = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "sweptSphereScale", number) && number > 0.0)
                sweptScale = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "patternCount", number) &&
                number >= 1.0) {
                patternCount = std::clamp(
                    static_cast<int>(std::llround(number)), 1,
                    static_cast<int>(secondary_sdf::kCount) - 1);
            }
            if (const geojson::Value* brushBase =
                    document->configMember("sweptSphereBrushBase")) {
                if (brushBase->type == geojson::Value::Type::Number &&
                    sceneJsonIsFiniteNumber(*brushBase) &&
                    brushBase->number >= 0.0) {
                    explicitSweptBrushBase =
                        static_cast<int>(std::llround(brushBase->number));
                }
            }
        }
        const int sweptBrushBase = explicitSweptBrushBase >= 0
            ? explicitSweptBrushBase : static_cast<int>(patternMaterialBase_);
        const int gridRows = std::max(
            1, (patternCount + gridColumns - 1) / gridColumns);
        const float gridCenterX = 0.5f * static_cast<float>(gridColumns - 1);
        const float gridCenterZ = 0.5f * static_cast<float>(gridRows - 1);
        Simplifier simplifier(0.05f);
        {
            BoundingBox box(glm::vec3(-256.0f, -64.0f, -256.0f),
                            glm::vec3( 256.0f,   0.0f,  256.0f));
            Transformation model(box.getLength() * 0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function(model, tileSize);
            layer.apply(AddSignedDistanceOperation(), function,
                        SimpleBrush(slabBrush),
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
        // Swept spheres in gridColumns x gridRows order like the pattern enum.
        for (int i = 0; i < patternCount; ++i) {
            const float x = (static_cast<float>(i % gridColumns) - gridCenterX) * spacingX;
            const float z = (static_cast<float>(i / gridColumns) - gridCenterZ) * spacingZ;
            Transformation model(glm::vec3(sweptScale),
                                 glm::vec3(x, 64.0f, z),
                                 0.0f, 0.0f, 0.0f);
            TaperedCapsuleDistanceFunction trail(
                glm::vec3(0.0f, -1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                0.0f, 1.0f, model, tileSize);
            layer.apply(AddSignedDistanceOperation(), trail,
                        SimpleBrush(sweptBrushBase + i),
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
