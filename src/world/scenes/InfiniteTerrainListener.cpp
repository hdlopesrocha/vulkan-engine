#include "src/world/scenes/InfiniteTerrainListener.hpp"

#include <algorithm>
#include <iostream>
#include <utility>

#include <glm/glm.hpp>

#include "src/geometry/brushes/brush/LandBrush.hpp"
#include "src/core/events/CameraMovedEvent.hpp"
#include "src/core/math/geometry/Ray.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/IntersectedDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"

namespace {

float clampedRadius(const Settings& settings) {
    // Minimum one ray-probe-sized area. The exact minimum is not important as
    // long as the camera cannot outrun the generated footprint.
    return std::clamp(settings.infiniteTerrainRadius, 128.0f, 32768.0f);
}

} // namespace

InfiniteTerrainListener::InfiniteTerrainListener(
        Octree& opaqueLayer,
        Octree::OctreeNodeDataHandler updateHandler,
        Octree::OctreeNodeDataHandler deleteHandler,
        Settings& settings,
        const BoundingSphere& mapBoundingVolume,
        float tileSize,
        float height)
    : opaqueLayer_(opaqueLayer),
      updateHandler_(std::move(updateHandler)),
      deleteHandler_(std::move(deleteHandler)),
      settings_(settings),
      mapBoundingVolume_(mapBoundingVolume),
      tileSize_(tileSize),
      heightSurface_(height, 1.0f / (256.0f * tileSize), -64.0f),
      heightMap_(heightSurface_, BoundingBox(mapBoundingVolume), tileSize),
      heightMapFunction_(&heightMap_) {}

void InfiniteTerrainListener::onEvent(const EventPtr& event) {
    const auto moved = std::dynamic_pointer_cast<CameraMovedEvent>(event);
    if (!moved) return;

    if (!settings_.infiniteTerrainEnabled) {
        pending_ = false;
        return;
    }

    // Stamp a fresh sphere before the camera reaches the edge of the previous
    // one. Because the sphere radius is larger than this step, the camera is
    // always inside generated terrain; a large step keeps the octree apply and
    // raymarch-table rebuild infrequent.
    const float radius = clampedRadius(settings_);
    const float step = radius * 0.9f;
    if (hasLastCheckCenter_) {
        const float dx = moved->position.x - lastCheckCenter_.x;
        const float dz = moved->position.z - lastCheckCenter_.z;
        if (dx * dx + dz * dz < step * step) return;
    }

    pending_ = true;
    pendingCenter_ = moved->position;
}

bool InfiniteTerrainListener::isTerrainLoadedAt(float x, float z) const {
    // Downward ray from above the map volume. A surface hit means this world
    // column was already generated; a miss means the octree has no terrain.
    const glm::vec3 origin(
        x,
        mapBoundingVolume_.center.y + mapBoundingVolume_.radius + tileSize_ * 8.0f,
        z);
    glm::vec3 hitPosition;
    return opaqueLayer_.intersect(Ray(origin, glm::vec3(0.0f, -1.0f, 0.0f)),
                                  hitPosition);
}

bool InfiniteTerrainListener::applyPending() {
    if (!pending_) return false;
    if (!settings_.infiniteTerrainEnabled) {
        pending_ = false;
        return false;
    }

    MemoryBudgetController* controller =
        memoryBudgetController_ != nullptr
            ? memoryBudgetController_
            : opaqueLayer_.memoryBudgetController();
    if (controller != nullptr) {
        const MemoryWorkloadPolicy policy = controller->workloadPolicy();
        if (!policy.allowNonEssentialStreaming ||
            policy.level == MemoryPressureLevel::High ||
            policy.level == MemoryPressureLevel::Critical) {
            // Defer non-essential terrain streaming while preserving the
            // pending camera request for a later frame; nothing is dropped or
            // corrupted and the existing world stays responsive.
            return false;
        }
    }
    pending_ = false;

    const float radius = clampedRadius(settings_);

    // Occupancy test at the leading edge of the movement (plus the camera's
    // own column). If the frontier is already built, this step adds nothing.
    // The leading probe is what lets a sphere overlapping old terrain still
    // fill the unbuilt frontier instead of being skipped as "partly occupied".
    bool occupied = false;
    if (hasLastCheckCenter_) {
        glm::vec2 delta(pendingCenter_.x - lastCheckCenter_.x,
                        pendingCenter_.z - lastCheckCenter_.z);
        const float distance = glm::length(delta);
        if (distance > 1.0e-4f) {
            const glm::vec2 direction = delta / distance;
            const float leadX = pendingCenter_.x + direction.x * radius;
            const float leadZ = pendingCenter_.z + direction.y * radius;
            occupied = isTerrainLoadedAt(pendingCenter_.x, pendingCenter_.z) &&
                       isTerrainLoadedAt(leadX, leadZ);
        } else {
            occupied = true; // no horizontal movement: nothing new to stamp
        }
    } else {
        occupied = isTerrainLoadedAt(pendingCenter_.x, pendingCenter_.z);
    }

    // This sphere has been checked even when the probe says it is already
    // covered.
    lastCheckCenter_ = pendingCenter_;
    hasLastCheckCenter_ = true;
    if (occupied) return false;

    // One smooth volume around the camera's XZ column, centred on the map
    // plane so an elevated camera still generates the ground beneath it. The
    // vertical radius is the map ball's, not the horizontal coverage radius:
    // the spherical map exposes peaks well above the old +-1024 m box, and a
    // short stamp would shear them at the streaming frontier.
    const glm::vec3 sphereCenter(pendingCenter_.x, mapBoundingVolume_.center.y,
                                 pendingCenter_.z);
    const Transformation model(glm::vec3(radius, mapBoundingVolume_.radius, radius),
                               sphereCenter, 0.0f, 0.0f, 0.0f);
    SphereDistanceFunction sphere(model, tileSize_);
    IntersectedDistanceFunction terrain(heightMapFunction_, sphere);

    LandBrush landBrush;
    // Main's infinite terrain extension keeps the historical 100 m texture
    // cycle (uvScale 0.01); other scenes use the real-world 1 m cycle.
    TriplanarMappingPainter painter(glm::vec2(0.01f));

    // Add only: a union with the existing tree. This is what guarantees that
    // previously stamped terrain, props, islands and brush edits are kept.
    const OctreeMemoryStats beforeStats = opaqueLayer_.memoryStats();
    opaqueLayer_.apply(
        AddSignedDistanceOperation(), terrain, landBrush, painter,
        tileSize_, Simplifier(0.05f), updateHandler_, deleteHandler_);
    const OctreeMemoryStats afterStats = opaqueLayer_.memoryStats();
    if (controller != nullptr) {
        char regionKey[96];
        const float cell = radius > 1.0f ? radius : 1.0f;
        const int rx = static_cast<int>(std::floor(pendingCenter_.x / cell));
        const int rz = static_cast<int>(std::floor(pendingCenter_.z / cell));
        std::snprintf(regionKey, sizeof(regionKey), "infinite-terrain:%d:%d",
                      rx, rz);
        const MemoryRegionId regionId = memoryRegionIdFromKey(regionKey);
        MemoryRegionResidency::RegionRecord record;
        record.id = regionId;
        record.subsystem = MemorySubsystem::Octree;
        record.category = MemoryCategory::AuthoritativeWorld;
        record.authoritative = true;
        record.bytes = afterStats.reservedBytes > beforeStats.reservedBytes
                           ? afterStats.reservedBytes - beforeStats.reservedBytes
                           : 0;
        record.minX = pendingCenter_.x - radius;
        record.maxX = pendingCenter_.x + radius;
        record.minZ = pendingCenter_.z - radius;
        record.maxZ = pendingCenter_.z + radius;
        controller->regionResidency().registerRegion(record, false);
        controller->regionResidency().recordLoaded(regionId, record.bytes);
        ++generatedRegionCount_;
    }

    std::cout << "\tinfinite terrain: stamped volume r=" << radius
              << " around (" << pendingCenter_.x << ", "
              << pendingCenter_.z << ")" << std::endl;
    return true;
}
