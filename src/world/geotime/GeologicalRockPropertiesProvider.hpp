#pragma once

#include "src/world/geotime/GeologicalRockSample.hpp"

// Optional read-only provider for geological lithology/rock properties.
// Existing environment/ecology/vegetation consumers may query it without
// duplicating geology; null preserves legacy behavior.
class GeologicalRockPropertiesProvider {
public:
    virtual ~GeologicalRockPropertiesProvider() = default;
    virtual bool sampleRockProperties(float x, float z, float elevationMeters,
                                      GeologicalRockSample& out) const = 0;
};
