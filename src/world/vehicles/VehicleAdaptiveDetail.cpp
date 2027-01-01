#include "src/world/vehicles/VehicleAdaptiveDetail.hpp"

#include <algorithm>
#include <cmath>

namespace {

bool keepsFullDetail(const VehicleComponent& c) {
    // Silhouette, glazing and mechanical close-up systems always keep their
    // authored tile resolution at any distance.
    switch (c.category) {
        case VehicleComponentCategory::Exterior:
        case VehicleComponentCategory::Wheels:
        case VehicleComponentCategory::Braking:
        case VehicleComponentCategory::Suspension:
            return true;
        default:
            return false;
    }
}

} // namespace

void VehicleAdaptiveDetail::setCameraDistance(float distanceMeters) {
    cameraDistance_ = std::max(0.0f, distanceMeters);
}

void VehicleAdaptiveDetail::reset() {
    lastTile_.clear();
}

float VehicleAdaptiveDetail::effectiveTile(const VehicleComponent& component,
                                           uint64_t* adjustedCount) {
    const float authored = std::max(component.tile, 0.005f);
    float tile = authored;
    if (enabled_ && cameraDistance_ > 4.5f && !keepsFullDetail(component) &&
        authored < 0.045f) {
        const float t = std::clamp((cameraDistance_ - 4.5f) / 6.5f, 0.0f, 1.0f);
        const float smooth = t * t * (3.0f - 2.0f * t);
        const float scale = 1.0f + smooth * 1.35f;
        tile = std::min(authored * scale, std::max(authored, 0.085f));
        // Hysteresis: limit the per-restamp change relative to the previous
        // value for this component. First evaluation adopts the desired tile.
        auto it = lastTile_.find(component.id);
        if (it != lastTile_.end()) {
            tile = std::clamp(tile, it->second * 0.80f, it->second * 1.25f);
            it->second = tile;
        } else if (lastTile_.size() < kMaxTrackedComponents) {
            lastTile_.emplace(component.id, tile);
        }
        if (adjustedCount && tile > authored * 1.001f) ++(*adjustedCount);
    } else if (enabled_) {
        auto it = lastTile_.find(component.id);
        if (it != lastTile_.end()) it->second = authored;
    }
    return tile;
}
