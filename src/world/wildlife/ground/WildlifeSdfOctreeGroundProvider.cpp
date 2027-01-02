#include "src/world/wildlife/ground/WildlifeSdfOctreeGroundProvider.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <shared_mutex>

#include "src/geometry/octree/Octree.hpp"

namespace {

std::uint64_t mixProviderHash(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6u) + (h >> 2u);
    return h;
}

} // namespace

WildlifeSdfOctreeGroundProvider::WildlifeSdfOctreeGroundProvider(
    std::shared_ptr<const Octree> octree, float searchTopMeters,
    float searchBottomMeters, float scanStepMeters,
    std::uint32_t maxScanSamples, std::uint32_t maxRefineIterations,
    std::uint64_t revisionOverride)
    : octree_(std::move(octree)),
      searchTop_(searchTopMeters),
      searchBottom_(searchBottomMeters),
      scanStep_(std::isfinite(scanStepMeters) && scanStepMeters > 1.0e-5f
                    ? scanStepMeters : 0.05f),
      maxScanSamples_(std::clamp(maxScanSamples, 4u, 4096u)),
      maxRefineIterations_(std::clamp(maxRefineIterations, 4u, 64u)),
      revisionOverride_(revisionOverride) {
    surfaceIdentity_ = mixProviderHash(
        static_cast<std::uint64_t>(0x5344464f43545245ull),
        static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(octree_.get())));
}

WildlifeSdfOctreeGroundProvider::~WildlifeSdfOctreeGroundProvider() = default;

std::uint64_t WildlifeSdfOctreeGroundProvider::revision() const {
    if (revisionOverride_ != 0u) return revisionOverride_;
    return octree_ ? octree_->structureGeneration() : 0u;
}

WildlifeGroundSample WildlifeSdfOctreeGroundProvider::sampleGround(
    float worldX, float worldZ) const {
    WildlifeGroundSample out;
    if (!octree_ || !octree_->root || !std::isfinite(worldX) ||
        !std::isfinite(worldZ) || !(searchTop_ > searchBottom_)) {
        out.status = WildlifeGroundStatus::InvalidQuery;
        return out;
    }
    // One coherent read scope for the whole query; never held across rendering
    // or unrelated work.
    std::shared_lock<std::shared_mutex> lock(octree_->treeMutex);
    const glm::vec3 rootMin = octree_->getMin();
    const float rootLength = octree_->getLengthX();
    const float rootMaxY = rootMin.y + rootLength;
    if (worldX < rootMin.x || worldX > rootMin.x + rootLength ||
        worldZ < rootMin.z || worldZ > rootMin.z + rootLength) {
        out.status = WildlifeGroundStatus::OutOfBounds;
        return out;
    }
    const float top = std::min(searchTop_, rootMaxY - 1.0e-4f);
    const float bottom = std::max(searchBottom_, rootMin.y + 1.0e-4f);
    if (!(top > bottom)) {
        out.status = WildlifeGroundStatus::OutOfBounds;
        return out;
    }
    // Start just above the search interval, then scan downward for an
    // air->solid crossing (positive -> negative). Ceilings/undersides cross
    // the other way or produce a downward normal and are skipped.
    auto eval = [&](float y, float& value, glm::vec3& grad) {
        value = 0.0f;
        grad = glm::vec3(0.0f);
        const glm::vec3 p(worldX, y, worldZ);
        if (!octree_->getSdfAndGradient(p, value, grad)) return false;
        return std::isfinite(value);
    };
    float yPrev = top;
    float dPrev = 0.0f;
    glm::vec3 gPrev(0.0f);
    bool havePrev = eval(yPrev, dPrev, gPrev);
    const float step = scanStep_;
    for (std::uint32_t i = 0; i < maxScanSamples_ && yPrev > bottom; ++i) {
        const float yNext = std::max(bottom, yPrev - step);
        float dNext = 0.0f;
        glm::vec3 gNext(0.0f);
        const bool ok = eval(yNext, dNext, gNext);
        if (havePrev && ok && dPrev > 0.0f && dNext <= 0.0f) {
            // Refine the bracket [yNext (solid), yPrev (air)].
            float lo = yNext, hi = yPrev;
            for (std::uint32_t it = 0; it < maxRefineIterations_; ++it) {
                const float mid = 0.5f * (lo + hi);
                float dMid = 0.0f;
                glm::vec3 gMid(0.0f);
                if (!eval(mid, dMid, gMid)) break;
                if (dMid <= 0.0f) lo = mid;
                else hi = mid;
                if (hi - lo <= 1.0e-4f) break;
            }
            float value = 0.0f;
            glm::vec3 grad(0.0f);
            const float surfaceY = 0.5f * (lo + hi);
            if (!eval(surfaceY, value, grad)) {
                yPrev = yNext; dPrev = dNext; gPrev = gNext; havePrev = ok;
                continue;
            }
            const float gl = glm::length(grad);
            if (!std::isfinite(gl) || gl < 1.0e-6f) {
                yPrev = yNext; dPrev = dNext; gPrev = gNext; havePrev = ok;
                continue;
            }
            const glm::vec3 normal = grad / gl;
            // Outward gradient of a ground surface points upward. Reject
            // ceilings/undersides, but return steep walls with their true
            // normal (the pose layer decides traversability).
            if (normal.y > 1.0e-3f) {
                out.position = glm::vec3(worldX, surfaceY, worldZ);
                out.normal = normal;
                out.status = WildlifeGroundStatus::Valid;
                return out;
            }
            // Underside/ceiling: keep scanning below it.
            yPrev = yNext; dPrev = dNext; gPrev = gNext; havePrev = ok;
            continue;
        }
        yPrev = yNext; dPrev = dNext; gPrev = gNext; havePrev = ok;
    }
    out.status = WildlifeGroundStatus::NoSurface;
    return out;
}
