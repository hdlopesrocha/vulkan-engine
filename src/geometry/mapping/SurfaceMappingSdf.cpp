#include "src/geometry/mapping/SurfaceMappingSdf.hpp"

#include <limits>
#include <shared_mutex>

#include "src/geometry/octree/Octree.hpp"

void SurfaceMappingSdf::clear() {
    trees_.clear();
}

void SurfaceMappingSdf::addOctree(std::shared_ptr<Octree> tree) {
    if (tree) trees_.push_back(std::move(tree));
}

float SurfaceMappingSdf::value(const glm::vec3& p) const {
    if (trees_.empty()) return std::numeric_limits<float>::infinity();
    ++sdfEvalCount_;
    float best = std::numeric_limits<float>::infinity();
    for (const auto& tree : trees_) {
        if (!tree) continue;
        std::shared_lock<std::shared_mutex> lock(tree->treeMutex);
        const float v = tree->getSdfAt(p);
        if (std::isfinite(v) && v < best) best = v;
    }
    return best;
}

bool SurfaceMappingSdf::valueAndGradient(const glm::vec3& p, float& value,
                                         glm::vec3& gradient) const {
    if (trees_.empty()) return false;
    ++sdfEvalCount_;
    float best = std::numeric_limits<float>::infinity();
    glm::vec3 bestGradient(0.0f);
    bool found = false;
    for (const auto& tree : trees_) {
        if (!tree) continue;
        std::shared_lock<std::shared_mutex> lock(tree->treeMutex);
        float v = 0.0f;
        glm::vec3 g(0.0f);
        if (!tree->getSdfAndGradient(p, v, g)) continue;
        if (v < best) {
            best = v;
            bestGradient = g;
            found = true;
        }
    }
    if (!found) return false;
    value = best;
    gradient = bestGradient;
    return true;
}
