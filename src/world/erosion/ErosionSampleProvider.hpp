#pragma once

#include "src/world/erosion/ErosionSample.hpp"

// Read-only sampling interface implemented by ErosionField and by evolved
// geological states that aggregate erosion/deposition history. Consumers such
// as SurfaceFormationField can read erosion metadata without owning a second
// solver or depending on a concrete geological module.
class ErosionSampleProvider {
public:
    virtual ~ErosionSampleProvider() = default;
    virtual bool sampleErosion(float x, float z, ErosionSample& out) const = 0;
};
