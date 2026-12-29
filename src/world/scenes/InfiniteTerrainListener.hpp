#pragma once

#include <utility>

#include <glm/glm.hpp>

#include "src/core/events/IEventHandler.hpp"
#include "src/core/math/GradientPerlinSurface.hpp"
#include "src/core/math/HeightMap.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/geometry/sdf/primitives/HeightMapDistanceFunction.hpp"
#include "src/geometry/octree/Octree.hpp"

class MemoryBudgetController;

class Settings;

// Camera-following terrain for the procedural Main scene.
//
// The initial Main scene is a finite heightmap clipped to its map sphere. This
// listener keeps that same height field populated in a horizontal radius
// around the camera (Settings::infiniteTerrainRadius, default 1024 m), so the
// map keeps extending as the camera travels.
//
// One update stamps a single smooth volume (heightmap ∩ ellipsoid: the coverage
// radius horizontally, the map ball's radius vertically), never a grid of
// cells. Before stamping, a downward ray probes the octree at the leading
// edge of the movement: if that frontier already has a terrain surface, the
// loaded area already covers it and no work is done. New terrain is combined
// with Octree::apply(AddSignedDistanceOperation), i.e. a boolean union: it can
// add a surface where none existed, but it never removes or replaces any shape
// already in the octree (brushes, islands, props).
//
// The listener only records a pending request from onEvent(); the host calls
// applyPending() after the frame has been submitted, because an octree apply
// takes the tree's exclusive lock and can be expensive.
class InfiniteTerrainListener : public IEventHandler {
public:
    InfiniteTerrainListener(Octree& opaqueLayer,
                            Octree::OctreeNodeDataHandler updateHandler,
                            Octree::OctreeNodeDataHandler deleteHandler,
                            Settings& settings,
                            const BoundingSphere& mapBoundingVolume,
                            float tileSize,
                            float height);

    // IEventHandler: camera movement. Only the position matters; rotation
    // changes do not affect terrain coverage.
    void onEvent(const EventPtr& event) override;

    // The host rebuilds its change collectors on a tab switch. The listener
    // captures the current collector lambdas, so it must be rebound before it
    // is re-subscribed (see SceneContentBuilder::rebindEventHandlers).
    void setLayerHandlers(Octree::OctreeNodeDataHandler updateHandler,
                          Octree::OctreeNodeDataHandler deleteHandler) {
        updateHandler_ = std::move(updateHandler);
        deleteHandler_ = std::move(deleteHandler);
    }

    bool hasPending() const { return pending_; }
    Octree& opaqueLayer() const { return opaqueLayer_; }

    // Optional external budget controller; when null the opaque layer's
    // controller is used, so admission still follows the octree budget.
    void setMemoryBudgetController(MemoryBudgetController* controller) {
        memoryBudgetController_ = controller;
    }

    // Generates one heightmap volume around the pending camera position when
    // the octree frontier there is still empty. Returns true when octree
    // content was applied (the host must then dispatch that layer's change
    // collector).
    bool applyPending();

    // The exact height field used by the initial Main map, so the loader can
    // build the finite map and the live extension from identical parameters.
    HeightMapDistanceFunction& heightMapFunction() { return heightMapFunction_; }
    const HeightMapDistanceFunction& heightMapFunction() const { return heightMapFunction_; }

private:
    // Downward octree ray probe used as the occupancy test. True when a
    // terrain surface already exists at (x, z), i.e. that world region has
    // already been generated.
    bool isTerrainLoadedAt(float x, float z) const;

    Octree& opaqueLayer_;
    Octree::OctreeNodeDataHandler updateHandler_;
    Octree::OctreeNodeDataHandler deleteHandler_;
    Settings& settings_;

    // Initial-map domain: the sphere top supplies the ray origin and its Y
    // centre is where each live terrain sphere is centred.
    BoundingSphere mapBoundingVolume_;
    float tileSize_;

    // Same terrain function/parameters as HeightmapIslandTerrain's initial map.
    // Declaration order matters: HeightMap references heightSurface_ and the
    // distance function references heightMap_.
    GradientPerlinSurface heightSurface_;
    HeightMap heightMap_;
    HeightMapDistanceFunction heightMapFunction_;

    // Last occupancy-check centre (the movement threshold). A skipped check
    // never makes an unstamped volume look "loaded".
    glm::vec3 lastCheckCenter_{0.0f};
    bool hasLastCheckCenter_ = false;

    bool pending_ = false;
    glm::vec3 pendingCenter_{0.0f};
    MemoryBudgetController* memoryBudgetController_ = nullptr;
    std::uint64_t generatedRegionCount_ = 0;
};
