#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <span>

#include <glm/glm.hpp>

#include "BiomeForestAssets.hpp"
#include "BiomeForestBuildSettings.hpp"
#include "BiomeTreeCache.hpp"

class BoundingBox;
class BoundingSphere;
class HeightFunction;
class Octree;
struct LayerFoliage;

namespace sceneforest {

// Reports one (family, generation) unit as soon as it has finished stamping.
// `layerIndex` is the canonical treeLayerId() slot
// (`family * kGenerations + generation`), so a caller can attach the pair to
// the matching Layer and make that layer renderable while the remaining units
// still stamp. Both assets are non-null: units without a baked model or without
// placements are never reported.
//
// The callback runs on the thread that called build() (never concurrently with
// itself) and in completion order; with BuildSettings::prioritizeView set, the
// units nearest `preferredCenter` are completed and reported first.
using UnitCompleteCallback = std::function<void(
    size_t layerIndex, std::shared_ptr<LayerImpostor>,
    std::shared_ptr<LayerFoliage>)>;

// Builds the nine biome tree layers into `targetOctrees` (treeLayerId order:
// cork/eucalyptus/pine x young/mature/old). The placement uses `heightFunction`
// over `heightBounds` at `heightStep` and restricts trunks to `mapVolume`.
//
// When `rootSize > 0`, every target octree is reset to the cube
// (`rootMin`, `rootSize`) before stamping. That is the scene-forest path: the
// caller owns layers whose root must cover the whole terrain crop. With
// `rootSize == 0` the octrees keep their current root and grow around the
// stamps (the app-global Main forest).
//
// `cancel` may be null; when set, workers stop between units. `logName` labels
// the per-unit lines (for example "GlobalTrees" or "LisbonForest"), while
// `phaseName` labels the `[load] <phase> ...` timing lines.
//
// `onUnitComplete` may be null. When set, each stamped unit is reported while
// the far units are still running; the returned Assets are identical to the
// all-at-once path (same entries in the same slots, same instance count), so a
// caller can publish progressively and still use the return value as the final
// snapshot. When null, unit scheduling is the historical canonical order.
//
// The stamp phase starts up to one worker per (family, generation) unit by
// default (capped by the hardware thread count); VULKAN_TREE_STAMP_UNITS caps
// it further. Each unit logs its wall time, instance and node-stamp rates and
// its card count, followed by the phase's busy time and effective concurrency,
// so a load-time A/B can tell whether the cap or the unit tail is the limiter.
// The optional build-time card LOD (VULKAN_FOLIAGE_CARD_RANKS /
// VULKAN_FOLIAGE_CARD_LOD) caps the leaf ranks the workers emit; it is off by
// default and never changes the SDF stamp.
Assets build(const HeightFunction& heightFunction,
             const BoundingBox& heightBounds, float heightStep,
             const BoundingSphere& mapVolume,
             std::span<Octree* const> targetOctrees,
             const std::shared_ptr<BiomeTreeCache>& treeCache,
             const BuildSettings& settings, std::atomic<bool>* cancel,
             const char* logName, const char* phaseName,
             const glm::vec3& rootMin = glm::vec3(0.0f),
             float rootSize = 0.0f,
             const UnitCompleteCallback& onUnitComplete = {});

} // namespace sceneforest
