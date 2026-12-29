#pragma once

#include "src/world/environment/GeologicalExposureSample.hpp"

// Optional read-only provider consumed by EnvironmentalField so exposed
// geological strata/deposits from a geological history can influence the
// existing environment/soil/material classification. Null preserves legacy
// analytic classification exactly.
class GeologicalExposureProvider {
public:
    virtual ~GeologicalExposureProvider() = default;
    virtual bool sampleGeologicalExposure(
        float x, float z, float elevationMeters,
        GeologicalExposureSample& out) const = 0;
};
