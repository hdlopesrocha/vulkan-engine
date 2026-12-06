#pragma once

#include <atomic>
#include <span>

#include <glm/glm.hpp>

#include "BiomeForestAssets.hpp"
#include "BiomeForestBuildSettings.hpp"
#include "BiomeTreeCache.hpp"

class BoundingBox;
class BoundingSphere;
class HeightFunction;
class Octree;

namespace sceneforest {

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
Assets build(const HeightFunction& heightFunction,
             const BoundingBox& heightBounds, float heightStep,
             const BoundingSphere& mapVolume,
             std::span<Octree* const> targetOctrees,
             const std::shared_ptr<BiomeTreeCache>& treeCache,
             const BuildSettings& settings, std::atomic<bool>* cancel,
             const char* logName, const char* phaseName,
             const glm::vec3& rootMin = glm::vec3(0.0f),
             float rootSize = 0.0f);

} // namespace sceneforest
