#pragma once

#include <cstdint>
#include <unordered_set>
#include <utility>

#include <glm/glm.hpp>

#include "../events/IEventHandler.hpp"
#include "../math/GradientPerlinSurface.hpp"
#include "../math/HeightMap.hpp"
#include "../sdf/primitives/HeightMapDistanceFunction.hpp"
#include "../space/Octree.hpp"

class Settings;

// Camera-following terrain for the procedural Main scene.
//
// The initial Main scene is a finite heightmap clipped to its map box. This
// listener keeps that same height field populated in a horizontal radius
// around the camera (Settings::infiniteTerrainRadius, default 1024 m), so the
// map keeps extending as the camera travels.
//
// Only cells that have never been generated are stamped. New terrain is
// combined with Octree::apply(AddSignedDistanceOperation), i.e. a boolean
// union: it can add a surface where none existed, but it never removes or
// replaces any shape already in the octree (brushes, islands, props). Cells
// are recorded in a 2D coverage grid so a later camera pass does not re-stamp
// an already generated region (and therefore cannot refill a brush cut).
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
                            const BoundingBox& mapBox,
                            float tileSize,
                            float height);

    // IEventHandler: camera movement. Only the position matters; rotation
    // changes do not affect terrain coverage.
    void onEvent(const EventPtr& event) override;

    // Mark the already-built finite Main map footprint as generated so the
    // listener never re-stamps it. Cell centres are tested against the box.
    void markLoadedRegion(const BoundingBox& box);

    // The host rebuilds its change collectors on a tab switch. The listener
    // captures the current collector lambdas, so it must be rebound before it
    // is re-subscribed (see SceneLoaderCallback::rebindEventHandlers).
    void setLayerHandlers(Octree::OctreeNodeDataHandler updateHandler,
                          Octree::OctreeNodeDataHandler deleteHandler) {
        updateHandler_ = std::move(updateHandler);
        deleteHandler_ = std::move(deleteHandler);
    }

    bool hasPending() const { return pending_; }
    glm::vec3 pendingCenter() const { return pendingCenter_; }
    Octree& opaqueLayer() const { return opaqueLayer_; }

    // Generates every not-yet-loaded cell within the configured radius around
    // the pending camera position. Returns true when octree content was
    // applied (the host must then dispatch that layer's change collector).
    bool applyPending();

    // The exact height field used by the initial Main map, so the loader can
    // build the finite map and the live extension from identical parameters.
    HeightMapDistanceFunction& heightMapFunction() { return heightMapFunction_; }
    const HeightMapDistanceFunction& heightMapFunction() const { return heightMapFunction_; }

private:
    // Coverage resolution. Independent of the camera radius: a larger radius
    // simply selects more cells, while the cell border stays at a fixed world
    // scale so the generated footprint does not get coarser when the user
    // increases the radius.
    static constexpr float kCellSize = 128.0f;

    static uint64_t cellKey(int ix, int iz) {
        return (static_cast<uint64_t>(static_cast<uint32_t>(ix)) << 32)
             | static_cast<uint32_t>(iz);
    }

    bool isLoaded(int ix, int iz) const {
        return loadedCells_.find(cellKey(ix, iz)) != loadedCells_.end();
    }
    void setLoaded(int ix, int iz) { loadedCells_.insert(cellKey(ix, iz)); }

    Octree& opaqueLayer_;
    Octree::OctreeNodeDataHandler updateHandler_;
    Octree::OctreeNodeDataHandler deleteHandler_;
    Settings& settings_;

    // Initial-map domain: only the Y bounds are used for live cell clips; the
    // horizontal extent only records the already-generated footprint.
    BoundingBox mapBox_;
    float tileSize_;

    // Same terrain function/parameters as MainSceneLoader's initial map.
    // Declaration order matters: HeightMap references heightSurface_ and the
    // distance function references heightMap_.
    GradientPerlinSurface heightSurface_;
    HeightMap heightMap_;
    HeightMapDistanceFunction heightMapFunction_;

    std::unordered_set<uint64_t> loadedCells_;
    glm::vec3 lastLoadCenter_{0.0f};
    bool hasLastLoadCenter_ = false;

    bool pending_ = false;
    glm::vec3 pendingCenter_{0.0f};
};
