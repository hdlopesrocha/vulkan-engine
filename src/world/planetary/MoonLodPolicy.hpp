#pragma once

#include <glm/glm.hpp>

#include "src/world/planetary/MoonLodPlan.hpp"
#include "src/world/planetary/MoonLodSettings.hpp"

// Pure, deterministic progressive lunar LOD policy. It maps a Moon-local
// camera position and the local surface altitude to one of four tiers using
// the projected screen-space error of each tier's cell size, with optional
// hysteresis against the previously active tier to avoid boundary flicker.
class MoonLodPolicy {
public:
    static double focalLengthPixels(const MoonLodSettings& settings);
    static double cellAltitudeThresholdMeters(float cellSizeMeters,
                                              float maxProjectedPixels,
                                              const MoonLodSettings& settings);

    static MoonLodPlan evaluate(const glm::vec3& cameraMoonLocal,
                                double altitudeAboveSurfaceMeters,
                                const MoonLodSettings& settings,
                                bool hasPreviousTier = false,
                                MoonLodTier previousTier = MoonLodTier::Global);
};
