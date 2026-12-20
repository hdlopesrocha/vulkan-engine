#ifndef OCTREE_RAYMARCH_WATER_REFRACTION_GLSL
#define OCTREE_RAYMARCH_WATER_REFRACTION_GLSL

// ── Octree SDF raymarch: water refraction lobe ─────────────────────────────
//
// Owns the refraction half of the raymarched water response: the Snell-bent
// bed ray, the deep-water/procedural-sky background, and the per-layer water
// column absorption/tint lookup. The shared SOLID-root layered march itself is
// issued by RaymarchShadeBody.glsl::shadeRaymarchWaterSDF so both water lobes
// share one rmMarchSolidRoots/rmShadeSolidHit call site (avoiding the RADV
// call-site duplication that comes from two secondary march + shading clones).

bool rmWaterRefractionEnabled(WaterParamsNamed wp) {
    return wp.enableRefraction && ubo.refractionsEnabled != 0u;
}

// Snell-bent refraction ray. Refraction Strength is the amount of bending
// (0 = straight through). The ray starts just below the flat SDF surface: the
// swell is a shading/rotational deformation here, not a geometric displacement
// of the marched plane, so the origin must stay on the real interface.
void rmWaterRefractionRay(vec3 rd, vec3 N, vec3 Nw, vec3 hitPos,
                          WaterParamsNamed wp, bool refractionAllowed,
                          out vec3 refrOrigin, out vec3 refrDir) {
    vec3 snellDir = refract(rd, Nw, 1.0 / max(wp.waterIor, 1.0));
    if (dot(snellDir, snellDir) < 1e-6) snellDir = reflect(rd, Nw); // total internal
    snellDir = normalize(snellDir);
    refrDir = normalize(mix(rd, snellDir,
                            clamp(wp.refractionStrength, 0.0, 1.0)));
    if (!refractionAllowed) refrDir = rd;
    refrOrigin = hitPos - N * 0.02; // just inside the water volume
}

// Deep-water tint + procedural sky for the refraction side (miss path and
// compact primary-continuation water response).
vec3 rmWaterRefractionBackground(vec3 dir, WaterParamsNamed wp) {
    vec3 deep = proceduralSkyGradient(dir, sky.horizonColor,
                                      sky.zenithColor, sky.exponent);
    return mix(deep, wp.waterColor, 0.85);
}

// Apply the water column between the surface and one refracted solid hit:
// measure the column depth on the first hit, attenuate the bed radiance by
// absorption, and tint it toward waterColor according to thickness/transparency.
vec3 rmWaterRefractionApplyColumn(WaterParamsNamed wp, vec3 layerCol,
                                  float hitT, vec3 lobeDir, vec3 N,
                                  inout float thickness,
                                  inout float refrDepth) {
    thickness = min(hitT, max(wp.maxThickness, 0.0));
    if (refrDepth < 0.0) {
        // Measured normal water column depth for contact foam and volumetric
        // in-scatter: the refracted ray's path length projected onto the
        // interface normal.
        refrDepth = hitT * abs(dot(lobeDir, N));
    }
    vec3 mediumTrans = exp(-min(
        wp.absorption * max(thickness * wp.absorptionScale, 0.0),
        vec3(2.5)));
    float depthFade = 1.0 - exp(-thickness * max(wp.depthFalloff, 1e-4));
    if (wp.tintShoreFadeDepth > 0.001 && thickness > 1e-4) {
        depthFade *= smoothstep(0.0, max(wp.tintShoreFadeDepth, 1e-4),
                                thickness);
    }
    float tintBlend = clamp(depthFade * wp.waterTint, 0.0,
                            clamp(1.0 - wp.transparency, 0.0, 1.0));
    return mix(layerCol * mediumTrans, wp.waterColor, tintBlend);
}

#endif // OCTREE_RAYMARCH_WATER_REFRACTION_GLSL
