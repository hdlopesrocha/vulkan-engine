#ifndef OCTREE_RAYMARCH_WATER_REFRACTION_GLSL
#define OCTREE_RAYMARCH_WATER_REFRACTION_GLSL

// ── Octree SDF raymarch: water refraction lobe ─────────────────────────────
// Owns the refraction half of the raymarched water response: the Snell-bent
// bed ray, the deep-water/turbidity background, the per-layer optical column
// (absorption, turbidity/suspended particles, depth colour, visibility,
// scattering, optional caustic bed irradiance) and the refraction-quality
// budget/thickness controls. The shared SOLID-root layered march is issued by
// RaymarchShadeBody.glsl::shadeRaymarchWaterSDF.
#include "../weather/WaterOptics.glsl"
#include "../weather/WaterShoreline.glsl"
#ifdef OCTREE_WATER_ONLY_SHADE
#include "../weather/AtmosphereCheap.glsl"
#else
#include "../weather/AtmosphereLut.glsl"
#endif

bool rmWaterRefractionEnabled(WaterParamsNamed wp) {
    return wp.enableRefraction && ubo.refractionsEnabled != 0u;
}

// Refraction-quality step budget: quality 0 = half, 1 = 3/4, 2 = full.
int rmWaterRefractionBudget(WaterParamsNamed wp) {
    int q = clamp(wp.refractionQuality, 0, 2);
    if (q <= 0) return max(RM_SECONDARY_STEPS / 2, 64);
    if (q == 1) return max((RM_SECONDARY_STEPS * 3) / 4, 64);
    return RM_SECONDARY_STEPS;
}

float rmWaterRefractionThicknessScale(WaterParamsNamed wp) {
    int q = clamp(wp.refractionQuality, 0, 2);
    return q <= 0 ? 0.55 : (q == 1 ? 0.80 : 1.0);
}

// Snell-bent refraction ray. Refraction Strength is the amount of bending
// (0 = straight through). The origin stays just below the real interface;
// the displaced-surface overload below receives the hit position solved from
// the wave field. Deterministic micro-roughness jitter uses the shared clock.
void rmWaterRefractionRay(WaterParamsNamed wp, vec3 rd, vec3 N, vec3 Nw,
                          vec3 hitPos, vec3 surfacePos, float distance,
                          bool refractionAllowed, float time,
                          out vec3 refrOrigin, out vec3 refrDir) {
    float roughness = waterRefractionRoughness(wp, distance);
    vec3 n = waterRoughNormal(Nw, surfacePos, time, roughness);
    if (dot(n, rd) > 0.0) n = Nw;
    vec3 snellDir = refract(rd, n, 1.0 / max(wp.waterIor, 1.0));
    if (dot(snellDir, snellDir) < 1e-6) snellDir = reflect(rd, Nw); // total internal
    snellDir = normalize(snellDir);
    refrDir = normalize(mix(rd, snellDir,
                            clamp(wp.refractionStrength, 0.0, 1.0)));
    if (!refractionAllowed) refrDir = rd;
    // Start below the displaced interface along the interface normal.
    refrOrigin = surfacePos - N * 0.05;
}

// Legacy 7-argument entry point (flat hit position, no explicit distance).
void rmWaterRefractionRay(vec3 rd, vec3 N, vec3 Nw, vec3 hitPos,
                          WaterParamsNamed wp, bool refractionAllowed,
                          out vec3 refrOrigin, out vec3 refrDir) {
    float distance = length(hitPos - ubo.viewPosition);
    rmWaterRefractionRay(wp, rd, N, Nw, hitPos, hitPos, distance,
                         refractionAllowed, sky.windTime, refrOrigin, refrDir);
}

// Deep-water tint + procedural sky for the refraction side (miss path).
vec3 rmWaterRefractionBackground(vec3 dir, WaterParamsNamed wp) {
    vec3 deep = atmosphereSkyEnvironment(
        dir, normalize(-ubo.lightDirection), ubo.viewPosition.y);
    vec3 body = mix(max(wp.waterColor, vec3(0.0)),
                    max(wp.shallowColor, vec3(0.0)),
                    wp.shallowColorDepth > 0.01 ? 0.35 : 0.0);
    float turb = clamp(wp.turbidity + wp.flowSediment * 0.5, 0.0, 1.0);
    body = mix(body, max(wp.turbidityColor, vec3(0.0)), turb * 0.55);
    return mix(deep, body, 0.85);
}

// Apply the water column between the surface and one refracted solid hit:
// measure the column depth on the first hit, attenuate the bed radiance with
// the optical column and return the depth-dependent tinted body.
vec3 rmWaterRefractionApplyColumn(WaterParamsNamed wp, vec3 layerCol,
                                  float hitT, vec3 lobeDir, vec3 N,
                                  inout float thickness,
                                  inout float refrDepth) {
    float maxT = max(wp.maxThickness, 0.0) *
                 rmWaterRefractionThicknessScale(wp);
    thickness = min(hitT, maxT);
    if (refrDepth < 0.0) {
        // Measured normal water column depth for contact foam, shoreline
        // shoaling/breaking, caustics and volumetric in-scatter.
        refrDepth = hitT * abs(dot(lobeDir, N));
    }
    return waterColumnShade(wp, layerCol, thickness, wp.tintShoreFadeDepth);
}

// Caustic-aware column overload for the integration hook: `surfacePos` is the
// wave-displaced interface hit, `bedPos` the refracted bed hit and `sunColor`
// the shadowed sun radiance. Adds focused sunlight onto the bed before the
// water column attenuation, driven by the shared wave field.
vec3 rmWaterRefractionApplyColumn(WaterParamsNamed wp, vec3 layerCol,
                                  float hitT, vec3 lobeDir, vec3 N,
                                  inout float thickness,
                                  inout float refrDepth,
                                  vec3 surfacePos, float time, vec3 sunColor) {
    vec3 col = rmWaterRefractionApplyColumn(wp, layerCol, hitT, lobeDir, N,
                                            thickness, refrDepth);
    if (wp.causticIntensity > 0.0 && refrDepth > 0.0) {
        vec3 caustics = waterCausticIrradiance(wp, surfacePos, time,
                                               refrDepth, sunColor);
        col += caustics * max(wp.waterTint, 0.15) *
               clamp(1.0 - refrDepth / max(wp.maxThickness, 1.0), 0.15, 1.0);
    }
    return col;
}

#endif // OCTREE_RAYMARCH_WATER_REFRACTION_GLSL
