#include "InfiniteTerrainListener.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <utility>
#include <vector>

#include "../brushPainters/LandBrush.hpp"
#include "../events/CameraMovedEvent.hpp"
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/operations/IntersectedDistanceFunction.hpp"
#include "../textureCoordPainters/TriplanarMappingPainter.hpp"
#include "../types/Settings.hpp"

namespace {

// Finite union of axis-aligned cell boxes, used as the clip of
// heightmap ∩ unloadedCells. It is deliberately a plain finite SDF: the
// IntersectedDistanceFunction then keeps the heightfield's per-(x,z) column
// cache and only adds this clip's distance per query.
class CellUnionDistanceFunction final : public SignedDistanceFunction {
public:
    struct Cell {
        glm::vec3 center;
        glm::vec3 half;
    };

    explicit CellUnionDistanceFunction(std::vector<Cell> cells)
        : cells_(std::move(cells)) {
        glm::vec3 lo(std::numeric_limits<float>::max());
        glm::vec3 hi(std::numeric_limits<float>::lowest());
        for (const Cell& cell : cells_) {
            lo = glm::min(lo, cell.center - cell.half);
            hi = glm::max(hi, cell.center + cell.half);
        }
        bounds_ = BoundingBox(lo, hi);
        m_center = bounds_.getCenter();
        m_sphere = BoundingSphere(m_center, glm::length(hi - lo) * 0.5f);
    }

    float distance(const glm::vec3& p) const override {
        float best = std::numeric_limits<float>::max();
        for (const Cell& cell : cells_) {
            const glm::vec3 q = glm::abs(p - cell.center) - cell.half;
            const float outside = glm::length(glm::max(q, glm::vec3(0.0f)));
            const float inside = std::min(std::max(q.x, std::max(q.y, q.z)), 0.0f);
            best = std::min(best, outside + inside);
        }
        return best;
    }

    // The bounding box is only a coarse prune. Report Contains as Intersects:
    // a cube inside the box may still sit in a hole between cells, so the
    // octree must not take its "shape covers this cube" fast path.
    ContainmentType check(const BoundingCube& cube) const override {
        return bounds_.intersects(cube) ? ContainmentType::Intersects
                                        : ContainmentType::Disjoint;
    }

    bool isContained(const BoundingCube& cube) const override {
        // Octree::expand asks whether this shape fits inside the candidate
        // root cube. All cell boxes lie inside bounds_, so the clip fits when
        // the cube contains the bounds (not the other way around).
        return cube.contains(bounds_);
    }

    size_t cellCount() const { return cells_.size(); }
    const std::vector<Cell>& cells() const { return cells_; }

private:
    std::vector<Cell> cells_;
    BoundingBox bounds_;
};

float clampedRadius(const Settings& settings) {
    // Minimum one coverage cell, so the movement step can never outrun the
    // generated footprint.
    return std::clamp(settings.infiniteTerrainRadius, 128.0f, 32768.0f);
}

} // namespace

InfiniteTerrainListener::InfiniteTerrainListener(
        Octree& opaqueLayer,
        Octree::OctreeNodeDataHandler updateHandler,
        Octree::OctreeNodeDataHandler deleteHandler,
        Settings& settings,
        const BoundingBox& mapBox,
        float tileSize,
        float height)
    : opaqueLayer_(opaqueLayer),
      updateHandler_(std::move(updateHandler)),
      deleteHandler_(std::move(deleteHandler)),
      settings_(settings),
      mapBox_(mapBox),
      tileSize_(tileSize),
      heightSurface_(height, 1.0f / (256.0f * tileSize), -64.0f),
      heightMap_(heightSurface_, mapBox, tileSize),
      heightMapFunction_(&heightMap_) {}

void InfiniteTerrainListener::onEvent(const EventPtr& event) {
    const auto moved = std::dynamic_pointer_cast<CameraMovedEvent>(event);
    if (!moved) return;

    if (!settings_.infiniteTerrainEnabled) {
        pending_ = false;
        return;
    }

    // Re-scan only after a meaningful move. Re-applying the whole radius every
    // frame would take the octree write lock continuously; half a radius keeps
    // the generated footprint ahead of the camera without stepping on loaded
    // cells (the coverage grid makes the actual stamp a thin new ring).
    const float radius = clampedRadius(settings_);
    const float step = std::max(kCellSize, radius * 0.5f);
    if (hasLastLoadCenter_) {
        const float dx = moved->position.x - lastLoadCenter_.x;
        const float dz = moved->position.z - lastLoadCenter_.z;
        if (dx * dx + dz * dz < step * step) return;
    }

    pending_ = true;
    pendingCenter_ = moved->position;
}

void InfiniteTerrainListener::markLoadedRegion(const BoundingBox& box) {
    const int minIx = static_cast<int>(std::floor(box.getMinX() / kCellSize));
    const int maxIx = static_cast<int>(std::floor(box.getMaxX() / kCellSize));
    const int minIz = static_cast<int>(std::floor(box.getMinZ() / kCellSize));
    const int maxIz = static_cast<int>(std::floor(box.getMaxZ() / kCellSize));
    for (int ix = minIx; ix <= maxIx; ++ix) {
        const float cx = (static_cast<float>(ix) + 0.5f) * kCellSize;
        if (cx < box.getMinX() || cx > box.getMaxX()) continue;
        for (int iz = minIz; iz <= maxIz; ++iz) {
            const float cz = (static_cast<float>(iz) + 0.5f) * kCellSize;
            if (cz < box.getMinZ() || cz > box.getMaxZ()) continue;
            setLoaded(ix, iz);
        }
    }
}

bool InfiniteTerrainListener::applyPending() {
    if (!pending_) return false;
    pending_ = false;
    if (!settings_.infiniteTerrainEnabled) return false;

    const float radius = clampedRadius(settings_);
    const float radius2 = radius * radius;
    const float halfY = (mapBox_.getMaxY() - mapBox_.getMinY()) * 0.5f;
    const float centerY = (mapBox_.getMaxY() + mapBox_.getMinY()) * 0.5f;
    const float cellHalf = kCellSize * 0.5f;

    // Cells whose centres lie inside the horizontal camera radius and that
    // have never been generated. Existing cells are omitted from the clip, so
    // the apply cannot touch any prior shape or brush edit there.
    std::vector<CellUnionDistanceFunction::Cell> cells;
    const int minIx = static_cast<int>(std::floor((pendingCenter_.x - radius) / kCellSize));
    const int maxIx = static_cast<int>(std::floor((pendingCenter_.x + radius) / kCellSize));
    const int minIz = static_cast<int>(std::floor((pendingCenter_.z - radius) / kCellSize));
    const int maxIz = static_cast<int>(std::floor((pendingCenter_.z + radius) / kCellSize));

    cells.reserve(static_cast<size_t>(
        std::max(0, maxIx - minIx + 1) * std::max(0, maxIz - minIz + 1)));
    for (int ix = minIx; ix <= maxIx; ++ix) {
        const float cx = (static_cast<float>(ix) + 0.5f) * kCellSize;
        const float dx = cx - pendingCenter_.x;
        for (int iz = minIz; iz <= maxIz; ++iz) {
            const float cz = (static_cast<float>(iz) + 0.5f) * kCellSize;
            const float dz = cz - pendingCenter_.z;
            if (dx * dx + dz * dz > radius2) continue;
            if (isLoaded(ix, iz)) continue;
            cells.push_back({{cx, centerY, cz}, {cellHalf, halfY, cellHalf}});
        }
    }

    lastLoadCenter_ = pendingCenter_;
    hasLastLoadCenter_ = true;

    if (cells.empty()) return false;

    CellUnionDistanceFunction clip(std::move(cells));
    IntersectedDistanceFunction terrain(heightMapFunction_, clip);
    LandBrush landBrush;
    TriplanarMappingPainter painter;

    // Add only: a union with the existing tree. This is what guarantees that
    // previously stamped terrain, props, islands and brush edits are kept.
    opaqueLayer_.apply(
        AddSignedDistanceOperation(), terrain, landBrush, painter,
        tileSize_, Simplifier(0.05f), updateHandler_, deleteHandler_);

    for (const CellUnionDistanceFunction::Cell& cell : clip.cells()) {
        setLoaded(static_cast<int>(std::floor(cell.center.x / kCellSize)),
                  static_cast<int>(std::floor(cell.center.z / kCellSize)));
    }

    std::cout << "\tinfinite terrain: stamped " << clip.cellCount()
              << " cells around (" << pendingCenter_.x << ", "
              << pendingCenter_.z << "), radius " << radius << " m"
              << std::endl;
    return true;
}
