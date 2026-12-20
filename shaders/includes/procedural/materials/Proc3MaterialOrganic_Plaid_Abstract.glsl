#ifndef PROC3_MATERIAL_ORGANIC_PLAID_ABSTRACT_GLSL
#define PROC3_MATERIAL_ORGANIC_PLAID_ABSTRACT_GLSL

// Material family 12: Organic / crystal / abstract
// Subtype: Plaid_Abstract
// Scope-included by Proc3MaterialOrganic.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Plaid/diamond woven bars (rotated 45°).
        float cc = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 57.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        vec3 local = c.local;
        const float k = 0.70710678;
        vec2 rot = vec2(local.x * k - local.z * k,
                        local.x * k + local.z * k);
        local.xz = rot;
        float barX = procSdRoundBox(local,
                                    vec3(0.5 - jw * 0.4, 0.16, 0.16),
                                    0.05);
        float barY = procSdRoundBox(local,
                                    vec3(0.16, 0.5 - jw * 0.4, 0.16),
                                    0.05);
        float barZ = procSdRoundBox(local,
                                    vec3(0.16, 0.16, 0.5 - jw * 0.4),
                                    0.05);
        float woven = min(barX, min(barY, barZ));
        // Nested concentric diamond terrace steps from strataScale.
        float rf = max(2.0, floor(p.shapeD.x + 0.5));
        float diamond = abs(local.x) + abs(local.z);
        float steps = abs(fract(diamond * rf) - 0.5);
        woven += (steps - 0.25) * 0.10 * clamp(p.shapeD.w, 0.0, 1.5);
        f.sdSolid = woven * 2.2;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        float pick = step(0.5, fract((c.local.x + c.local.y) * cc));
        f.motif = clamp(pick * 0.65 + smoothstep(0.18, 0.02, steps) * 0.35,
                        0.0, 1.0);
        f.secondaryMix = clamp(0.35 + 0.45 * pick + 0.18 * c.hash,
                               0.0, 1.0);
        f.jointMask = clamp(max(smoothstep(0.02, 0.12, woven) * 0.7,
                                smoothstep(0.35, 0.5, steps) * 0.4),
                            0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_ORGANIC_PLAID_ABSTRACT_GLSL
