#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

#include "src/world/vehicles/VehicleComponent.hpp"

// Bounded per-component adaptive tile/detail state. The desired tile scale is
// a continuous function of camera distance (no hard threshold pop) and is
// additionally rate-limited toward the previous scale per component, giving
// hysteresis across repeated restamps. Bounded to a fixed number of tracked
// component ids.
class VehicleAdaptiveDetail {
public:
    static constexpr size_t kMaxTrackedComponents = 2048;

    void setCameraDistance(float distanceMeters);
    float cameraDistance() const { return cameraDistance_; }
    void setEnabled(bool enabled) { enabled_ = enabled; }
    bool enabled() const { return enabled_; }
    void reset();

    // Returns the effective octree tile for one component and records the
    // bounded hysteresis state. Keeps silhouettes/mechanical close-ups at full
    // detail; only fine low-visibility detail degrades smoothly at distance.
    float effectiveTile(const VehicleComponent& component,
                        uint64_t* adjustedCount = nullptr);
    size_t trackedCount() const { return lastTile_.size(); }

private:
    bool enabled_ = false;
    float cameraDistance_ = 0.0f;
    std::unordered_map<std::string, float> lastTile_;
};
