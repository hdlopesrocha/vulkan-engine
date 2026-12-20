#ifndef PROC3_MATERIAL_COATING_LINOLEUM_GLSL
#define PROC3_MATERIAL_COATING_LINOLEUM_GLSL

// Material family 11: Coating / plaster / floor
// Subtype: Linoleum
// Scope-included by Proc3MaterialCoating.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Linoleum: checkerboard colour tiles.
        float cc = max(2.0, floor(rows + 0.5));
        if (mod(cc, 2.0) > 0.5) cc += 1.0;
        float body = proc3Wave1(wq, max(2.0, cc * 0.5), seed + 43.0);
        f.sdSolid = -(body * 0.10 + 0.06) + f.macro * erg * 0.35;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        Proc3Cell c = proc3Cell(wq, vec3(cc), 0, seed + 41.0);
        f.cellHash = c.hash;
        float parity = mod(c.cell.x + c.cell.z, 2.0);
        f.motif = clamp(parity, 0.0, 1.0);
        f.secondaryMix = clamp(parity, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(0.01, 0.045, c.edge), 0.0, 1.0);
        f.bump = max(0.0, body) * 0.08;
#endif

#endif // PROC3_MATERIAL_COATING_LINOLEUM_GLSL
