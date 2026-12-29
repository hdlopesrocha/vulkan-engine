#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/world/geotime/GeologicalFaultType.hpp"

// Deterministic fault structure created by a Faulting event. Normal/reverse
// faults apply a continuous vertical throw across a finite-width fault zone
// (smooth ramp, never a vertical mesh discontinuity); strike-slip faults apply
// a bounded horizontal shear resample plus a small vertical component. Fault
// zones increase fracture/erosion susceptibility and reduce rock resistance.
struct GeologicalFault {
    std::string id;
    std::string sourceEventId;
    GeologicalFaultType type = GeologicalFaultType::Normal;
    float originX = 0.0f;
    float originZ = 0.0f;
    float strikeDegrees = 0.0f; // line direction clockwise from +X in XZ
    float lengthMeters = 4096.0f;
    float throwMeters = 80.0f; // magnitude, sign determined by fault type
    float zoneWidthMeters = 64.0f;
    float strikeSlipMeters = 40.0f;
    float dipDegrees = 60.0f;

    void sanitize();
    float signedPerpendicularDistance(float x, float z) const;
    float alongFaultMeters(float x, float z) const;
    float zoneWeightAt(float x, float z) const;
    float verticalDisplacementAt(float x, float z) const;
    glm::vec2 horizontalShearAt(float x, float z) const;
    float fractureIntensityAt(float x, float z) const;
};
