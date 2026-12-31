#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/trees/foliage/FoliageInstance.hpp"
#include "src/core/settings/FoliageSettings.hpp"
#include "src/world/trees/foliage/FoliageTreeFamily.hpp"
#include "src/world/trees/foliage/FoliageTreeInstance.hpp"

namespace tree {
class TreeHandler;
}

// Deterministic CPU card builder. It reads the foliage clusters that
// TreeGenerator already placed on the outer branches and expands each cluster
// into a handful of textured leaf cards. No GPU work happens here; the
// resulting vector or the shared buildTemplate() set is uploaded once with
// FoliageRenderer::setForest().
//
// Branch geometry stays static. The cards use a height-based stiffness ramp so
// cluster cards near the crown sway more than cards near the trunk; the SDF
// branches themselves only move if a future branch-mesh renderer implements
// that motion. branchSway is therefore documented as leaf-card motion, not
// branch deformation.
namespace foliage {

class FoliageSystem {
public:
    // Expands one generated tree into world-space cards. `seed` is the
    // per-spot variation seed; pass 0 to let the caller choose one.
    // `viewDistance` selects the FoliageSettings::cardLod tier for this tree,
    // measured from the view the LOD was chosen for (metres). The default 0
    // keeps the near tier, so a caller that does not use the LOD gets the full
    // card set.
    // `windResponseOverride` follows optional presence: std::nullopt reads
    // tree.params.foliage.windResponse; any supplied float (including 0.0f)
    // is an explicit override, clamped to [0.1f, 4.0f]. Explicit non-finite
    // overrides resolve deterministically to the neutral 1.0f instead of
    // falling back to the tree handler.
    static std::vector<FoliageInstance> buildTree(
        const tree::TreeHandler& tree,
        const Transformation& model,
        TreeFamily family,
        const FoliageSettings& settings,
        std::uint32_t seed = 0u,
        int leafTypeOverride = -1,
        const glm::vec3& tint = glm::vec3(1.0f),
        float viewDistance = 0.0f,
        std::optional<float> windResponseOverride = std::nullopt);

    // Builds one shared card arrangement for a tree model in normalized tree
    // space. Every instance of the model references this set and applies its
    // own Transformation on the GPU; the per-instance seed is deliberately not
    // used here. The returned vector is immutable after construction.
    static std::shared_ptr<const std::vector<FoliageInstance>> buildTemplate(
        const tree::TreeHandler& tree,
        TreeFamily family,
        const FoliageSettings& settings,
        std::uint32_t seed = 0u,
        int leafTypeOverride = -1,
        const glm::vec3& tint = glm::vec3(1.0f),
        std::optional<float> windResponseOverride = std::nullopt);

    // Append variant used by buildAll() and by loaders that already own the
    // destination vector. See buildTree() for the card-LOD distance.
    static void appendTree(std::vector<FoliageInstance>& out,
                           const tree::TreeHandler& tree,
                           const Transformation& model,
                           TreeFamily family,
                           const FoliageSettings& settings,
                           std::uint32_t seed = 0u,
                           int leafTypeOverride = -1,
                           const glm::vec3& tint = glm::vec3(1.0f),
                           float viewDistance = 0.0f,
                           std::optional<float> windResponseOverride =
                               std::nullopt);

    // Builds every spot into one flat instance vector. Spots must use the same
    // tree transform that stamps the SDF geometry and the baked impostor.
    void buildAll(std::span<const FoliageTreeInstance> trees,
                  const FoliageSettings& settings);

    const std::vector<FoliageInstance>& instances() const { return instances_; }
    std::vector<FoliageInstance>& instances() { return instances_; }
    std::size_t instanceCount() const { return instances_.size(); }
    void clear() { instances_.clear(); }

private:
    std::vector<FoliageInstance> instances_;
};

} // namespace foliage
