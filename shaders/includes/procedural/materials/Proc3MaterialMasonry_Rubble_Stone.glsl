#ifndef PROC3_MATERIAL_MASONRY_RUBBLE_STONE_GLSL
#define PROC3_MATERIAL_MASONRY_RUBBLE_STONE_GLSL

// Material family 6: Masonry (blocks + mortar + pattern)
// Shared rubble/cobble/flagstone recipe for subtypes 4, 5 and 6 (the
// flagstone subtype swaps the rounded-box stone for an ellipsoid).
        float rr = 0.5 - jw * 0.55;
        float gap = 1.0 - smoothstep(jw * 0.5, jw * 0.5 + 0.08, c.edge);
        float stone = length(local * vec3(1.0, 1.15, 1.0)) - rr;
        if (sub == 6)
            stone = procSdEllipsoid(local, vec3(rr * 1.05, rr * 0.85,
                                                rr * 1.05));
        f.sdSolid = stone * 2.2 + gap * 0.22 + f.macro * erg;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.secondaryMix = clamp(0.30 + 0.50 * c.hash + 0.15 * f.macro,
                               0.0, 1.0);
        f.jointMask = clamp(gap * 0.9, 0.0, 1.0);
        f.bump = max(clamp(-stone * 0.35, 0.0, 1.0) * 0.22, 0.0);
#endif

#endif // PROC3_MATERIAL_MASONRY_RUBBLE_STONE_GLSL
