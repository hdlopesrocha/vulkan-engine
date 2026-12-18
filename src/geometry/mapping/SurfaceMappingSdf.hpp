#pragma once

#include <memory>
#include <vector>

#include <glm/glm.hpp>

class Octree;

// CPU-side union SDF sampler over the active scene's enabled Solid octree
// layers. It uses Octree::getSdfAt / getSdfAndGradient (the same trilinear
// corner reconstruction the GPU octree raymarcher samples) so mapping seeds
// and spline charts are built on the exact rendered surface. Water/video
// layers are intentionally excluded: they never use terrain material mapping.
class SurfaceMappingSdf {
public:
    void clear();
    void addOctree(std::shared_ptr<Octree> tree);
    [[nodiscard]] bool empty() const { return trees_.empty(); }
    [[nodiscard]] size_t size() const { return trees_.size(); }
    [[nodiscard]] const std::vector<std::shared_ptr<Octree>>& octrees() const {
        return trees_;
    }

    // Union signed distance (minimum over layers). Returns +infinity outside
    // every layer root sphere/cube or when no layer has a finite sample.
    [[nodiscard]] float value(const glm::vec3& p) const;

    // Union distance + unnormalized gradient of the winning layer.
    bool valueAndGradient(const glm::vec3& p, float& value,
                          glm::vec3& gradient) const;

    // Per-worker diagnostic counter (not synchronized: each background build
    // owns its own snapshot copy). Reset before a build to time/measure it.
    void resetEvaluationCount() const { sdfEvalCount_ = 0; }
    [[nodiscard]] uint64_t evaluationCount() const { return sdfEvalCount_; }

private:
    std::vector<std::shared_ptr<Octree>> trees_;
    mutable uint64_t sdfEvalCount_ = 0;
};
