#ifndef PROC3_MATERIAL_COATING_ASPHALT_GLSL
#define PROC3_MATERIAL_COATING_ASPHALT_GLSL

// Material family 11: Coating / plaster / floor
// Subtype: Asphalt
// Scope-included by Proc3MaterialCoating.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Asphalt aggregate: plate + real stone union.
        float plate = -(0.18 + f.macro * 0.07);
        float ac = max(2.0, floor(p.shapeC.x * 0.7 + 0.5));
        Proc3Cell c = proc3Cell(wq, vec3(ac), 0, seed + 35.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        float r = 0.22 + 0.12 * c.hash;
        float stone = procSdEllipsoid(c.local - vec3(0.05 * (c.hash - 0.5),
                                      0.04, 0.05 * (c.hash2 - 0.5)),
                                      vec3(r, r * 0.65, r * 0.85)) * 2.0;
        f.sdSolid = min(plate, stone - 0.04);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = smoothstep(0.05, -0.03, stone - plate);
        f.jointMask = smoothstep(0.02, -0.04, stone - plate) * 0.35;
        f.bump = clamp(-stone * 0.35, 0.0, 1.0) * 0.25;
#endif

#endif // PROC3_MATERIAL_COATING_ASPHALT_GLSL
