#ifndef OCTREE_RAYMARCH_HIT_RESOLVE_GLSL
#define OCTREE_RAYMARCH_HIT_RESOLVE_GLSL

// Marched-hit shading payload resolution and fragment-global publication.
#include "RaymarchPrelude.glsl"
#include "RaymarchField.glsl"
#include "RaymarchHitRing.glsl"
#include "RaymarchDebugHelpers.glsl"
#include "RaymarchAO.glsl"

// ── Hit shading payload (primary surface and underwater bed) ──────────────
// Reconstruct the same undisplaced base point / material blend / normal the
// raster TES + TCS produce for the triangle under a marched hit. Shared by the
// primary hit and by the lake bed traced for water refraction.
struct RmHitShading {
    vec3 basePos;
    vec3 baseNormal;
    vec3 normal;
    RmSurfaceBlend blend;
    uint blendCell;
    float ao;        // SDF occlusion of the displaced surface (1 = open)
    float dispBound; // |displacement| bound (shadow bias / debug)
    float shadowBias; // extra world-space SDF shadow-origin bias (CSG)
    float snowCoverage; // snow albedo coverage at the hit (0 = bare)
};

// Debug-only reconstruction of the solid hit normal used by the displacement
// diagnostic views and the shadow-debug ray origin. It mirrors the normal
// selection in rmResolveHitShading() without resolving the full shading payload
// (which would duplicate the complete resolver in this module).
vec3 rmDebugSolidNormal(uint rootNode, uint node, int material, vec3 hitPos,
                        vec3 rd, vec3 acceptedNormal) {
    vec3 baseNormal = rmNodeNormal(node, hitPos);
    if (dot(baseNormal, baseNormal) <= 1.0e-12) {
        baseNormal = (dot(acceptedNormal, acceptedNormal) > 1.0e-12)
            ? normalize(acceptedNormal) : vec3(0.0, 1.0, 0.0);
    }
#ifndef OCTREE_NO_PROCEDURAL_SDF
    const bool procCsg = rmProceduralCsgActive(material);
#else
    const bool procCsg = false;
#endif
    const bool csg = rmSecondaryCsgActive(material) || procCsg ||
                     seMaterialGeometryActive(material);
    vec3 n;
    if (csg || rmFieldDisplacementActive(material)) {
        n = (dot(acceptedNormal, acceptedNormal) > 1.0e-12)
            ? normalize(acceptedNormal) : baseNormal;
    } else {
        // Undisplaced solid: ring-blended per-cell normal with direct gradient
        // fallback, matching rmResolveHitShading().
        vec3 fallbackNormal = baseNormal;
        if (dot(fallbackNormal, fallbackNormal) <= 1.0e-12)
            fallbackNormal = rmNodeNormal(node, hitPos);
        const float ringFootprint =
            rmLodCellSize(length(hitPos - ubo.viewPosition)) * RM_RING_LOD_FACTOR;
        uint blendCell;
        RmSurfaceBlend blend;
        if (rmNodeSize(node) <= ringFootprint) {
            blendCell = node;
            blend = rmDefaultBlend(node);
        } else {
            bool nonSurface;
            blendCell = rmFindNodeFromStack(rootNode, node, hitPos, nonSurface);
            if (blendCell == RM_INVALID_NODE || nonSurface) blendCell = node;
            blend = rmBlendAtHit(rootNode, blendCell, hitPos);
        }
        n = (dot(blend.normal, blend.normal) > 1.0e-12)
            ? normalize(blend.normal) : fallbackNormal;
    }
    if (dot(n, rd) > 0.0) n = -n;
    return n;
}

RmHitShading rmResolveHitShading(uint rootNode, uint node, int material,
                                 vec3 hitPos, vec3 rd, vec3 acceptedNormal) {
    RmHitShading h;
    // Recover the UNDISPLACED base point for material sampling: the height map
    // is evaluated at the base vertex and the offset is applied along the base
    // normal. Two fixed-point steps converge for offsets small relative to the
    // feature scale. `acceptedNormal` is the displaced normal (the true
    // surface normal); the base normal is recomputed from the trilinear field
    // and used ONLY for this inverse mapping, never for lighting.
#ifndef OCTREE_NO_PROCEDURAL_SDF
    const bool procCsg = rmProceduralCsgActive(material);
#else
    const bool procCsg = false;
#endif
    const bool geoEffect = seMaterialGeometryActive(material);
    const bool csg = rmSecondaryCsgActive(material) || procCsg || geoEffect;
    vec3 baseNormal = rmNodeNormal(node, hitPos);
    if (dot(baseNormal, baseNormal) <= 1e-12) {
        baseNormal = (dot(acceptedNormal, acceptedNormal) > 1e-12)
            ? normalize(acceptedNormal) : vec3(0.0, 1.0, 0.0);
    }
    // Fixed-point displacement inversion. One rmDisplacement()/snowHeight()
    // call site covers the initial hit sample and both refinement iterations
    // (the NIR inliner duplicates them per static site otherwise).
    float hitDisplacement = 0.0;
    h.basePos = hitPos;
    for (int iter = 0; iter <= 2; ++iter) {
        vec3 sampleP = hitPos;
        if (iter > 0) {
            if (hitDisplacement == 0.0) break;
            baseNormal = rmNodeNormal(node, h.basePos);
            sampleP = h.basePos;
        }
        const float terrainDisp = csg ? 0.0
            : rmDisplacement(node, material, sampleP, baseNormal);
        const float snowDisp = snowActive()
            ? snowHeight(sampleP, baseNormal) : 0.0;
        hitDisplacement = terrainDisp + snowDisp;
        if (iter > 0 || hitDisplacement != 0.0)
            h.basePos = hitPos - baseNormal * hitDisplacement;
    }
    h.baseNormal = baseNormal;

    // R3: skip the ring when the hit cell is already at the LOD target. The
    // footprint is measured from the camera to the hit point: for the primary
    // ray this is exactly the march's t (hitPos = viewPosition + rd * t), and a
    // secondary lobe hit is measured by its true on-screen size, which only
    // makes the gate more conservative.
    uint blendCell;
    const float ringFootprint =
        rmLodCellSize(length(hitPos - ubo.viewPosition)) * RM_RING_LOD_FACTOR;
    if (rmNodeSize(node) <= ringFootprint) {
        blendCell = node;
        // Stored material/type/UV/HSV, zero corner normal (the caller keeps the
        // march's analytic normal).
        h.blend = rmDefaultBlend(node);
    } else {
        // The raster material blend belongs to the base (undisplaced) cell: use
        // that cell when it is in the table, otherwise the hit's own cell.
        bool baseCellNonSurface;
        blendCell = rmFindNodeFromStack(rootNode, node, h.basePos, baseCellNonSurface);
        if (blendCell == RM_INVALID_NODE || baseCellNonSurface) blendCell = node;
        // A CSG hit has no undisplaced base point; the ring must not apply the
        // surface-displacement corner offset.
        h.blend = rmBlendAtHit(rootNode, blendCell, h.basePos);
    }

    // True displacement: use normal(grad(base - disp)) computed by
    // rmDisplacedNormal at the accepted hit; CSG uses the combined-field
    // gradient. The undisplaced solid path must use the ring's interpolated
    // base normal when the ring reconstructed one: the raw per-cell trilinear
    // gradient jumps at every octree cell boundary and visibly facets smooth
    // terrain (the same seams the water path avoids with this same blend).
    // The traversal pass uses a cheap fallback normal for hit acceptance; the
    // final-field six-tap central-difference normal is resolved here in the
    // shading pass so the visible primary/secondary normal is identical for
    // CSG, scalar displacement, effects and snow.
    const float finalNormalEps = clamp(
        rmPixelWorldSize(length(hitPos - ubo.viewPosition)) * 0.5,
        rmNodeSize(node) * 2.0e-4, rmNodeSize(node) * 0.05);
    if (csg) {
        vec3 fallback = (dot(acceptedNormal, acceptedNormal) > 1e-12)
            ? normalize(acceptedNormal) : baseNormal;
        h.normal = rmFinalFieldCentralNormal(node, hitPos, material,
                                             finalNormalEps, fallback);
    } else if (rmFieldDisplacementActive(material)) {
        vec3 fallback = (dot(acceptedNormal, acceptedNormal) > 1e-12)
            ? normalize(acceptedNormal) : baseNormal;
        h.normal = rmFinalFieldCentralNormal(node, hitPos, material,
                                             finalNormalEps, fallback);
    } else {
        // Undisplaced solid: use the ring-blended per-cell normals when the
        // ring is active, exactly like raster vertex-normal interpolation.
        // Fall back to the direct cell gradient when the ring was gated off or
        // could not reconstruct a valid fan (degenerate/isolated cells).
        vec3 fallbackNormal = baseNormal;
        if (dot(fallbackNormal, fallbackNormal) <= 1e-12) {
            fallbackNormal = rmNodeNormal(node, hitPos);
        }
        h.normal = (dot(h.blend.normal, h.blend.normal) > 1e-12)
            ? normalize(h.blend.normal) : fallbackNormal;
    }
    if (dot(h.normal, rd) > 0.0) h.normal = -h.normal; // front surface only
    h.blendCell = blendCell;
    // Snow coverage is resolved in the shared shading body from the same
    // screen-space geometric normal the raster path uses. The per-cell hit
    // normal jumps at octree seams, so evaluating the slope gate here with
    // it switched whole cells between snow and bare terrain and produced a
    // visible cell-sized grid on snowfields. A negative coverage defers the
    // evaluation to shadeSolidSurface().
    h.snowCoverage = snowActive() ? -1.0 : 0.0;

    // Displacement-aware SDF AO: probe radius covers the material's offset
    // amplitude and half a feature wavelength, clamped to the hit cell so the
    // probes stay in the node table region the march already sampled.
    RmDisplacement d = rmDisplacementParams(material);
    // CSG hits are not a surface offset; the shadow bias must follow the
    // inherited cell size, not the (potentially huge) secondary bounds.
    // Snow adds a smooth positive offset on top of every solid shape.
    const float geoBound = seMaterialGeometryBound(material);
    h.dispBound = (csg && !geoEffect) ? 0.0
                      : d.maxAbs + geoBound +
                        (snowActive() ? snowHeightBound() : 0.0);
    // CSG hits need their own world-space shadow bias. The combined field is
    // not a unit-distance field: an accepted hit can sit a visible fraction of
    // a feature inside the zero set in world units, and a unit-SDF-style
    // bias (node epsilon) leaves the shadow origin within that shell, where
    // a shallow Perlin/platonic field still reads as inside and self-shadows
    // pixel by pixel. Use a small fraction of the pattern's declared feature
    // wavelength (`repeat * 0.10`, the same band the march resolves).
    if (geoEffect) {
        const float wavelength = rmDisplacementWavelengthForNode(node, material);
        h.shadowBias = max(wavelength, geoBound) * 0.02;
    } else
#ifndef OCTREE_NO_PROCEDURAL_SDF
    if (csg && procCsg) {
        // Procedural 3D CSG surfaces can sit inside carved joints or on
        // protruding bricks; bias the shadow origin by a fraction of the
        // declared feature/relief band instead of the texture repeat cell.
        float wavelength = rmDisplacementWavelengthForNode(node, material);
        h.shadowBias = max(wavelength, d.maxAbs) * 0.025;
    } else
#endif
    {
        h.shadowBias = csg ? max(d.patternRepeat, 1.0e-4) * 0.10 * 0.025 : 0.0;
    }
    h.ao = 1.0;
    float aoRadius = 0.0;
    if (d.enabled || geoBound > 0.0) {
        float wavelength = rmDisplacementWavelengthForNode(node, material);
        aoRadius = max(max(d.maxAbs, geoBound) * 2.0, wavelength * 0.5);
    }
    if (snowActive()) {
        aoRadius = max(aoRadius, max(snowHeightBound() * 2.0,
                                     snowFeatureWavelength() * 0.25));
    }
    if (aoRadius > 0.0) {
        aoRadius = clamp(aoRadius, rmNodeSize(node) * 5.0e-4,
                         rmNodeSize(node) * 0.5);
        h.ao = rmSdfAO(rootNode, node, hitPos, h.normal, material, aoRadius);
    }
    return h;
}

// Fill the fragment globals shadeSolidSurface() reads. gl_FragDepth is NOT
// touched here: the primary hit owns the depth of the water/solid surface,
// while a secondary (underwater bed) shading pass must not overwrite it.
void rmWriteFragGlobals(vec3 hitPos, RmHitShading h) {
    fragPosWorld = hitPos;
    fragPosWorldNotDisplaced = h.basePos;
    fragNormal = h.normal;
    fragSharpNormal = h.normal;
    fragTexIndices = h.blend.indices;
    fragTextureTypes = h.blend.types;
    fragTexWeights = h.blend.weights;
    fragHSV = h.blend.hsv;
    // Interpolated per-vertex UV scale (OctreeNode::data), matching the
    // raster's interpolated fragUV.
    fragUV = h.blend.uv;
    fragUVScale0 = h.blend.uvScales[0];
    fragUVScale1 = h.blend.uvScales[1];
    fragUVScale2 = h.blend.uvScales[2];
    // Same feed the TES writes (tess levels / 16, clamped to the heat range).
    // The raster's tess levels are per base cell, not per bumped hit.
    fragTessLevel = vec3(rmTessLevel(h.blendCell, rmCachedBrush(h.blendCell), h.basePos));
    fragSdfAO = h.ao;
    fragDisplacementBound = h.dispBound;
    fragShadowBias = h.shadowBias;
    fragSnowCoverage = h.snowCoverage;
}

#endif // RAYMARCHHITRESOLVE_GLSL
