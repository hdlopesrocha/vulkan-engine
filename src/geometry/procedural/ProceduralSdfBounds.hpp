#pragma once

#include "src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp"

// Conservative, mathematically justified Lipschitz bound for the universal
// procedural 3D material field.
//
// `procMaterial3DSolidWorld()` evaluates F_world(p) = sd(q) * tileWorld / L,
// q = p / tileWorld. The bound returned here is L = ||grad_q sd|| (dimensionless
// in tile coordinates) for the full structural solid + accent field, derived
// analytically from the actual recipe formulas in
// shaders/includes/procedural/ProceduralMaterial3D.glsl (domain warp Jacobian,
// periodic wave partials, cell scaling, smoothstep slopes, primitive bounds
// and smooth CSG max-preservation). It is packed into the profile record's
// `lipParams.x` (with `lipParams.y = 1/L`) so the shader normalizes the field
// into a provably 1-Lipschitz world-metre field without per-step heuristic
// estimates.
struct ProceduralSdfBounds {
    // Bound L (tile units) on ||grad_q sd(q)|| for the profile record.
    static float lipschitzBoundQ(const ProceduralTextureParamsGpu& params);

    // Geometry proc3Cell lattice used by the SDF recipes (mirrors the shader
    // recipe branches). Returns false for purely continuous recipes. Outputs
    // are counts (xyz), bond mode (0..3), constant pre-scale offset and whether
    // the cell coordinate uses the warped q (false: concrete pores).
    static bool cellLattice(const ProceduralTextureParamsGpu& params,
                            glm::vec3& counts, int& bond, glm::vec3& offset,
                            bool& useWarp);

    // Upper-bound rounding adjustment applied when converting the analytical
    // double-precision derivation to the packed float record.
    static constexpr float kConservativeMargin = 1.001f;
};
