#pragma once

#include <string>

#include <glm/glm.hpp>

#include "src/world/geotime/GeologicalFoldStyle.hpp"

// Deterministic sinusoidal fold structure created by a Folding event. It
// influences terrain morphology, folded strata surfaces, rock exposure and
// mechanical resistance. Wavelength/amplitude/orientation are world-space.
struct GeologicalFold {
    std::string id;
    std::string sourceEventId;
    GeologicalFoldStyle style = GeologicalFoldStyle::Anticline;
    float centerX = 0.0f;
    float centerZ = 0.0f;
    float wavelengthMeters = 2048.0f;
    float amplitudeMeters = 120.0f;
    float orientationDegrees = 0.0f;
    float phaseRadians = 0.0f;
    float extentMeters = 0.0f; // 0 = no radial envelope
    float sharpness = 0.5f;    // 0 smooth sine, 1 sharper hinge

    void sanitize();
    float displacementAt(float x, float z) const;
    float envelopeAt(float x, float z) const;
    glm::vec3 axisDirection() const;
};
