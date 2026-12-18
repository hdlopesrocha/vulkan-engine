#pragma once

#include <glm/glm.hpp>

#include "src/geometry/mapping/detail/SurfaceMappingRecords.hpp"

class SurfaceMappingSdf;

namespace surface_mapping::detail {

struct ChartBuildParams {
    int radialCurves = 12;
    int maxRadialSteps = 8;
    float radialStep = 4.0f;
    float maxRadius = 32.0f;
    float normalAlignment = 0.70710678f;
    float holonomyStrength = 0.05f;
};

// Trace the radial curve bundle around a projected surface origin, apply
// holonomy smoothing after every radial front, construct periodic angular +
// natural radial cubic splines and pack the compact GPU lookup records.
bool buildChart(const SurfaceMappingSdf& sdf, const glm::vec3& origin,
                const glm::vec3& normal, const ChartBuildParams& params,
                ChartRecord& out);

// Evaluate the local chart surface S(r, theta) and optionally its analytic
// derivatives with respect to r and theta. theta is in radians.
bool evaluateChart(const ChartRecord& chart, float r, float theta,
                   glm::vec3& pos, glm::vec3* dPosDr = nullptr,
                   glm::vec3* dPosDTheta = nullptr);

// CPU inverse query mirroring the GPU solver (bounded Gauss-Newton on the
// chart spline). Used by overlap sample alignment/debug tests.
bool invertChart(const ChartRecord& chart, const glm::vec3& pos,
                 float& r, float& theta, float& residual,
                 int maxIterations = 8, float tolerance = 0.05f);

// Evaluate a 2D periodic cubic wave helper exported for unit tests.
bool solvePeriodicTridiagonal(int n, double diag, double off, double corner,
                              const std::vector<double>& rhs,
                              std::vector<double>& out);

}  // namespace surface_mapping::detail
