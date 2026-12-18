#pragma once

#include <iostream>

#include "SceneLoaderCallback.hpp"
#include "../space/Octree.hpp"
#include "../types/BrushIndex.hpp"
#include "../math/BrushMode.hpp"

// Terrain: the IQ fBM SDF field (math/OpenWorldSurface) clipped to the map box.
#include "../math/OpenWorldSurface.hpp"
#include "../sdf/primitives/BoxDistanceFunction.hpp"
#include "../sdf/primitives/OctreeDifferenceFunction.hpp"
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/operations/IntersectedDistanceFunction.hpp"

// Shared brushes / texture projection used by the procedural loaders.
#include "../painters/brush/LandBrush.hpp"
#include "../painters/brush/NormalBrush.hpp"
#include "../painters/brush/SimpleBrush.hpp"
#include "../painters/textureCoordinates/TriplanarMappingPainter.hpp"

// Open World scene loader.
//
// The landscape is generated directly as a signed distance field with Inigo
// Quilez's fBM SDF construction (math/OpenWorldSurface). Its noise parameters
// mirror MainSceneLoader's HeightMap noise (amplitude 2048, frequency 1/4096,
// offset -64, 16 octaves, gain 0.5). The default BaseShape::CappedCylinder
// keeps the exact same map top surface (and original sphere radii) while
// filling every vertical column below it toward -Y; the map-box intersection
// below bounds those capped columns and keeps every offshoot attached to the
// main land volume (no detached overhangs/flyovers). Pass
// OpenWorldSurface::BaseShape::Sphere in the surface Parameters for the
// original random-sphere lattice with its overhangs.
//
//   OpenWorldSurface                         -> infinite terrain SDF
//   IntersectedDistanceFunction(surface,box) -> finite map domain (prunes clip)
//
// Water reuses the construction from MainSceneLoader: the transparent Water
// layer stamps a box whose top is the water plane, minus the opaque terrain
// octree (OctreeDifferenceFunction), so water only exists wherever the terrain
// does not reach the surface. That keeps the shoreline exact and lets the
// water renderer compute depth from the terrain SDF.
class OpenWorldLoader : public SceneLoaderCallback {
public:
    // Real-world scale (world units are metres): a 16 m tessellation
    // frontier and 512 tiles across give an 8,192 m (8.2 km) square map.
    // The octree subdivision lands exactly on 16 m leaves, so the tree is
    // not oversampled.
    static constexpr float kTileSize = 16.0f;
    static constexpr int kTiles = 512; // 16 m * 512 tiles = 8,192 m (8.2 km)
    static constexpr float kHalfExtent = 0.5f * kTileSize * kTiles; // 8,192 m
    // MainScene HeightMap noise relief (also used to frame the camera; the
    // actual terrain stays well below the nominal 2,048 m relief scale).
    static constexpr float kPeakHeight = 2048.0f;
    // Vertical clip around the fBM SDF field: below the base plane and above
    // the maximum possible octave stack extent.
    static constexpr float kMinY = -1024.0f;
    static constexpr float kMaxY = 4096.0f;
    static constexpr float kWaterLevel = 0.0f;

    // Optional explicit terrain brush/material index. Default -1 keeps the
    // Open World LandBrush sentinel classification exactly as before; the
    // Dynamic Materials scene sets a procedural material brush index here so
    // the complete Open World terrain configuration is reused unchanged while
    // its nodes reference the generated material through brushIndex.
    void setTerrainBrushIndex(int brushIndex) { terrainBrushIndex_ = brushIndex; }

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
        TriplanarMappingPainter painter;

        const BoundingBox mapBox(
            glm::vec3(-kHalfExtent, kMinY, -kHalfExtent),
            glm::vec3(kHalfExtent, kMaxY, kHalfExtent));

        {
            std::cout << "\tOpenWorld.loadScene: landscape (IQ fBM SDF, Main HeightMap noise parameters, capped-cylinder columns, biome-gated 0 m flattening, ridged erosion-mimic mountains)"
                      << std::endl;

            // Defaults mirror MainSceneLoader's HeightMap noise parameters:
            // GradientPerlinSurface(2048, 1/(256*16), -64), 16 octaves, 0.5
            // weight decay, with capped-cylinder columns preserving the same
            // map top surface while extending the land downward toward -Y.
            // Open World enables the biome-gated water-level flattening and
            // the ridged/erosion-mimicking mountain shaping on top of that
            // field; the small target lift keeps flat fields distinct from
            // the 0 m water zero set. Bake a conservative column grid over the
            // map bounds at tile resolution so fill queries are O(1); the map
            // box clips the columns.
            OpenWorldSurface::Parameters terrainParameters;
            terrainParameters.flattenOpenFields = true;
            terrainParameters.waterLevel = kWaterLevel;
            terrainParameters.flattenTargetOffset = 0.25f;
            terrainParameters.flattenBiomeScale = 1.0f / 1400.0f;
            terrainParameters.flattenBiomeThreshold = 0.52f;
            terrainParameters.flattenBiomeBlend = 0.12f;
            terrainParameters.ridgedMountains = true;
            terrainParameters.ridgeAmplitude = 520.0f;
            terrainParameters.ridgeFrequency = 1.0f / 900.0f;
            terrainParameters.ridgeOctaves = 5;
            terrainParameters.ridgeBiomeThreshold =
                terrainParameters.flattenBiomeThreshold;
            terrainParameters.ridgeBiomeBlend =
                terrainParameters.flattenBiomeBlend;
            OpenWorldSurface surface(terrainParameters, mapBox, kTileSize);

            const Transformation mapModel(mapBox.getLength() * 0.5f,
                                          mapBox.getCenter(), 0, 0, 0);
            BoxDistanceFunction mapBoundary(mapModel, kTileSize);
            IntersectedDistanceFunction terrain(surface, mapBoundary);

            auto stampTerrain = [&](const BrushPainter& brush) {
                opaqueLayer.apply(AddSignedDistanceOperation(), terrain, brush,
                                  painter, static_cast<float>(kTileSize),
                                  simplifier, opaqueUpdateHandler,
                                  opaqueDeleteHandler);
            };
            if (isValidBrush(terrainBrushIndex_)) {
                const bool procedural = isProceduralBrush(terrainBrushIndex_);
                std::cout << "\tOpenWorld.loadScene: "
                          << (procedural ? "procedural" : "explicit")
                          << " terrain brushIndex " << terrainBrushIndex_
                          << " (base " << brushBaseIndex(terrainBrushIndex_)
                          << ")" << std::endl;
                SimpleBrush explicitBrush(terrainBrushIndex_);
                stampTerrain(explicitBrush);
            } else {
                LandBrush landBrush;
                stampTerrain(landBrush);
            }
        }

        if (transparentPtr != nullptr) {
            std::cout << "\tOpenWorld.loadScene: water" << std::endl;
            Octree& transparentLayer = *transparentPtr;

            // Water fills the map box up to the water plane, minus the island.
            // The margin keeps the water clip a couple of tiles inside the
            // terrain clip, so the two finite domains cannot leave a visible
            // sliver at the edge. The terrain-difference bias itself is zero:
            // water must exist only where the terrain field is outside at the
            // water plane. A positive bias extends the water surface into the
            // solid terrain, so any coarse-LOD terrain error near sea level
            // leaks blue water through the land.
            BoundingBox waterBox = mapBox;
            const float margin = static_cast<float>(kTileSize) * 2.0f;
            waterBox.setMax(mapBox.getMax() - glm::vec3(margin));
            waterBox.setMin(mapBox.getMin() + glm::vec3(margin));
            waterBox.setMaxY(kWaterLevel);
            waterBox.setMinY(mapBox.getMinY() * 0.5f);

            // NormalBrush material 0 keeps the authored water material; the
            // water renderer owns the final look per material slot.
            NormalBrush waterBrush(0, glm::vec3(0.5f, 0.5f, 0.5f));
            OctreeDifferenceFunction water(&opaqueLayer, waterBox, 0.0f);
            transparentLayer.apply(AddSignedDistanceOperation(), water,
                                   waterBrush, painter,
                                   static_cast<float>(kTileSize), simplifier,
                                   transparentUpdateHandler,
                                   transparentDeleteHandler);
        }
    }

    SceneCameraPose cameraPose() const override {
        // Ocean foreground outside the coast, looking across the island at the
        // mountain range. The pose is expressed in summit heights / island
        // half-extents so it tracks the world scale; the 40 km far plane keeps
        // the whole 8.2 km map visible from that distance.
        SceneCameraPose pose = makeSceneCameraPose(
            glm::vec3(0.0f, 1.2f * kPeakHeight, 0.93f * kHalfExtent),
            0.0f, -10.0f, 0.0f);
        pose.farPlane = 40960.0f;
        return pose;
    }

private:
    int terrainBrushIndex_ = -1;
};
