#ifndef PROC3_MATERIAL_BARK_PINE_PLATE_BARK_GLSL
#define PROC3_MATERIAL_BARK_PINE_PLATE_BARK_GLSL

// Material family 9: Bark (ridges, plates, furrows)
// Subtype: Pine_Plate_Bark
// Scope-included by Proc3MaterialBark.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Pine plate bark: interlocked rounded plates.
        float br = clamp(bevel, 0.02, 0.14);
        float hb = 0.5 - jw * 0.5 - br;
        float plate = procSdRoundBox(c.local, vec3(hb), br) * 2.0;
        f.sdSolid = plate + f.macro * erg * 0.5;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.25 + 0.55 * c.hash +
                               0.15 * f.macro, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                             c.edge), 0.0, 1.0);
        f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_BARK_PINE_PLATE_BARK_GLSL
