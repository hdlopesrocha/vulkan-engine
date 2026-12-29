#pragma once

#include <glm/glm.hpp>

// One arc-length sample of a drainage-derived river centerline. `position`
// is XZ world metres; elevation is a non-increasing downstream profile;
// `relativeDischarge` is an effective contributing-area/runoff proxy (m^2),
// not a calibrated volumetric flow rate.
struct HydrologyRiverPoint {
    glm::vec2 position{0.0f};
    float elevation = 0.0f;
    float distance = 0.0f;
    float width = 1.0f;
    float flowAccumulation = 0.0f;
    float relativeDischarge = 0.0f;
    float slope = 0.0f;
    float confluenceWidening = 1.0f;
    // Phase 13 dynamic hydraulic geometry fields (defaults preserve Phase 5).
    float depth = 1.0f;
    float discharge = 0.0f;
    float sedimentLoad = 0.0f;
    float curvature = 0.0f;
};
