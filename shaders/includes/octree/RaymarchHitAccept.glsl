#ifndef OCTREE_RAYMARCH_HIT_ACCEPT_GLSL
#define OCTREE_RAYMARCH_HIT_ACCEPT_GLSL

// Hit acceptance operation (raster-parity face and displaced-normal rules).
#include "RaymarchPrelude.glsl"
#include "RaymarchField.glsl"

// Hit acceptance (raster-parity visibility rules).
//   Solid: back-face culling (the raster solid pipeline culls back faces) and
//          DISCARD_BRUSH_INDEX cells are not surfaces at all.
//   Water: the NormalBrush layer defines a water volume, so BOTH the top and
//          bottom water faces are visible (the raster water back-face pass
//          renders the underside when the camera is underwater). Accept
//          horizontal faces with either sign of n.y; reject the near-vertical
//          volume sides, which are the NormalBrush discards that used to
//          appear as water walls.
// Hit acceptance with the actual displaced normal. `baseNormal` is the
// trilinear cell gradient (used to recover the undisplaced shading point);
// `normal` is normal(grad(base - displacement)) and is what visibility,
// lighting, AO, shadow bias and secondary rays consume.
bool rmHitAllowed(uint node, vec3 p, vec3 rd, int material, bool waterRoot,
                  bool frontCrossing, float normalEps, out vec3 baseNormal,
                  out vec3 normal, out float displacement) {
    baseNormal = rmNodeNormal(node, p);
    normal = baseNormal;
    displacement = 0.0;
    if (waterRoot) {
        if (abs(normalize(baseNormal).y) > 1.0e-3) return true;
        // Optional vertical waterfall sheets: accept side-facing water faces
        // only when layer 0 uses WaterFlowMode::Waterfall (profileInfo.z == 3)
        // and the face is front-facing to the ray. Horizontal top/bottom
        // acceptance is unchanged; solid terrain rules are unaffected.
        bool waterfallSheet = waterParams.length() > 0 &&
            int(waterParams[0].profileInfo.z + 0.5) == 3;
        return waterfallSheet && dot(normalize(baseNormal), rd) < 0.0;
    }
    if (material == RAYMARCH_DISCARD_BRUSH) return false;
    if (ubo.debugMode == DEBUG_MODE_ORIGINAL_SDF_SURFACE) {
        // The field bypasses displacement/CSG in this view; keep the
        // visibility test on the base normal so it shows the original
        // isosurface.
        return dot(normalize(baseNormal), rd) < 0.0;
    }
    const bool geoEffect = seMaterialGeometryActive(material);
    if (rmSecondaryCsgActive(material) || geoEffect
#ifndef OCTREE_NO_PROCEDURAL_SDF
        || rmProceduralCsgActive(material)
#endif
        ) {
        // The combined field's gradient is the true surface normal. A CSG
        // field can have a discontinuous gradient at a sharp seam (cube
        // corners, star spikes); if the march arrived from outside, this is
        // still a front crossing and must not be culled just because the
        // finite-difference normal flipped. The shading normal is corrected
        // to face the ray later, so accepting the front crossing preserves
        // closed solids.
        normal = rmCsgNormal(node, p, material, normalEps);
        // rmCsgNormal samples the final field including snow when active.
        return frontCrossing || dot(normalize(normal), rd) < 0.0;
    }
    normal = rmDisplacedNormal(node, material, p, baseNormal, normalEps,
                               displacement);
    if (snowActive()) {
        // The central normal already includes the snow shell; keep the
        // terrain+snow depth only for displacement telemetry.
        displacement += snowHeight(p, baseNormal);
    }
    return dot(normalize(normal), rd) < 0.0;
}

#endif // RAYMARCHHITACCEPT_GLSL
