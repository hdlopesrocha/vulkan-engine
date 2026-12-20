#ifndef PROC3_MATERIAL_GROUND_LEAF_LITTER_GLSL
#define PROC3_MATERIAL_GROUND_LEAF_LITTER_GLSL

// Material family 0: Ground / soil / leaf litter
// Subtype: Leaf_Litter
// Scope-included by Proc3MaterialGround.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Dead leaves: flattened rotated 3D leaf cards.
        vec3 off = vec3((c.hash - 0.5) * 0.22, (c.hash2 - 0.5) * 0.18,
                        (fract(c.hash * 7.3) - 0.5) * 0.22);
        float ang = c.hash * 6.2831853;
        vec2 lr = vec2(cos(ang) * c.local.x - sin(ang) * c.local.y,
                       sin(ang) * c.local.x + cos(ang) * c.local.y);
        vec3 lp = vec3(lr, c.local.z) - off * vec3(0.8, 1.0, 1.0);
        float stone = procSdEllipsoid(lp,
                   vec3(0.30 + 0.10 * c.hash, 0.055 + 0.03 * c.hash2,
                        0.18 + 0.08 * c.hash)) * 2.2;
        if (c.hash2 > 0.30) {
            f.sdSolid = min(soil, stone - 0.02);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = smoothstep(0.05, -0.04, stone);
            f.bump = max(f.bump, clamp(-stone * 0.4, 0.0, 1.0) * 0.35);
#endif
        } else {
            f.sdSolid = soil;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.secondaryMix = clamp(0.35 + 0.35 * f.macro, 0.0, 1.0);
#endif
        }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.strata = clamp(0.5 + 0.5 * body, 0.0, 1.0);
        f.jointMask = clamp(max(fissure * 0.75,
                                smoothstep(-0.02, 0.05, f.sdSolid) * 0.5),
                            0.0, 1.0);
#endif
        f.accentBias = 0.10;

#endif // PROC3_MATERIAL_GROUND_LEAF_LITTER_GLSL
