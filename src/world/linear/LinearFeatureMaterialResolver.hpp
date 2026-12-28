#pragma once

#include <cstdint>

#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/linear/LinearFeatureSurface.hpp"

// Maps linear-feature surface categories to existing scene material indices,
// optionally adapting the choice to sampled geology/soil/rock exposure. No new
// material or mixer is created.
class LinearFeatureMaterialResolver {
public:
    // `environment` may be null; geology adaptation then falls back to the
    // category default. Returns an existing SceneMaterialTable layer index.
    static int resolveSurface(LinearFeatureSurface surface,
                              const EnvironmentFieldSample* environment,
                              std::uint64_t seed);
    static int resolveShoulder(LinearFeatureSurface surface,
                               const EnvironmentFieldSample* environment,
                               std::uint64_t seed);
};
