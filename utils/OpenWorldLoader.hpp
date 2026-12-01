#pragma once

#include <iostream>

#include "SceneLoaderCallback.hpp"
#include "../space/Octree.hpp"

// Terrain: the IQ-style procedural height field turned into an SDF heightmap.
#include "../math/OpenWorldSurface.hpp"
#include "../math/HeightMap.hpp"
#include "../sdf/primitives/HeightMapDistanceFunction.hpp"
#include "../sdf/primitives/BoxDistanceFunction.hpp"
#include "../sdf/primitives/OctreeDifferenceFunction.hpp"
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/operations/IntersectedDistanceFunction.hpp"

// Shared brushes / texture projection used by the procedural loaders.
#include "../brushPainters/LandBrush.hpp"
#include "../brushPainters/NormalBrush.hpp"
#include "../textureCoordPainters/TriplanarMappingPainter.hpp"

// Open World scene loader.
//
// The landscape is generated with Inigo Quilez's terrain recipe
// (math/OpenWorldSurface): domain-warped fBm with ridged multifractal
// mountains, sampled as a height field y = f(x, z). The SDF is that same
// heightmap, using the engine's existing heightmap path:
//
//   HeightMap(surface, mapBox, tileSize)      -> per-column height + normal
//   HeightMapDistanceFunction(&heightMap)     -> signed distance to the surface
//   IntersectedDistanceFunction(hm, mapBox)   -> finite island (prunes the clip)
//
// Water reuses the construction from MainSceneLoader: the transparent Water
// layer stamps a box whose top is the water plane, minus the opaque terrain
// octree (OctreeDifferenceFunction), so water only exists wherever the island
// does not reach the surface. That keeps the shoreline exact and lets the
// water renderer compute depth from the terrain SDF.
class OpenWorldLoader : public SceneLoaderCallback {
public:
    // Tessellation frontier (world units), matching MainSceneLoader's terrain
    // resolution. The map is 256 tiles across: 8192 x 8192 world units.
    static constexpr int kTileSize = 32;
    static constexpr int kTiles = 256;
    static constexpr float kHalfExtent = 0.5f * kTileSize * kTiles;
    // Vertical clip of the landscape. The sea floor sits near the bottom; the
    // top leaves room for the tallest ridged peaks.
    static constexpr float kMinY = -1024.0f;
    static constexpr float kMaxY = 1536.0f;
    static constexpr float kWaterLevel = 0.0f;

    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers
    ) override {
        if (octrees.empty() || !octrees[0]) return;

        // Layer 0 = opaque terrain, layer 1 = transparent water (the default
        // LocalScene layout). Extra layers stay empty for brushes.
        Octree& opaqueLayer = *octrees[0];
        Octree::OctreeNodeDataHandler opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler opaqueDeleteHandler;
        if (!updateHandlers.empty()) opaqueUpdateHandler = updateHandlers[0];
        if (!deleteHandlers.empty()) opaqueDeleteHandler = deleteHandlers[0];

        Octree* transparentPtr = octrees.size() > 1 ? octrees[1] : nullptr;
        Octree::OctreeNodeDataHandler transparentUpdateHandler =
            opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler transparentDeleteHandler =
            opaqueDeleteHandler;
        if (updateHandlers.size() > 1) transparentUpdateHandler = updateHandlers[1];
        if (deleteHandlers.size() > 1) transparentDeleteHandler = deleteHandlers[1];

        Simplifier simplifier(0.05f);
        LandBrush landBrush;
        TriplanarMappingPainter painter;

        const BoundingBox mapBox(
            glm::vec3(-kHalfExtent, kMinY, -kHalfExtent),
            glm::vec3(kHalfExtent, kMaxY, kHalfExtent));

        {
            std::cout << "\tOpenWorld.loadScene: landscape (IQ fBm + warp + ridges)"
                      << std::endl;

            OpenWorldSurface::Parameters surfaceParameters;
            surfaceParameters.extent = kHalfExtent;
            surfaceParameters.waterLevel = kWaterLevel;
            OpenWorldSurface surface(surfaceParameters);

            HeightMap heightMap(surface, mapBox, static_cast<float>(kTileSize));
            HeightMapDistanceFunction heightMapFunction(&heightMap);

            // The heightmap itself is infinite; the box makes the landscape
            // finite so the octree (and the water clip) has a bounded domain.
            const Transformation mapModel(mapBox.getLength() * 0.5f,
                                          mapBox.getCenter(), 0, 0, 0);
            BoxDistanceFunction mapBoundary(mapModel, kTileSize);
            IntersectedDistanceFunction terrain(heightMapFunction, mapBoundary);

            opaqueLayer.apply(AddSignedDistanceOperation(), terrain, landBrush,
                              painter, static_cast<float>(kTileSize), simplifier,
                              opaqueUpdateHandler, opaqueDeleteHandler);
        }

        if (transparentPtr != nullptr) {
            std::cout << "\tOpenWorld.loadScene: water" << std::endl;
            Octree& transparentLayer = *transparentPtr;

            // Water fills the map box up to the water plane, minus the island.
            // The bias keeps the water clip a couple of tiles inside the
            // terrain clip, exactly like MainSceneLoader's water layer, so the
            // two finite domains cannot leave a visible sliver at the edge.
            BoundingBox waterBox = mapBox;
            const float bias = static_cast<float>(kTileSize) * 2.0f;
            waterBox.setMax(mapBox.getMax() - glm::vec3(bias));
            waterBox.setMin(mapBox.getMin() + glm::vec3(bias));
            waterBox.setMaxY(kWaterLevel);
            waterBox.setMinY(mapBox.getMinY() * 0.5f);

            // NormalBrush material 0 keeps the authored water material; the
            // water renderer owns the final look per material slot.
            NormalBrush waterBrush(0, glm::vec3(0.5f, 0.5f, 0.5f));
            OctreeDifferenceFunction water(&opaqueLayer, waterBox, bias);
            transparentLayer.apply(AddSignedDistanceOperation(), water,
                                   waterBrush, painter,
                                   static_cast<float>(kTileSize), simplifier,
                                   transparentUpdateHandler,
                                   transparentDeleteHandler);
        }
    }

    SceneCameraPose cameraPose() const override {
        // Ocean foreground inside the map, looking across the island at the
        // mountain range. The camera stays inside the octree root so the
        // raymarch paths start from a valid domain.
        return makeSceneCameraPose(glm::vec3(0.0f, 1000.0f, 3800.0f),
                                   0.0f, -10.0f, 0.0f);
    }
};
