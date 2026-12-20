#ifndef PROC3_MATERIAL_MASONRY_PORTUGUESE_WAVE_PAVING_GLSL
#define PROC3_MATERIAL_MASONRY_PORTUGUESE_WAVE_PAVING_GLSL

// Material family 6: Masonry (blocks + mortar + pattern)
// Subtype: Portuguese_Wave_Paving
// Scope-included by Proc3MaterialMasonry.glsl; shares the decoded common
// parameters and Proc3Fields f directly (zero call overhead).
        // Portuguese wave paving: small mosaic tesserae with a wave motif.
        float cc = max(4.0, floor(rows + 0.5));
        if (mod(cc, 2.0) > 0.5) cc += 1.0;
        Proc3Cell m = proc3Cell(wq, vec3(cc), 0, seed + 17.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = m.hash;
        #endif
        float br = clamp(bevel * 0.5, 0.01, 0.06);
        f.sdSolid = procSdRoundBox(m.local, vec3(0.5 - jw * 0.5 - br),
                                   br) * 2.0 + f.macro * erg * 0.4;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        float wave = sin((q.x * 1.5 + q.z * 0.5 + 0.25) * 6.2831853);
        float band = smoothstep(-0.18, 0.18, wave);
        float parity = mod(m.cell.x + m.cell.z, 2.0);
        f.motif = clamp(band * 0.62 + parity * 0.38, 0.0, 1.0);
        f.secondaryMix = clamp(0.25 + 0.55 * f.motif, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.9,
                                             m.edge), 0.0, 1.0);
        f.strata = band;
#endif

#endif // PROC3_MATERIAL_MASONRY_PORTUGUESE_WAVE_PAVING_GLSL
