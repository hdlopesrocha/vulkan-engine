#pragma once

#include <glm/glm.hpp>

#include "src/world/planetary/EarthLodPlan.hpp"
#include "src/world/planetary/EarthLodSettings.hpp"

// Pure, deterministic progressive Earth LOD policy. It maps an Earth-fixed
// camera position and local altitude above the actual surface to one of four
// tiers using the projected screen-space error of each tier's cell size, with
// optional hysteresis against the previously active tier.
class EarthLodPolicy {
public:
    static double focalLengthPixels(const EarthLodSettings& settings);
    static double cellAltitudeThresholdMeters(float cellSizeMeters,
                                              float maxProjectedPixels,
                                              const EarthLodSettings& settings);

    static EarthLodPlan evaluate(const glm::vec3& cameraEarthLocal,
                                 double altitudeAboveSurfaceMeters,
                                 const EarthLodSettings& settings,
                                 bool hasPreviousTier = false,
                                 EarthLodTier previousTier = EarthLodTier::Global);
};
