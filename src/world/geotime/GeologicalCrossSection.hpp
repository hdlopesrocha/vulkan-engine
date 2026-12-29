#pragma once

#include <cstdint>
#include <vector>

#include "src/world/geotime/GeologicalCrossSectionSettings.hpp"
#include "src/world/geotime/GeologicalState.hpp"

// CPU geological cross-section renderer. Pixels are derived from the actual
// simulated GeologicalState: sampled layer stacks at (x,z,elevation), actual
// sea level, weathering/strata age and fault/fold structure data. RGBA is
// 0xAABBGGRR (ImGui/ImTexture-friendly).
class GeologicalCrossSection {
public:
    static bool render(const GeologicalState& state,
                       const GeologicalCrossSectionSettings& settings,
                       std::vector<std::uint32_t>& rgbaPixels);

    // One-column layer summary at a world XZ point (tool/UI inspection).
    static bool sampleColumn(const GeologicalState& state, float x, float z,
                             GeologicalColumnSample& out);
};
