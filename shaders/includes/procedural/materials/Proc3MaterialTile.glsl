#ifndef PROC3_MATERIAL_TILE_GLSL
#define PROC3_MATERIAL_TILE_GLSL

// Material family 7: Tile / roof / ceramic.
// Evaluates the family-specific structural SDF and shading masks into f.
// Included inside proc3FamilyFields() branch scope; shares the decoded
// common parameters and Proc3Fields f directly (zero call overhead).

 // ── Tile / roof / ceramic ──────────────────────
        float cellY = max(1.0, rows);
        float cellX = max(1.0, floor(cellY * max(aspect, 0.5) + 0.5));
        float cellZ = max(1.0, floor(cellY * 0.5 + 0.5));
        int bond = 1;
        if (sub == 6 || sub == 7 || sub == 8 || sub == 9) {
            cellX = cellY; cellZ = cellY; bond = 0;
        }
        if (sub == 2 || sub == 4) {
            cellX = max(2.0, floor(cellY * max(aspect, 0.5) + 0.5));
            if (mod(cellY, 2.0) > 0.5) cellY += 1.0;
        }
        if (sub == 0 || sub == 1 || sub == 10 || sub == 12) bond = 0;
        if (bond == 1 && mod(cellY, 2.0) > 0.5) cellY += 1.0;
        Proc3Cell c = proc3Cell(wq, vec3(cellX, cellY, cellZ), bond,
                                seed + 19.0);
        #ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.cellHash = c.hash;
        #endif
        vec3 local = c.local;
        float br = clamp(bevel + 0.01, 0.01, 0.14);
        float shape;
        if (sub == 8) { // hex tile prism
            shape = procSdHexPrism(vec3(local.x, local.z, local.y),
                                   vec2(0.44 - jw * 0.4,
                                        0.5 - jw * 0.5)) * 2.0;
        } else if (sub == 2 || sub == 4) { // curved roof barrel (slab ∩ cylinder)
            float radius = 0.46 - jw * 0.3;
            float radial = sqrt(local.x * local.x +
                                local.z * local.z * 0.65);
            shape = max(radial - radius,
                        abs(local.y) - (0.5 - jw * 0.4)) * 2.0;
        } else if (sub == 9) { // octagon tile: square slab intersected with diamond
            float slab = procSdRoundBox(local, vec3(0.5 - jw * 0.5 - br), br) * 2.0;
            float diamond = (abs(local.x) + abs(local.z) -
                             (0.96 - jw * 0.9 + br)) * 0.70710678 * 2.0;
            shape = max(slab, diamond);
        } else {
            float brCell = clamp(br * (0.78 + 0.34 * c.hash), 0.008, 0.12);
            vec3 hb = vec3(0.5 - jw * 0.55 - brCell,
                           0.5 - jw * 0.45 - brCell,
                           0.5 - jw * 0.55 - brCell);
            vec3 shifted;
            shape = proc3ImperfectBlock(local, hb, brCell, c.hash, c.hash2,
                                        jw, erosion, shifted);
            local = shifted;
        }
        shape += f.macro * erg * 0.7;

        // Painted/embossed motif on azulejo, patterned and patchwork tiles:
        // the motif is a real relief modulation of the tile SDF (not just a
        // colour mask) and drives the corresponding secondary colour field.
        float motif = 0.0;
        if (sub == 6 || sub == 7) {
            vec2 t = local.xz;
            float r = length(t);
            // Four petal lobes: union of four circular distance fields. This
            // avoids atan()'s 1/r angular derivative at the tile centre (a
            // non-Lipschitz singularity in the old cos(4*atan) form).
            vec2 pA = vec2(0.12, 0.0);
            vec2 pB = vec2(0.0, 0.12);
            float petalDist = min(
                min(length(t - pA), length(t + pA)),
                min(length(t - pB), length(t + pB))) - 0.075;
            float petals = smoothstep(0.025, -0.02, petalDist);
            float ring = smoothstep(0.028, -0.02, abs(r - 0.30) - 0.022);
            float diamond = smoothstep(0.025, -0.02,
                abs(t.x) + abs(t.y) - 0.16);
            float corners = smoothstep(0.03, -0.02,
                length(abs(t) - vec2(0.30)) - 0.11);
            motif = clamp(max(max(petals, ring), max(diamond, corners)), 0.0, 1.0);
        } else if (sub == 12) { // patchwork insets / sparse coloured tiles
            vec2 t = local.xz;
            float sq = smoothstep(0.025, -0.02,
                max(abs(t.x), abs(t.y)) - 0.29);
            float pick = step(0.46, c.hash2);
            motif = clamp(sq * pick, 0.0, 1.0);
        }
        f.sdSolid = shape - motif * (sub == 12 ? 0.022 : 0.030) *
                    clamp(p.shapeD.w, 0.0, 1.5);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
        f.motif = motif;
        f.secondaryMix = clamp(0.25 + 0.45 * c.hash + 0.25 * motif, 0.0, 1.0);
        f.jointMask = clamp(1.0 - smoothstep(jw * 0.35, jw * 0.95, c.edge),
                            0.0, 1.0);
        if (sub == 6 || sub == 7 || sub == 12) {
            f.bump = max(f.bump, clamp(-shape * 0.35, 0.0, 1.0) * 0.12);
        }
        f.strata = clamp(0.5 + 0.5 * c.local.y, 0.0, 1.0);
#endif

#endif // PROC3_MATERIAL_TILE_GLSL
