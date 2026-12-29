#pragma once

#include "src/world/environment/HydrologicalLandscapeSample.hpp"

// Optional read-only provider consumed by EnvironmentalField and
// SurfaceFormationField so dynamic hydrological evolution (floodplain,
// alluvial deposits, groundwater/wetland, grain sorting/provenance) feeds
// existing environmental/soil/ecosystem/material systems without a parallel
// environment implementation. Null preserves prior behavior exactly.
class HydrologicalLandscapeProvider {
public:
    virtual ~HydrologicalLandscapeProvider() = default;
    virtual bool sampleHydrologicalLandscape(
        float x, float z, float elevationMeters,
        HydrologicalLandscapeSample& out) const = 0;
};
