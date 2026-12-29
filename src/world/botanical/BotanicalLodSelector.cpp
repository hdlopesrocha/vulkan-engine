#include "src/world/botanical/BotanicalLodSelector.hpp"

#include <algorithm>
#include <cmath>

BotanicalLodSelection BotanicalLodSelector::select(
    const glm::vec3& cameraPosition, const glm::vec3& viewDirection,
    float verticalFovDeg, float viewportHeightPixels,
    const glm::vec3& objectPosition, float objectHeight, float objectRadius,
    const BotanicalLodPolicy& policy, int previousLevel) {
    BotanicalLodSelection out;
    const glm::vec3 delta = objectPosition - cameraPosition;
    const float distance = glm::length(delta);
    out.distance = distance;
    const float fov = glm::radians(std::clamp(verticalFovDeg, 15.0f, 140.0f));
    const float focal = 0.5f / std::max(0.05f, std::tan(fov * 0.5f));
    const float objectExtent = std::max(objectHeight, objectRadius * 2.0f);
    const float projectedPixels = objectExtent * focal /
                                  std::max(distance, 0.1f) *
                                  std::max(viewportHeightPixels, 1.0f);
    out.projectedSize = projectedPixels /
                        std::max(viewportHeightPixels, 1.0f);
    const glm::vec3 viewDir = glm::length(viewDirection) > 1e-5f
                                  ? glm::normalize(viewDirection)
                                  : glm::vec3(0.0f, 0.0f, -1.0f);
    const float alongView = glm::dot(delta, viewDir);
    const float lateral = glm::length(delta - viewDir * alongView);
    // Frustum-like cull using object radius and generous 80-degree side angle.
    if (distance > policy.cullDistance + objectRadius ||
        (alongView < -objectRadius && lateral > objectRadius * 2.5f + 2.0f)) {
        out.visible = false;
        out.level = BotanicalLodLevel::VeryFar;
        out.densityScale = 0.0f;
        out.memoryWeight = 0.0f;
        return out;
    }

    auto chooseByScreen = [&](float stability) -> BotanicalLodLevel {
        if (out.projectedSize >= policy.nearScreenSize * stability &&
            distance <= policy.nearDistance * stability)
            return BotanicalLodLevel::Near;
        if (out.projectedSize >= policy.intermediateScreenSize * stability &&
            distance <= policy.intermediateDistance * stability)
            return BotanicalLodLevel::Intermediate;
        if (out.projectedSize >= policy.farScreenSize * stability &&
            distance <= policy.farDistance * stability)
            return BotanicalLodLevel::Far;
        return BotanicalLodLevel::VeryFar;
    };

    BotanicalLodLevel chosen = chooseByScreen(1.0f);
    // Hysteresis: require leaving a wider band before dropping detail, and a
    // narrower band before increasing it, preventing boundary flipping.
    if (previousLevel >= 0 &&
        previousLevel < static_cast<int>(BotanicalLodLevel::Count)) {
        const auto prev = static_cast<BotanicalLodLevel>(previousLevel);
        if (static_cast<int>(chosen) > previousLevel) {
            // Only drop when clearly beyond the raised threshold.
            const BotanicalLodLevel conservative = chooseByScreen(1.0f + policy.hysteresis);
            if (static_cast<int>(conservative) <= previousLevel)
                chosen = prev;
        } else if (static_cast<int>(chosen) < previousLevel) {
            const BotanicalLodLevel aggressive = chooseByScreen(
                std::max(0.1f, 1.0f - policy.hysteresis));
            if (static_cast<int>(aggressive) >= previousLevel)
                chosen = prev;
        }
    }
    out.level = chosen;
    switch (chosen) {
        case BotanicalLodLevel::Near:
            out.densityScale = policy.densityScaleNear;
            out.memoryWeight = 1.0f;
            break;
        case BotanicalLodLevel::Intermediate:
            out.densityScale = policy.densityScaleIntermediate;
            out.memoryWeight = 0.38f;
            break;
        case BotanicalLodLevel::Far:
            out.densityScale = policy.densityScaleFar;
            out.memoryWeight = 0.10f;
            break;
        case BotanicalLodLevel::VeryFar:
        default:
            out.densityScale = policy.densityScaleVeryFar;
            out.memoryWeight = 0.025f;
            break;
    }
    // Cross-fade weight uses proximity to the next threshold; output remains
    // deterministic and bounded.
    const float boundaries[3] = {policy.nearScreenSize,
                                 policy.intermediateScreenSize,
                                 policy.farScreenSize};
    const float threshold = boundaries[std::min(static_cast<int>(chosen), 2)];
    out.crossFade = out.projectedSize >= threshold
                        ? 0.0f
                        : std::clamp(1.0f -
                                         (threshold - out.projectedSize) /
                                             std::max(1e-4f, threshold * 0.5f),
                                     0.0f, 1.0f);
    out.visible = true;
    return out;
}
