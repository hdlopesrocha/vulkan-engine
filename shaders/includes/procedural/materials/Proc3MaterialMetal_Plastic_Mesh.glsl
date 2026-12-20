#ifndef PROC3_MATERIAL_METAL_PLASTIC_MESH_GLSL
#define PROC3_MATERIAL_METAL_PLASTIC_MESH_GLSL

// Material family 10: Metal / tech
// Subtype: Plastic_Mesh
// Scope-included by Proc3MaterialMetal.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Plastic mesh with real through-holes.
        float plate = -0.26;
        float cn = max(2.0, cells);
        Proc3Cell c = proc3Cell(wq, vec3(cn), 0, seed + 31.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        // Three rotated through-slots per cell (Y/triskelion grip mesh);
        // alternate rows mirror the motif for the staggered lattice.
        vec2 l2 = c.local.xz;
        const float a120 = 2.0943951;
        vec2 r1 = vec2(l2.x * cos(0.0) - l2.y * sin(0.0),
                       l2.x * sin(0.0) + l2.y * cos(0.0));
        vec2 r2 = vec2(l2.x * cos(a120) - l2.y * sin(a120),
                       l2.x * sin(a120) + l2.y * cos(a120));
        vec2 r3 = vec2(l2.x * cos(2.0 * a120) - l2.y * sin(2.0 * a120),
                       l2.x * sin(2.0 * a120) + l2.y * cos(2.0 * a120));
        vec3 s1 = vec3(r1.x, c.local.y, r1.y);
        vec3 s2 = vec3(r2.x, c.local.y, r2.y);
        vec3 s3 = vec3(r3.x, c.local.y, r3.y);
        float hole = min(procSdRoundBox(s1, vec3(0.085, 0.5, 0.26), 0.05),
                         min(procSdRoundBox(s2, vec3(0.085, 0.5, 0.26), 0.05),
                             procSdRoundBox(s3, vec3(0.085, 0.5, 0.26), 0.05))) * 2.0;
        f.sdSolid = max(plate, -hole);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(1.0 - smoothstep(0.02, 0.10, -hole) +
                               0.15 * c.hash, 0.0, 1.0);
        f.jointMask = clamp(smoothstep(0.0, 0.10, -hole), 0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_METAL_PLASTIC_MESH_GLSL
