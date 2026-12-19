#ifndef PROC3_MATERIAL_MASONRY_GLSL
#define PROC3_MATERIAL_MASONRY_GLSL

// Material family 6: Masonry (blocks + mortar + pattern).
// Evaluates the family-specific structural SDF and shading masks into f.
// Included inside proc3FamilyFields() branch scope; shares the decoded
// common parameters and Proc3Fields f directly (zero call overhead).

 // ── Masonry (blocks + mortar + pattern) ────────
        float cellY = max(2.0, rows);
        float cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
        // Bricks are square in plan: world X and Z cell counts match.
        float cellZ = cellX;
        int bond = 1;
        if (sub == 4 || sub == 5 || sub == 6) {
            cellX = max(2.0, rows); cellY = max(2.0, rows);
            cellZ = max(2.0, rows); bond = 0;
        } else if (sub == 1 || sub == 2) {
            // Herringbone / basket-weave: square cells with paired bricks
            // alternating orientation per 2x2 block (interlocking lattice).
            cellX = max(2.0, rows); cellY = max(2.0, rows);
            cellZ = max(2.0, rows); bond = 0;
            if (mod(cellX, 2.0) > 0.5) cellX += 1.0;
            if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
            if (mod(cellZ, 2.0) > 0.5) cellZ += 1.0;
        } else if (sub == 3) {
            bond = 0;
        } else if (sub == 8) {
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
            cellY = 0.0; // consumed by the mosaic branch
        } else if (sub == 10) {
            cellY = max(2.0, rows);
        }
        if (cellY > 0.5) {
            if (bond == 1 && mod(cellY, 2.0) > 0.5) cellY += 1.0;
            if (bond == 2 && mod(cellY, 3.0) > 0.5)
                cellY += 3.0 - mod(cellY, 3.0);
            Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), bond,
                                    seed + 17.0);
            #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
            f.cellHash = c.hash;
            #endif
            vec3 local = c.local;
            if (sub == 4 || sub == 5 || sub == 6) { // rubble/cobble/flagstone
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
            } else if (sub == 10) { // hex pavers
                float rr = 0.46 - jw * 0.5;
                float hex = procSdHexPrism(vec3(local.x, local.z, local.y),
                                           vec2(rr, 0.5 - jw * 0.55)) * 2.0;
                f.sdSolid = hex + f.macro * erg;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.25 + 0.55 * c.hash, 0.0, 1.0);
                f.jointMask = clamp(1.0 - smoothstep(rr - 0.08, rr, c.edge),
                                    0.0, 1.0);
#endif
            } else {
                float br = clamp(bevel * (0.78 + 0.34 * c.hash),
                                 0.008, 0.11);
                // Square X/Z brick footprint: equal half extents on both
                // in-plane axes (Y keeps the stacked brick height).
                vec3 hb = vec3(0.5 - jw * 0.55 - br,
                               0.5 - jw * 0.55 - br,
                               0.5 - jw * 0.55 - br);
                vec3 l = local;
                if (sub == 1 || sub == 2) {
                    float block = mod(floor(c.cell.x * 0.5) +
                                      floor(c.cell.z * 0.5), 2.0);
                    if (block > 0.5) l.xz = l.zx;
                    hb = vec3(0.47 - jw * 0.55 - br,
                              0.5 - jw * 0.55 - br,
                              0.47 - jw * 0.55 - br);
                }
                vec3 shifted;
                float brick = proc3ImperfectBlock(l, hb, br, c.hash, c.hash2,
                                                  jw, erosion, shifted);
                brick += max(proc3Wave1(q, max(2.0, rows * 0.6), seed + 37.0),
                             0.0) * erosion * 0.10;
                f.sdSolid = brick;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
                f.secondaryMix = clamp(0.30 + 0.55 * c.hash +
                                       0.12 * f.macro, 0.0, 1.0);
                f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95,
                                                     c.edge), 0.0, 1.0);
                f.bump = max(0.0, c.hash2 - 0.72) * 0.8;
#endif
            }
        }
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        if (f.jointMask < 0.0)
            f.jointMask = clamp(smoothstep(-0.02, 0.06, f.sdSolid), 0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_MASONRY_GLSL
