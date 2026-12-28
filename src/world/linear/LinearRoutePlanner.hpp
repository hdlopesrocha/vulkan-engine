#pragma once

#include <vector>

#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/linear/LinearFeatureConfig.hpp"
#include "src/world/linear/LinearRouteCellSample.hpp"
#include "src/world/linear/LinearRouteRequest.hpp"
#include "src/world/linear/LinearRouteResult.hpp"

// Bounded deterministic A* route generator over the shared EnvironmentalField.
// The planner distinguishes hard constraints (water, excessive slope) from
// soft costs (grade changes, curvature/ridges/rock, geology, moisture, corridor
// drift) and returns editable spline control points. It never mutates terrain.
class LinearRoutePlanner {
public:
    // Evaluates one world XZ point for route suitability/debug maps.
    static bool evaluateCell(const EnvironmentalField& field, float x, float z,
                             const LinearRouteRequest& request,
                             LinearRouteCellSample& out);

    // Plans a bounded route between request.start and request.end. Deterministic
    // for identical field, request, seed and weights.
    static LinearRouteResult plan(const EnvironmentalField& field,
                                  const LinearRouteRequest& request);

    // Resolves all LinearFeatureConfig::routeRequests into concrete
    // LinearFeatures appended to `featuresOut` (existing features untouched).
    // Requests that fail are skipped deterministically by config order.
    static std::vector<LinearFeature> resolveRequests(
        const EnvironmentalField& field, const LinearFeatureConfig& config,
        const std::vector<LinearFeature>& existingFeatures);
};
