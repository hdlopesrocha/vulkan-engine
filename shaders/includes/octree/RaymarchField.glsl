#ifndef OCTREE_RAYMARCH_FIELD_GLSL
#define OCTREE_RAYMARCH_FIELD_GLSL

// True-displacement / field evaluation operation (displacement sampling,
// parameter resolution, CSG normal, displaced normal). Included after
// RaymarchPrelude (shared state/includes).
#include "RaymarchPrelude.glsl"
#include "SurfaceEffectField.glsl"

// ── True displacement field ("bend the SDF") ───────────────────────────────
// The displaced surface is the zero set of
//
//     F(p) = d_original(p) - disp(p)
//
// where `disp` is a signed world-space offset: positive moves the surface
// along the base outward normal, negative recesses it. The base field is the
// node's trilinear reconstruction of the stored corner SDFs (a conservative
// approximation of the original signed distance), and the offset is sampled
// from the material height map with the same mapping mode / UV scale the
// surface shader uses. DisplacementField.glsl owns the material resolution and
// sampling so camera and shadow rays evaluate the identical expression.
float rmDisplacementN(uint id, int material, vec3 p, vec3 n) {
    if (!brushIsValid(material)) return 0.0;
    RmDisplacement d = rmDisplacementParams(material);
    if (!d.enabled) return 0.0;
    MaterialMappingNamed m = materialMappingNamed(materials[brushBaseIndex(material)]);
    int texType = int(rmNodes[id].hsv0.w + 0.5);
    vec2 uvScale = rmNodes[id].hsv1.xy;
    float dispLod = (d.pattern == 0)
        ? rmDisplacementHeightLod(uvScale, d.frequency, rmNodeSize(id))
        : 0.0;
    return rmDisplacementValue(d, m, material, texType, uvScale, p, n,
                               dispLod);
}

// Small wrappers keep the march readable; the actual settings/sampling live in
// the shared include.
float rmDisplacement(uint id, int material, vec3 p) {
    if (!rmDisplacementActive(material)) return 0.0;
    return rmDisplacementN(id, material, p, rmNodeNormal(id, p));
}

float rmDisplacement(uint id, int material, vec3 p, vec3 n) {
    if (!rmDisplacementActive(material)) return 0.0;
    return rmDisplacementN(id, material, p, n);
}

// True when the marched field has a surface offset from either the material
// displacement/CSG or the dynamic snow layer. Used by the skip/normal paths
// that must stay conservative while any offset can move the isosurface.
bool rmFieldDisplacementActive(int material) {
    return snowActive() || (brushIsValid(material) && rmDisplacementActive(material));
}

// Node payload stores invLip = 1/max(L,1e-3) (OctreeDerive.comp). Recover a
// conservative bound L_B >= lip(trilinear). Without payload the historical
// fixed factor 0.5 corresponds to L_B = 2.0.
float rmNodeLipInv(uint id) {
    return ((uint(rmNodes[id].meta.w) & RM_FLAG_PAYLOAD) != 0u)
        ? rmNodes[id].hsv1.z : 0.5;
}
float rmNodeLipBound(uint id) {
    return 1.0 / max(rmNodeLipInv(id), 1.0e-6);
}

// Upper bound on ||D n||_2 of the normalized trilinear normal n(p) = g/|g|.
// The trilinear field is quadratic at most; its Hessian has zero diagonal and
// mixed entries bounded by corner differences / sz^2. Hessian spectral norm
// <= Frobenius norm sqrt(2*(hxy^2+hxz^2+hyz^2)); d(g/|g|) = (I-n n^T)Dg/|g|,
// hence ||Dn|| <= ||H||_F / |g|. Degenerate gradients (|g|<1e-6) use the
// sdfCellNormal fallback and return a very large bound so the march remains
// conservative.
float rmNodeNormalDerivativeBound(uint id, vec3 p) {
    const vec3 mn = rmNodeMin(id);
    const float sz = rmNodeSize(id);
    if (!(sz > 1.0e-8)) return 1.0e6;
    float sdf[8];
    for (int i = 0; i < 8; ++i) {
        sdf[i] = rmNodeSdf(id, i);
        if (!sdfIsFinite(sdf[i])) return 1.0e6;
    }
    vec3 local = clamp((p - mn) / sz, vec3(0.0), vec3(1.0));
    float s0 = sdf[0], s1 = sdf[1], s2 = sdf[2], s3 = sdf[3];
    float s4 = sdf[4], s5 = sdf[5], s6 = sdf[6], s7 = sdf[7];
    float dx = ((1.0 - local.y) * (1.0 - local.z) * (s4 - s0) +
                (1.0 - local.y) * local.z * (s5 - s1) +
                local.y * (1.0 - local.z) * (s6 - s2) +
                local.y * local.z * (s7 - s3)) / sz;
    float dy = ((1.0 - local.x) * (1.0 - local.z) * (s2 - s0) +
                (1.0 - local.x) * local.z * (s3 - s1) +
                local.x * (1.0 - local.z) * (s6 - s4) +
                local.x * local.z * (s7 - s5)) / sz;
    float dz = ((1.0 - local.x) * (1.0 - local.y) * (s1 - s0) +
                (1.0 - local.x) * local.y * (s3 - s2) +
                local.x * (1.0 - local.y) * (s5 - s4) +
                local.x * local.y * (s7 - s6)) / sz;
    float gl = length(vec3(dx, dy, dz));
    if (!(gl > 1.0e-6)) return 1.0e6;
    float inv2 = 1.0 / (sz * sz);
    float hxy = max(abs((s6 - s2) - (s4 - s0)),
                    abs((s7 - s3) - (s5 - s1))) * inv2;
    float hxz = max(abs((s5 - s1) - (s4 - s0)),
                    abs((s7 - s3) - (s6 - s2))) * inv2;
    float hyz = max(abs((s3 - s2) - (s1 - s0)),
                    abs((s7 - s6) - (s5 - s4))) * inv2;
    float frob = sqrt(2.0 * (hxy * hxy + hxz * hxz + hyz * hyz));
    return frob / gl;
}

// Bumped trilinear field with conservative Lipschitz metadata.
//   base/maxDisp/csgField keep their public semantics;
//   lip       = world-space Lipschitz bound of the ideal combined field
//               (base + material + snow at this sample);
//   clearance = guaranteed lower bound on |F_ideal(p)| at this sample;
//   early     = true when the returned value is the outside-band base
//               surrogate (its sign is the ideal field's sign and its
//               magnitude exceeds clearance by the band width).
// Every march step uses RM_STEP_ETA * clearance / max(lip,eps), which by the
// Lipschitz inequality guarantees the ideal field keeps the same sign and
// cannot cross zero inside the step.
float rmBaseFieldExLipMaterial(uint id, vec3 p, int material, bool waterRoot,
                               float extraBand, float extraLip,
                       out float base, out float maxDisp, out bool csgField,
                       out float lip, out float clearance, out bool early,
                       out float baseError) {
    vec3 mn = rmNodeMin(id);
    float sz = rmNodeSize(id);
    float sdf[8];
    for (int i = 0; i < 8; ++i) sdf[i] = rmNodeSdf(id, i);
    base = rmTrilinearSdf(sdf, mn, sz, p);
    float LB = rmNodeLipBound(id);
    baseError = 0.0;
#ifdef OCTREE_SDF_COMPRESSION
    float compressedValue, compressedError, compressedLip;
    uint compressedInstance;
    if (rmCompressedEvaluate(p, compressedValue, compressedError,
                             compressedLip, compressedInstance)) {
        base = compressedValue;
        baseError = max(compressedError, 0.0);
        LB = max(LB, compressedLip);
    }
#endif
    maxDisp = 0.0;
    csgField = false;
    lip = LB;
    clearance = max(abs(base) - baseError, 0.0);
    early = false;
    if (waterRoot || !brushIsValid(material) || !rmIsFinite(base)) return base;
    if (ubo.debugMode == DEBUG_MODE_ORIGINAL_SDF_SURFACE) return base;

#ifndef OCTREE_NO_PROCEDURAL_SDF
    bool procPath = false;
    bool geomShift = false;
    uint geomSeed = 0u;
    float matBand = 0.0;
    float Lmat = LB;
    float outerBand = 0.0;
    float tileWorld = 1.0;
    float invLq = 1.0;
    const bool labPath = proc3IsLabBrush(material);
    if (labPath) {
        const float reliefM = proc3BrushReliefMeters(material);
        if (ubo.displacementEnabled == 0u || !proc3BrushEnabled(material) ||
            reliefM <= 1.0e-6)
            return base;
        vec2 uvS = rmNodes[id].hsv1.xy;
        matBand = max(reliefM, 1.0e-4);
        const float Lshift = procLabGeometryLipschitzWorld(uvS, 1.0);
        Lmat = LB + Lshift;
        outerBand = matBand + extraBand + baseError;
        maxDisp = matBand;
        geomShift = true;
        geomSeed = 0u;
        tileWorld = 1.0;
        invLq = 1.0;
        procPath = true;
    } else
#endif
    {
        RmDisplacement d = rmDisplacementParams(material);
        if (!d.enabled) {
            float outerBand0 = extraBand + baseError;
            float tol0 = max(sz * 2.0e-3, 1.0e-4);
            maxDisp = 0.0;
            csgField = false;
            if (outerBand0 > 0.0 && abs(base) > outerBand0 + tol0) {
                early = true;
                lip = LB + extraLip;
                clearance = max(abs(base) - outerBand0, 0.0);
                return base;
            }
            lip = LB;
            clearance = max(abs(base) - baseError, 0.0);
            return base;
        }
#ifndef OCTREE_NO_PROCEDURAL_SDF
        if (d.procedural) {
            vec2 uvS = rmNodes[id].hsv1.xy;
            int last = max(int(proceduralMaterialParams.length()) - 1, 0);
            int profileBase = clamp(brushBaseIndex(material), 0, last);
            const ProceduralTextureParamsGpu pp = proceduralMaterialParams[profileBase];
            const uint ppSeed = pp.header.w;
            const float Lq = max(pp.lipParams.x, 1.0e-4);
            invLq = 1.0 / Lq;
            const float wsBase = proc3WorldScale(uvS, 1.0);
            const float wsEff = proc3CoordinateWorldScaleField(
                pp.lipParams.z, wsBase);
            tileWorld = 1.0 / max(wsEff, 1.0e-6);
            // Graph-backed profiles and explicit SurfaceShift recipes use the
            // scalar d(p)-h(p) path; legacy family Union/Intersection recipes
            // keep the shell CSG with bounded scalar detail on top.
            geomShift = proc3BrushIsSurfaceShift(material);
            const float effMax = max(
                proc3BrushDisplacementMaxAbs(material, uvS, 1.0), 1.0e-4);
            matBand = effMax;
            const float Lshift = geomShift
                ? proc3BrushShiftLipschitzWorld(material, uvS, 1.0) : 0.0;
            const float Ldetail = geomShift ? 0.0
                : proc3BrushDetailLipschitzWorld(material, uvS, 1.0);
            Lmat = geomShift ? (LB + Lshift) : (max(LB, 1.0) + Ldetail);
            outerBand = matBand + extraBand + baseError;
            maxDisp = matBand;
            geomSeed = ppSeed;
            procPath = true;
        } else
#endif
        {
        if (!d.legacy && d.pattern > 0 && d.operation != RM_SECONDARY_DISPLACE) {
            csgField = true;
            maxDisp = d.maxAbs;
            float Lsec = max(d.secondaryCsgLip, 1.0);
            float secondary = rmSecondarySdf(d, p);
            if (!rmIsFinite(secondary)) {
                csgField = false;
                lip = LB;
                clearance = max(abs(base) - baseError, 0.0);
                return base;
            }
            float f;
            if (d.operation == RM_SECONDARY_UNION) f = min(base, secondary);
            else if (d.operation == RM_SECONDARY_INTERSECTION) f = max(base, secondary);
            else f = max(base, -secondary);
            lip = max(LB, Lsec);
            clearance = max(abs(f) - baseError, 0.0);
            return f;
        }

        // Scalar surface offset F = base - disp(p). Outside the amplitude band
        // (widened by extraBand for a snow offset) base has the combined sign and
        // |F| >= |base| - band.
        MaterialMappingNamed mat = materialMappingNamed(materials[brushBaseIndex(material)]);
        float Ldisp = 1.0;
        float dispLod = (d.pattern == 0)
            ? rmDisplacementHeightLod(rmNodes[id].hsv1.xy, d.frequency, sz)
            : 0.0;
        rmFieldDisplacementLod = dispLod;
        if (!d.legacy && d.pattern > 0) {
            Ldisp = max(d.patternDisplacementLip, 1.0e-4);
        } else {
            int hTexType = int(rmNodes[id].hsv0.w + 0.5);
            float normalLip = rmNodeNormalDerivativeBound(id, p);
            Ldisp = rmDisplacementHeightLipschitz(
                d, mat, material, hTexType, rmNodes[id].hsv1.xy, p,
                sdfCellNormal(sdf, mn, sz, p), normalLip, dispLod);
        }
        float Lmat = LB + Ldisp;
        float matBand = d.maxAbs;
        float outerBand = matBand + extraBand + baseError;
        float tol = max(sz * 2.0e-3, 1.0e-4);
        maxDisp = matBand;
        if (matBand > 0.0 && abs(base) > outerBand + tol) {
            early = true;
            csgField = false;
            lip = Lmat + extraLip;
            clearance = max(abs(base) - outerBand, 0.0);
            return base;
        }
        int texType = int(rmNodes[id].hsv0.w + 0.5);
        vec2 uvScale = rmNodes[id].hsv1.xy;
        float disp = rmDisplacementValueLegacy(d, mat, material, texType, uvScale,
                                               p, sdfCellNormal(sdf, mn, sz, p),
                                               dispLod);
        float f = base - disp;
        lip = Lmat;
        csgField = false;
        clearance = max(abs(f) - baseError, 0.0);
        return f;
        }
    }
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (procPath) {
        const float tol = max(sz * 2.0e-3, 1.0e-4);
        if (abs(base) > outerBand + tol) {
            early = true;
            csgField = false;
            lip = Lmat + extraLip;
            clearance = max(abs(base) - outerBand, 0.0);
            return base;
        }
        vec2 uvS = rmNodes[id].hsv1.xy;
        float shiftWorld;
        float rawSd;
        int lastBase = max(int(proceduralMaterialParams.length()) - 1, 0);
        int profileBase = clamp(brushBaseIndex(material), 0, lastBase);
        const float rawRelief = proc3IsLabBrush(material)
            ? proc3BrushReliefMeters(material)
            : proc3TableReliefMeters(profileBase);
        procProceduralBrushGeometry(material, geomSeed, p, uvS, 1.0,
                                    rawRelief, geomShift, false, shiftWorld,
                                    rawSd);
        if (geomShift) {
            float f = base - shiftWorld;
            lip = Lmat;
            clearance = max(abs(f) - baseError, 0.0);
            csgField = false;
            return f;
        }
        csgField = true;
        float materialSdf = rawSd * max(tileWorld, 1.0e-6) * invLq;
        float R = rawRelief;
        float shell = abs(base) - R;
        float addSolid = min(base, max(materialSdf, shell));
        float carved = max(addSolid, min(materialSdf, R - abs(base)));
        // Multi-scale asymmetric detail applied to the final CSG field:
        // F(p) = F_csg(p) - h_detail(p), bounded by the Lmat detail term.
        if (!proc3IsLabBrush(material) && R > 1.0e-6) {
            const ProceduralTextureParamsGpu pp =
                proceduralMaterialParams[profileBase];
            const float wsBase = proc3WorldScale(uvS, 1.0);
            const vec3 q = proc3CoordinateTransform(pp, p, wsBase);
            carved -= proc3DetailDisplacementMeters(pp, q, R, pp.header.w);
        }
        lip = Lmat;
        clearance = max(abs(carved) - baseError, 0.0);
        return carved;
    }
#endif
    return base;
}

// Public base field: material displacement/CSG (rmBaseFieldExLipMaterial)
// composed with the SurfaceEffectStack's geometric layers. The material
// function receives the widened outside band/lip so its early-out stays
// conservative for the combined field; geometric layers are evaluated only
// inside that band. Snow is still applied afterwards by rmFieldExLip().
float rmBaseFieldExLip(uint id, vec3 p, int material, bool waterRoot,
                       float extraBand, float extraLip,
                       out float base, out float maxDisp, out bool csgField,
                       out float lip, out float clearance, out bool early,
                       out float baseError) {
    bool geoActive = false;
    if (!waterRoot && brushIsValid(material) &&
        ubo.debugMode != DEBUG_MODE_ORIGINAL_SDF_SURFACE) {
        geoActive = seMaterialGeometryActive(material);
    }
    float geoBand = 0.0;
    float geoLip = 0.0;
    if (geoActive) {
        vec4 gb = seStackGeometryBounds(material);
        geoBand = max(gb.x, 0.0);
        geoLip = max(gb.y, 0.0);
    }
    float field = rmBaseFieldExLipMaterial(
        id, p, material, waterRoot, extraBand + geoBand, extraLip + geoLip,
        base, maxDisp, csgField, lip, clearance, early, baseError);
    if (geoActive) {
        maxDisp += geoBand;
        if (!early) {
            field = seApplyGeometryLayers(material, id, p, field);
            csgField = true;
            lip += geoLip;
            clearance = max(abs(field) - baseError, 0.0);
        }
    }
    return field;
}

// Clamp a conservative step to the next material-cell discontinuity plane
// (procedural proc3Cell lattice or secondary pattern frame). The field is
// smooth with the declared bound inside each cell and may jump at faces; the
// march must not cross a face in a single step with the pre-face bound. On a
// face the distance is 0, so we advance a tiny numerical nudge and let the
// normal sign-change comparison sample the other side.
float rmClampToMaterialCell(int material, uint node, vec3 p, vec3 rd,
                            float t, float stepLen) {
    if (!brushIsValid(material)) return stepLen;
    float cellDist = 1.0e30;
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (proc3IsLabBrush(material)) {
        // Graph-backed Lab entries evaluate the graph SDF, whose
        // discontinuities are the graph Instance cell faces rather than the
        // legacy profile cell lattice. Only graph-disabled fallback entries
        // use the legacy profile lattice; checking the table header directly
        // also avoids rebuilding RmDisplacement every step.
        if (ubo.displacementEnabled != 0u && proc3BrushEnabled(material)) {
            bool anyLegacy = false;
            const int count = procLabActiveCount();
            for (int i = 0; i < count; ++i) {
                if (proceduralLab.entryGraphs[i].header.x == 0u) {
                    anyLegacy = true;
                    break;
                }
            }
            if (anyLegacy) {
                cellDist = proc3BrushCellBoundaryDistance(
                    material, p, rd, rmNodes[node].hsv1.xy);
            }
        }
    } else if (brushIsProcedural(material)) {
        int last = max(int(proceduralMaterialParams.length()) - 1, 0);
        int base = clamp(brushBaseIndex(material), 0, last);
        if (ubo.displacementEnabled != 0u &&
            proceduralMaterialParams[base].componentB.w > 0.5 &&
            proc3TableReliefMeters(base) > 1.0e-6) {
            vec2 uvS = rmNodes[node].hsv1.xy;
            const float ws = proc3WorldScale(uvS, 1.0);
            const ProceduralTextureParamsGpu pprof =
                proceduralMaterialParams[base];
            const vec4 cellParams = pprof.cellParams;
            const vec3 q = proc3CoordinateTransform(pprof, p, ws);
            const vec3 dq = proc3CoordinateDirection(pprof, rd, ws);
            cellDist = proc3CellBoundaryDistanceFields(
                cellParams.xyz, int(cellParams.w + 0.5), vec3(0.0),
                pprof.shapeB.y, pprof.header.w, q, dq);
        }
    } else
#endif
    {
        RmDisplacement md = rmDisplacementParams(material);
        const int cellType = int(rmNodes[node].hsv0.w + 0.5);
        if (md.enabled && (md.legacy || md.pattern == 0) &&
            mappingUsesAngular(cellType)) {
            MaterialMappingNamed mm = materialMappingNamed(
                materials[brushBaseIndex(material)]);
            cellDist = min(cellDist, textureMappingAngularBranchCutDistance(
                                           mm, p, rd));
        }
        cellDist = min(cellDist, rmSecondaryCellBoundaryDistance(md, p, rd));
    }
    if (cellDist < stepLen) {
        float nudge = max(1.0e-7 * max(1.0, abs(t)), 1.0e-9);
        stepLen = cellDist <= nudge ? min(stepLen, nudge) : cellDist;
    }
    return stepLen;
}

// Legacy public signature (no Lipschitz metadata).
float rmBaseFieldEx(uint id, vec3 p, int material, bool waterRoot,
                    out float base, out float maxDisp, out bool csgField) {
    float lip, clearance, baseError;
    bool early;
    return rmBaseFieldExLip(id, p, material, waterRoot, 0.0, 0.0,
                            base, maxDisp, csgField, lip, clearance, early,
                            baseError);
}

// Canonical geometry evaluation shared by primary/secondary/shadow/AO paths.
// The explicit result records the field class: base-only exact trilinear,
// conservative distance estimator, or invalid (non-finite) result.
SurfaceGeometryResult rmEvaluateSurfaceGeometry(uint id, vec3 p, int material,
                                                bool waterRoot,
                                                uint geometryFlags) {
    SurfaceGeometryResult result;
    result.field = 0.0;
    result.base = 0.0;
    result.maxDisp = 0.0;
    result.lip = 1.0;
    result.clearance = 0.0;
    result.baseError = 0.0;
    result.csgField = false;
    result.early = false;
    result.fieldClass = SURF_FIELD_EXACT_TRILINEAR;
    result.valid = false;
    bool applySnow = (geometryFlags & SURF_GEO_SNOW) != 0u &&
                     !waterRoot && brushIsValid(material) && snowActive() &&
                     !rmShadowFieldPass &&
                     ubo.debugMode != DEBUG_MODE_ORIGINAL_SDF_SURFACE;
    float snowB = 0.0;
    float snowL = 0.0;
    if (applySnow) {
        snowB = snowHeightBound();
        float normalLip = rmNodeNormalDerivativeBound(id, p);
        snowL = snowHeightLipschitzWorld(normalLip);
    }
    float lipBase, clearBase, baseError;
    bool early;
    float field = rmBaseFieldExLip(id, p, material, waterRoot,
                                   applySnow ? snowB : 0.0,
                                   applySnow ? snowL : 0.0,
                                   result.base, result.maxDisp, result.csgField,
                                   lipBase, clearBase, early, baseError);
    result.baseError = baseError;
    result.early = early;
    if (applySnow) result.maxDisp += snowB;
    if (early) {
        result.field = field;
        result.lip = lipBase;
        result.clearance = clearBase;
        result.valid = rmIsFinite(field);
        result.fieldClass = (result.maxDisp > 0.0) ? SURF_FIELD_DISTANCE_ESTIMATOR
                                             : SURF_FIELD_EXACT_TRILINEAR;
        if (!result.valid) result.fieldClass = SURF_FIELD_INVALID;
        return result;
    }
    if (!applySnow) {
        result.field = field;
        result.lip = lipBase;
        result.clearance = clearBase;
        result.valid = rmIsFinite(field);
        result.fieldClass = (result.csgField || result.maxDisp > 0.0)
            ? SURF_FIELD_DISTANCE_ESTIMATOR : SURF_FIELD_EXACT_TRILINEAR;
        if (!result.valid) result.fieldClass = SURF_FIELD_INVALID;
        return result;
    }
    float tol = max(rmNodeSize(id) * 2.0e-3, 1.0e-4);
    result.lip = lipBase + snowL;
    if (abs(field) > snowB + tol) {
        result.field = field;
        result.clearance = max((field > 0.0 ? max(field - snowB, 0.0)
                                        : abs(field)) - baseError, 0.0);
        result.csgField = result.csgField || (field > 0.0 && snowB > 0.0);
        result.valid = rmIsFinite(field);
        result.fieldClass = SURF_FIELD_DISTANCE_ESTIMATOR;
        if (!result.valid) result.fieldClass = SURF_FIELD_INVALID;
        return result;
    }
    vec3 baseN = rmNodeNormal(id, p);
    if (dot(baseN, baseN) <= 1.0e-12) baseN = vec3(0.0, 1.0, 0.0);
    float sf = snowCombinedField(p, field, baseN);
    result.field = sf;
    result.clearance = max(abs(sf) - baseError, 0.0);
    result.csgField = true;
    result.valid = rmIsFinite(sf);
    result.fieldClass = result.valid ? SURF_FIELD_DISTANCE_ESTIMATOR
                               : SURF_FIELD_INVALID;
    return result;
}

// Public field wrapper retained for compatibility. All existing callers use
// the same canonical evaluator above.
float rmFieldExLip(uint id, vec3 p, int material, bool waterRoot,
                   out float base, out float maxDisp, out bool csgField,
                   out float lip, out float clearance) {
    SurfaceGeometryResult r = rmEvaluateSurfaceGeometry(
        id, p, material, waterRoot, SURF_GEO_SNOW);
    base = r.base;
    maxDisp = r.maxDisp;
    csgField = r.csgField;
    lip = r.lip;
    clearance = r.clearance;
    return r.field;
}

// Legacy signature.
float rmFieldEx(uint id, vec3 p, int material, bool waterRoot,
                out float base, out float maxDisp, out bool csgField) {
    float lip, clearance;
    return rmFieldExLip(id, p, material, waterRoot, base, maxDisp, csgField,
                        lip, clearance);
}

// Legacy Wrapper.
float rmField(uint id, vec3 p, int material, bool waterRoot,
              out float base, out float maxDisp) {
    bool csgField;
    float lip, clearance;
    return rmFieldExLip(id, p, material, waterRoot, base, maxDisp, csgField,
                        lip, clearance);
}

// Forward declaration: the legacy displacement wavelength needs the raster
// tessellation level, defined below.
float rmTessLevel(uint id, int material, vec3 p);

// World-space feature wavelength for the conservative in-band step. Uses the
// same settings object as rmField and the legacy tessellation spacing.
float rmDisplacementWavelengthForNode(uint id, int material) {
    const float snowW = snowActive() ? snowFeatureWavelength() : 0.0;
    const float geoW = seMaterialGeometryWavelength(material);
    RmDisplacement d = rmDisplacementParams(material);
    float materialW = 0.0;
    if (d.enabled) {
        float legacyLevels = 1.0;
        if (d.legacy) {
            legacyLevels = clamp(rmTessLevel(id, material, rmNodeMin(id)) * 16.0, 1.0, 64.0);
        }
        materialW = rmDisplacementWavelength(d, rmNodes[id].hsv1.xy, rmNodeSize(id), legacyLevels);
    }
    float result = materialW;
    if (snowW > 0.0 && (result <= 0.0 || snowW < result)) result = snowW;
    if (geoW < 1.0e29 && (result <= 0.0 || geoW < result)) result = geoW;
    return result;
}

// Advance applied after a rejected (back-facing or discarded) sample. The raw
// hit epsilon is far below the pattern's declared feature resolution, so a
// smooth secondary-SDF surface (e.g. 3D Perlin) would otherwise be crawled
// along one epsilon at a time for the rest of the step budget: that rejection
// crawl dominated the Perlin test scene's full-screen frames. Use the same
// 1/8-feature floor the in-band march already treats as unresolvable detail.
// Conservative advancement after a rejected (backface/discard) crossing:
// never exceed eta*clearance/lip; a tiny numerical nudge only guarantees
// forward progress in float precision.
float rmRejectStepConservative(float clearance, float lip, float t) {
    float safe = RM_STEP_ETA * max(clearance, 0.0) / max(lip, 1.0e-6);
    return max(safe, max(1.0e-7 * max(1.0, abs(t)), 1.0e-9));
}

float rmRejectStep(bool csgField, int material, float nodeSize, float eps) {
    if (!csgField || !brushIsValid(material)) return eps;
    float repeat = max(materials[brushBaseIndex(material)].patternParams.z, 1.0e-4);
    float feature = clamp(repeat * 0.10, nodeSize * 1.0e-4, nodeSize * 0.5);
    return max(eps, feature * 0.125);
}

// ── Final-field central-difference normal ─────────────────────────────────
// Samples the canonical final displaced field (original trilinear geometry +
// material displacement/CSG/detail + geometric effects + snow) so primary,
// shadow, AO, water/reflection/refraction and indirect hits share one normal
// contract. The epsilon is adaptive: it follows the hit screen footprint
// passed by the caller, is lifted to a cell-relative precision floor, and is
// clamped inside the owning cell so the stencil never mixes neighbour cells.
#ifndef OCTREE_TRACE_ONLY
float rmFinalFieldSample(uint id, vec3 p, int material) {
    // Direct float-returning canonical final field (base + material
    // displacement/CSG + geometric effects + dynamic snow shell). Kept free of
    // the SurfaceGeometryResult struct return so the six-tap shading normal
    // stays compact enough for RADV's pipeline compiler.
    const bool applySnow = brushIsValid(material) && snowActive() &&
                           !rmShadowFieldPass &&
                           ubo.debugMode != DEBUG_MODE_ORIGINAL_SDF_SURFACE;
    float snowB = 0.0;
    if (applySnow) snowB = snowHeightBound();
    float base, maxDisp, lip, clearance, baseError;
    bool csg, early;
    float field = rmBaseFieldExLip(
        id, p, material, false, applySnow ? snowB : 0.0, 0.0,
        base, maxDisp, csg, lip, clearance, early, baseError);
    if (!rmIsFinite(field)) return 1.0e30;
    if (!applySnow || early) return field;
    const float tol = max(rmNodeSize(id) * 2.0e-3, 1.0e-4);
    if (abs(field) > snowB + tol) return field;
    vec3 baseN = rmNodeNormal(id, p);
    if (dot(baseN, baseN) <= 1.0e-12) baseN = vec3(0.0, 1.0, 0.0);
    return snowCombinedField(p, field, baseN);
}
#endif

#ifdef OCTREE_TRACE_ONLY
// The traversal pass only accepts hits and writes a hit record; the shading
// pass recomputes the exact final-field normal (see rmResolveHitShading). The
// six-tap canonical-field stencil is intentionally excluded from this module:
// besides being dead work before pass 2, RADV's compiler crashes on the
// trace variant when the canonical evaluator is called six times inside hit
// acceptance. Keep a cheap trilinear fallback normal here for culling.
vec3 rmFinalFieldCentralNormal(uint id, vec3 p, int material, float eps,
                               vec3 fallbackNormal) {
    vec3 n = fallbackNormal;
    if (dot(n, n) <= 1.0e-12) n = rmNodeNormal(id, p);
    if (dot(n, n) <= 1.0e-12) n = vec3(0.0, 1.0, 0.0);
    return normalize(n);
}
#else
vec3 rmFinalFieldCentralNormal(uint id, vec3 p, int material, float eps,
                               vec3 fallbackNormal) {
    vec3 mn = rmNodeMin(id);
    vec3 cellMax = mn + vec3(rmNodeSize(id));
    vec3 dFace = min(p - mn, cellMax - p);
    float faceDist = max(min(min(dFace.x, dFace.y), dFace.z), 0.0);
    const float cellSize = max(rmNodeSize(id), 1.0e-5);
    const float precFloor = max(1.0e-5 * max(1.0, length(p)), 1.0e-6);
    const float preferred = max(eps, cellSize * 2.0e-4);
    const float faceLimit = max(faceDist * 0.45, 1.0e-6);
    float h = clamp(preferred, precFloor, faceLimit);
    vec3 fb = fallbackNormal;
    if (dot(fb, fb) <= 1.0e-12) fb = rmNodeNormal(id, p);
    if (dot(fb, fb) <= 1.0e-12) fb = vec3(0.0, 1.0, 0.0);
    fb = normalize(fb);

    for (int attempt = 0; attempt < 2; ++attempt) {
        const float hs = max(h, 1.0e-6);
        vec3 grad = vec3(0.0);
        bool samplesValid = true;
        // One static rmFinalFieldSample call site in a six-iteration loop:
        // repeated scalar call sites let RADV's NIR inliner duplicate the
        // canonical evaluator and crash during pipeline creation.
        for (int i = 0; i < 6; ++i) {
            const int axis = i >> 1;
            const float sgn = (i & 1) == 0 ? 1.0 : -1.0;
            vec3 off = vec3(0.0);
            if (axis == 0) off.x = sgn * hs;
            else if (axis == 1) off.y = sgn * hs;
            else off.z = sgn * hs;
            const float fi = rmFinalFieldSample(id, p + off, material);
            if (!rmIsFinite(fi)) {
                samplesValid = false;
                break;
            }
            if (axis == 0) grad.x += sgn * fi;
            else if (axis == 1) grad.y += sgn * fi;
            else grad.z += sgn * fi;
        }
        if (!samplesValid) return fb;
        grad = grad / (2.0 * hs);
        float gl = dot(grad, grad);
        if (rmIsFinite(gl) && gl > 1.0e-14 && !isnan(gl)) {
            return normalize(grad);
        }
        // Degenerate (near-zero gradient or precision cancellation): retry
        // once with a wider cell-clamped stencil before falling back.
        if (attempt == 0) {
            h = min(max(hs * 4.0, precFloor * 4.0), faceLimit);
            if (h <= hs * 1.01) break;
        }
    }
    return fb;
}
#endif

// Hit-acceptance normal. The traversal pass and the ray-march hit tests inside
// the shading passes only need a stable front/back-facing estimate; the visible
// final-field central-difference normal is resolved once by
// rmResolveHitShading(). Keeping this cheap also avoids duplicating the heavy
// six-tap stencil at every static hit-acceptance call site (RADV cold compile
// memory/time and a trace-variant compiler crash).
vec3 rmHitAcceptNormal(uint id, vec3 p, vec3 fallbackNormal) {
    vec3 n = fallbackNormal;
    if (dot(n, n) <= 1.0e-12) n = rmNodeNormal(id, p);
    if (dot(n, n) <= 1.0e-12) n = vec3(0.0, 1.0, 0.0);
    return normalize(n);
}

// Gradient of the combined field for a CSG / geometric-effect hit.
vec3 rmCsgNormal(uint id, vec3 p, int material, float eps) {
#if defined(OCTREE_TRACE_ONLY) || defined(OCTREE_SHADING_PASS)
    return rmHitAcceptNormal(id, p, rmNodeNormal(id, p));
#else
    return rmFinalFieldCentralNormal(id, p, material, eps,
                                     rmNodeNormal(id, p));
#endif
}

// Secant refinement of a hit accepted inside the (possibly screen-space
// widened) tolerance band. The march only knows the last two field samples of
// the same node, prevT/dPrev and t/d, which bracket the crossing when the band
// is wider than the step; a short secant iteration recovers the sub-band
// crossing, clamped to the band so the hit can never leave it. Only called
// when the screen-space tolerance is active; the plain node epsilon keeps the
// historical acceptance at the sampled t.


// Tessellation level the raster TCS would request for this material at this
// world position (computeEdgeTess with the hit's distance). Feeds the
// DEBUG_MODE_TESS_HEAT view and sizes the bump's fine march step; the raymarch
// itself has no tessellated vertices.
float rmTessLevel(uint id, int material, vec3 p) {
    if (ubo.tessellationEnabled == 0u || !brushIsValid(material)) return 1.0 / 16.0;
    MaterialMappingNamed m = materialMappingNamed(materials[brushBaseIndex(material)]);
    if (!m.mappingEnabled) return 1.0 / 16.0;
    float d = length(p - ubo.viewPosition);
    float t = clamp(1.0 - smoothstep(ubo.tessNearDist, ubo.tessFarDist, d), 0.0, 1.0);
    float minLevel = m.minLevel * ubo.tessellationFactor;
    float maxLevel = m.maxLevel * ubo.tessellationFactor;
    return clamp((mix(minLevel, maxLevel, t) + m.tessLevel * t) / 16.0, 0.0, 4.0);
}

// True displaced normal: N = normalize(grad(F)), F = base - disp.
//
// The base trilinear gradient is already available (rmNodeNormal). The
// displacement gradient is estimated with a regular-tetrahedron finite
// difference of the scalar displacement field:
//
//   grad(f) ~= (3 / 4h) * sum_i (f(p + h e_i) - f(p)) e_i
//
// where e_i are the four unit tetra directions (sum e_i e_i^T = 4/3 I). Four
// displacement samples give a stable, orientation-independent gradient without
// an axis-aligned stencil. `eps` is the world sample offset: large enough to
// avoid texture quantization noise, small enough to resolve the material's
// declared feature band (callers pass ~half a pixel at the hit distance).
vec3 rmDisplacedNormal(uint id, int material, vec3 p, vec3 baseNormal,
                       float eps, out float dispAtHit) {
    dispAtHit = 0.0;
    const bool dispActive = brushIsValid(material) &&
                            rmDisplacementActive(material);
    const bool snowOn = snowActive();
    if (!dispActive && !snowOn) return baseNormal;
    // CSG secondary hit normals are resolved by rmCsgNormal; this entry point
    // is for scalar displacement/snow hits.
    if (rmSecondaryCsgActive(material)
#ifndef OCTREE_NO_PROCEDURAL_SDF
        || rmProceduralCsgActive(material)
#endif
        )
        return baseNormal;

    const bool debugDisp = ubo.debugMode == DEBUG_MODE_DISPLACEMENT_MAGNITUDE ||
                           ubo.debugMode == DEBUG_MODE_DISPLACEMENT_BOUNDS;
    if (debugDisp && dispActive) {
        RmDisplacement d = rmDisplacementParams(material);
        if (d.enabled) {
            MaterialMappingNamed m =
                materialMappingNamed(materials[brushBaseIndex(material)]);
            int texType = int(rmNodes[id].hsv0.w + 0.5);
            vec2 uvScale = rmNodes[id].hsv1.xy;
            dispAtHit = rmDisplacementValue(d, m, material, texType, uvScale,
                                            p, baseNormal, rmFieldDisplacementLod);
            if (snowOn) dispAtHit += snowHeight(p, baseNormal);
        }
    }
    // Final-field central difference over base + scalar displacement + snow.
#if defined(OCTREE_TRACE_ONLY) || defined(OCTREE_SHADING_PASS)
    return rmHitAcceptNormal(id, p, baseNormal);
#else
    return rmFinalFieldCentralNormal(id, p, material, eps, baseNormal);
#endif
}

#endif // RAYMARCHFIELD_GLSL
