#ifndef PROCEDURAL_MATERIAL_3D_GLSL
#define PROCEDURAL_MATERIAL_3D_GLSL

// ─────────────────────────────────────────────────────────────────────────────
// True 3D SDF composite procedural material evaluator.
//
// Every procedural material is a volumetric signed-distance composition of
// four components (primary solid, secondary solid, joint/crevice void and
// accent growth) placed on integer-periodic 3D lattices. Materials choose a
// composition technique through componentB.z:
//   0 Union         — distinct SDF solids are unioned (particles, bricks,
//                     blades, plates) with per-component colours/materials;
//   1 Intersection  — a structural slab/body is intersected with a cutter or
//                     motif field (cut tiles, barrel roof tiles, crystals);
//   2 SurfaceShift  — a single continuous surface is shifted by a signed
//                     height field (plasters, sand ripples, brushed metal).
// Wet profiles additionally build a water film/puddle field (surfaceA.w):
// shallow depressions and joints fill with water, adding a real water SDF to
// the CSG volume and a reflective, smooth, darkened water response in shading.
//
// The same pure evaluator is used:
//   * by the octree raymarcher to displace the surface field F = base - h(p)
//     and compute the displaced hit normal;
//   * by the solid/water shading path for world-space albedo, roughness, AO,
//     reflection (water) and component weights (procEvaluateMaterial3D);
//   * by the procedural generator compute shader, which bakes a representative
//     z=0.5 slice into the legacy five texture arrays as preview/fallback.
//
// `q` is the world-space tile coordinate: q = worldPos * worldUVScale, so one
// unit of q is one texture-array tile and all families wrap exactly at integer
// tile boundaries. Component percentages live in p.componentA and select the
// local component weights; p.componentB.y is the physical relief depth.
//
// Pure GLSL 460: no descriptor bindings, no UBO, no image samplers. The caller
// supplies the ProceduralTextureParamsGpu record (by value).
//
// Layout: common/ holds shared types/math/lattice/component/composition
// helpers; materials/ holds one family dispatcher and one recipe file per
// material subtype (included in the branch scope of proc3FamilyFields below so
// no call/context overhead is emitted in SPIR-V); this file owns the shared
// setup, dispatch and teardown.
// ─────────────────────────────────────────────────────────────────────────────

#include "../../types/ProceduralTextureParamsGpu.glsl"
#include "ProceduralSdf.glsl"
#include "common/Proc3Types.glsl"
#include "common/Proc3Math.glsl"
#include "common/Proc3Lattice.glsl"
#include "common/Proc3Components.glsl"
#include "common/Proc3Block.glsl"

// Family dispatcher: shared setup/teardown around one material recipe file.
Proc3Fields proc3FamilyFields(const ProceduralTextureParamsGpu p, const vec3 q) {
    Proc3Fields f;
    float seed = float(p.header.w % 100000u);
    int fam = int(p.header.y + 0.5);
    int sub = int(p.header.z + 0.5);
    float rows = max(1.0, floor(p.shapeA.x + 0.5));
    float aspect = clamp(p.shapeA.y, 0.2, 4.0);
    float jw = clamp(p.shapeA.z, 0.005, 0.35);
    float bevel = clamp(p.shapeD.y, 0.0, 1.0) * 0.12 + 0.008;
    float erosion = clamp(p.shapeB.z, 0.0, 1.0);
    float warpAmp = clamp(p.shapeB.y, 0.0, 2.0) * 0.02;
    vec3 wq = proc3Warp(q, warpAmp, seed + 13.0);
    f.macro = proc3Wave1(wq, max(1.0, floor(p.extraA.x * 1.5 + 0.5)),
                         seed + 3.0);
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.cellHash = 0.5;
#endif
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.bump = 0.0;
#endif
    f.accentBias = 0.0;
    f.sdSolid = 0.2;
    f.sdAccent = 1.0;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    f.sdWater = 1.0;
    f.accentMask = 0.0;
    f.gapEstimate = 0.0;
    f.secondaryMix = 0.0;
    f.strata = 0.0;
    f.motif = 0.0;
    f.waterMask = 0.0;
    f.wetMask = 0.0;
    f.jointMask = -1.0;
#endif
    float erg = erosion * 0.06;

    if (fam == 0) {
#include "materials/Proc3MaterialGround.glsl"
    } else if (fam == 1) {
#include "materials/Proc3MaterialGrass.glsl"
    } else if (fam == 2) {
#include "materials/Proc3MaterialRock.glsl"
    } else if (fam == 3) {
#include "materials/Proc3MaterialSand.glsl"
    } else if (fam == 4) {
#include "materials/Proc3MaterialMud.glsl"
    } else if (fam == 5) {
#include "materials/Proc3MaterialGravel.glsl"
    } else if (fam == 6) {
#include "materials/Proc3MaterialMasonry.glsl"
    } else if (fam == 7) {
#include "materials/Proc3MaterialTile.glsl"
    } else if (fam == 8) {
#include "materials/Proc3MaterialWood.glsl"
    } else if (fam == 9) {
#include "materials/Proc3MaterialBark.glsl"
    } else if (fam == 10) {
#include "materials/Proc3MaterialMetal.glsl"
    } else if (fam == 11) {
#include "materials/Proc3MaterialCoating.glsl"
    } else {
#include "materials/Proc3MaterialOrganic.glsl"
    }

    // Accent and water components depend on the structural gap layout, so
    // they are built after the family geometry.
    float gapMask = smoothstep(-0.02, 0.05, f.sdSolid);
    Proc3Accent acc = proc3BuildAccent(p, q, f.sdSolid, seed, f.accentBias);
    f.sdAccent = acc.sd;
#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY
    Proc3Water wat = proc3BuildWater(p, q, f.sdSolid, gapMask, seed);
    f.sdWater = wat.sd;
    f.gapEstimate = gapMask;
    if (f.jointMask < 0.0) f.jointMask = gapMask;
    f.jointMask = clamp(max(f.jointMask, gapMask * 0.35), 0.0, 1.0);
    f.accentMask = acc.mask;
    f.waterMask = wat.mask;
    f.wetMask = wat.film;
    if (fam == 12 && sub == 4) { // lava fissures glow along joints
        vec4 pct = proc3NormalizedPct(p);
        f.accentMask = max(f.accentMask,
                           smoothstep(0.0, 0.08, gapMask) *
                               clamp(pct.w * 4.0, 0.0, 1.0));
    }
    if (fam == 2 && sub == 7) { // moss prefers upward cracks/recesses
        vec4 pct = proc3NormalizedPct(p);
        f.accentMask = max(f.accentMask, clamp(gapMask * pct.w * 2.0, 0.0, 1.0));
    }
    f.gapEstimate = clamp(f.gapEstimate, 0.0, 1.0);
    f.accentMask = clamp(f.accentMask, 0.0, 1.0);
    if (f.bump < 0.0) f.bump = 0.0;
#endif
    return f;
}

#include "common/Proc3Composition.glsl"

#endif // PROCEDURAL_MATERIAL_3D_GLSL
