#ifndef CLOUDS_GLSL
#define CLOUDS_GLSL

// SDF-based procedural volumetric clouds: three altitude tiers sharing one
// noise field, rendered in the fullscreen sky passes.
//   Low  ~2 km      cumulus / towering cumulus / cumulonimbus / stratus
//   Mid  2..7 km    altocumulus / altostratus (water/ice mix)
//   High 5..13+ km  cirrus / cirrocumulus / cirrostratus (ice crystals, streaky)
//
// Phase 1 morphology upgrade:
//   * Hierarchical conservative SDF per formation cell: a clipped base mass,
//     profile-shaped growth lobes/towers, secondary protrusions and (for
//     cumulonimbus) wind-aligned high-altitude anvil volumes. All unions use
//     a cloud-local world-metre smooth union (the generic opSmoothUnion clamps
//     k to 2, which made cloud unions geometrically hard at hundred-metre
//     radii).
//   * Conservative ellipsoid lower bound:
//       g(q) = length(q / radii) - 1,   d = g * min(radii)
//     which is 1/min(radii)-Lipschitz, so |d| lower-bounds geometric distance
//     and the empty-space skip can never jump across cloud. Formation cells
//     are culled using a bounding sphere plus the blend width, with the proof
//     documented in docs/cloud_morphology_upgrade.tex.
//   * Density is strictly supported inside the SDF envelope: edge erosion is
//     inward-only (`min(fine-0.5, 0)`), cores are denser than peripheries and
//     the vertical profile is profile-dependent (flat convective bases).
//   * Empty-space skipping uses only the conservative distance (no forced
//     dtSmall floor), so thin cloud boundaries cannot be skipped.
//
// Requires: ubo.glsl + sky_view.glsl included first (SkyUniform `sky`,
// UniformObject `ubo`, PCG helpers). Perlin noise, the shared wind field and
// the generic SDF framework are pulled in below.
//
// Entry points (signatures unchanged):
//   raymarchClouds(camPos, viewDir, sunDir, sunColor, skyCol, dayFactor, steps)
//   cloudShadowAt(worldPos)
//   cloudApproxForReflection(reflDir)

#include "../noise/Perlin.glsl"
#include "WindField.glsl"
#include "../sdf/SdfPrimitives.glsl"
#include "../sdf/SdfOps.glsl"
#include "../sdf/SdfNoise.glsl"

const float CLOUD_WIND_SHEAR_SECONDS = 90.0;
const float CLOUD_WIND_SHEAR_MAX = 3.0;

// CloudMorphologyProfile ids (src/world/weather/CloudMorphologyProfile.hpp).
const int CLOUD_PROFILE_CUMULUS = 0;
const int CLOUD_PROFILE_TOWERING_CUMULUS = 1;
const int CLOUD_PROFILE_CUMULONIMBUS = 2;
const int CLOUD_PROFILE_STRATOCUMULUS = 3;
const int CLOUD_PROFILE_STRATUS = 4;
const int CLOUD_PROFILE_CIRRUS = 5;

const int CLOUD_PROFILE_COUNT = 6;

// Shared per-tier morphology parameters unpacked from SkyUniform.
struct CloudMorphParams {
    int profile;
    float formationScale;
    float verticalDevelopment;
    float lobeScale;
    float complexity;
    float anvil;
    float edgeErosion;
    float internalVar;
};

// Center cell first so the squared-distance cull gets a tight `best` early.
const ivec2 kCloudCellOffsets[9] = ivec2[9](
    ivec2(0, 0),
    ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1),
    ivec2(1, 1), ivec2(-1, 1), ivec2(1, -1), ivec2(-1, -1));

// Prevailing drift direction from the host-integrated shared-wind
// displacement (SkyUniform.cloudWindDrift).
vec2 cloudWindDir() {
    vec2 d = sky.cloudWindDrift;
    float l = length(d);
    return (l > 1e-4) ? d / l : vec2(1.0, 0.0);
}

// Bulk cloud-domain drift (world metres -> domain units, tier scaled).
vec2 cloudWindVec(float speedMul) {
    float response = clamp(sky.windResponse, 0.0, 10.0);
    return sky.cloudWindDrift * (response * max(sky.timeScale, 0.0) * speedMul);
}

// Local shared-field shear for the noise domain only (never applied to the
// puff SDF, so the conservative skip bound stays valid).
vec2 cloudWindShear(vec3 p, float tierScale, float speedMul) {
    float response = clamp(sky.windResponse, 0.0, 10.0);
    vec2 vDev = windSVF(p, sky.windTime).xz;
    vec2 shear = vDev * (response * speedMul * tierScale * CLOUD_WIND_SHEAR_SECONDS);
    float m = length(shear);
    return shear * (CLOUD_WIND_SHEAR_MAX / (CLOUD_WIND_SHEAR_MAX + m));
}

// Per-tier parameter fetch. t = (coverage, density, scale, windMul),
// geom = (baseHeight, thickness).
void cloudTierParams(int tier, out vec4 t, out vec2 geom, out bool enabled) {
    if (tier == 0) {
        t = vec4(sky.lowCoverage, sky.lowDensity, sky.lowScale, sky.lowWindSpeedMul);
        geom = vec2(sky.lowBaseHeight, sky.lowThickness);
        enabled = (sky.lowEnabled != 0u);
    } else if (tier == 1) {
        t = vec4(sky.midCoverage, sky.midDensity, sky.midScale, sky.midWindSpeedMul);
        geom = vec2(sky.midBaseHeight, sky.midThickness);
        enabled = (sky.midEnabled != 0u);
    } else {
        t = vec4(sky.highCoverage, sky.highDensity, sky.highScale, sky.highWindSpeedMul);
        geom = vec2(sky.highBaseHeight, sky.highThickness);
        enabled = (sky.highEnabled != 0u);
    }
}

// Per-tier morphology parameters from the Phase 1 uniform block.
CloudMorphParams cloudTierMorphology(int tier) {
    vec4 a;
    vec4 b;
    if (tier == 0) {
        a = sky.lowMorphology;
        b = sky.lowMorphologyDetail;
    } else if (tier == 1) {
        a = sky.midMorphology;
        b = sky.midMorphologyDetail;
    } else {
        a = sky.highMorphology;
        b = sky.highMorphologyDetail;
    }
    CloudMorphParams m;
    m.profile = clamp(int(a.x + 0.5), 0, CLOUD_PROFILE_COUNT - 1);
    m.formationScale = clamp(a.y, 0.35, 2.0);
    m.verticalDevelopment = clamp(a.z, 0.0, 1.5);
    m.lobeScale = clamp(a.w, 0.4, 1.8);
    m.complexity = clamp(b.x, 0.0, 1.0);
    m.anvil = clamp(b.y, 0.0, 1.0);
    m.edgeErosion = clamp(b.z, 0.0, 1.0);
    m.internalVar = clamp(b.w, 0.0, 1.0);
    return m;
}

// Scaled cloud domain for one tier (features are O(1), wind-shifted). High
// cirrus is stretched along the wind direction for streaks.
vec2 cloudTierDomain(vec2 xz, int tier, vec4 t) {
    vec2 sp = xz * max(t.z, 1e-7) + cloudWindVec(t.w);
    if (tier == 2) {
        vec2 wdir = cloudWindDir();
        vec2 wperp = vec2(-wdir.y, wdir.x);
        sp = vec2(dot(sp, wdir) * 0.35, dot(sp, wperp));
    }
    return sp;
}

// ── Phase 3 dynamic weather field ──────────────────────────────────────────
// Renderer-facing modulators derived from SkyUniform cloudDynamicsA..F. The
// field lives in world-space kilometres, is advected by the simulated wind and
// carries a moving front line and an advected storm cell. Disabled -> neutral.
struct CloudWeatherMod {
    float coverage;
    float growth;
    float anvilAdd;
    float density;
    float erosion;
    float precip;     // local precipitation distribution factor (1 = disabled)
};

CloudWeatherMod cloudWeatherMods(vec2 xz, int tier) {
    CloudWeatherMod m;
    m.coverage = 1.0;
    m.growth = 1.0;
    m.anvilAdd = 0.0;
    m.density = 1.0;
    m.erosion = 1.0;
    m.precip = 1.0;
    if (sky.cloudDynamicsA.x < 0.5) return m;

    float time = max(sky.cloudDynamicsA.y, 0.0);
    float humidity = clamp(sky.cloudDynamicsA.z, 0.0, 1.0);
    float stability = clamp(sky.cloudDynamicsB.y, 0.0, 1.0);
    float convection = clamp(sky.cloudDynamicsB.w, 0.0, 1.0);
    float cloudDev = clamp(sky.cloudDynamicsC.x, 0.0, 1.0);
    float storm = clamp(sky.cloudDynamicsC.z, 0.0, 1.0);
    float windX = sky.cloudDynamicsF.x;
    float windZ = sky.cloudDynamicsF.y;
    float cloudWater = clamp(sky.cloudDynamicsF.z, 0.0, 1.0);

    vec2 windKm = vec2(windX, windZ) * time * 0.001;
    vec2 wkm = xz * 0.001 - windKm;
    float tierSeed = float(tier) * 3.7;
    float regional = sdfNoise(vec3(wkm * 0.35 + vec2(11.3, 4.7),
                                   tierSeed + 2.0));
    float convNoise = sdfNoise(vec3(wkm * 0.61 + vec2(-7.1, 9.2),
                                    tierSeed + 7.0));

    vec2 fdir = vec2(sky.cloudDynamicsD.x, sky.cloudDynamicsD.y);
    fdir /= max(length(fdir), 1.0e-4);
    float fDist = dot(xz * 0.001, fdir) - sky.cloudDynamicsD.z;
    float fWidth = max(sky.cloudDynamicsD.w, 10.0);
    float frontBand = clamp(sky.cloudDynamicsE.x, 0.0, 1.0) *
                      exp(-(fDist / fWidth) * (fDist / fWidth));
    float behind = (1.0 - smoothstep(-fWidth * 2.5, -fWidth * 0.2, fDist)) *
                   clamp(sky.cloudDynamicsE.x, 0.0, 1.0);

    vec2 stormDelta = xz * 0.001 -
                      vec2(sky.cloudDynamicsE.y, sky.cloudDynamicsE.z);
    float stormRadius = max(sky.cloudDynamicsE.w, 20.0);
    float stormGauss = storm * exp(-dot(stormDelta, stormDelta) /
                                   (stormRadius * stormRadius));

    float localHum = clamp(humidity + 0.30 * frontBand + 0.20 * stormGauss +
                           (regional - 0.5) * 0.26 - 0.14 * behind, 0.0, 1.3);
    float localConv = clamp(convection + 0.30 * frontBand + 0.35 * stormGauss +
                            (convNoise - 0.5) * 0.24 * (0.35 + convection),
                            0.0, 1.5);
    float localDev = clamp(cloudDev + 0.20 * stormGauss + 0.10 * frontBand,
                           0.0, 1.0);
    float localWater = clamp(cloudWater + 0.25 * frontBand + 0.20 * stormGauss,
                             0.0, 1.0);
    float instability = 1.0 - stability;

    float cov = (0.30 + 1.05 * localHum) * (0.65 + 0.65 * localDev);
    cov += 0.25 * frontBand + 0.30 * stormGauss;
    m.coverage = clamp(cov, 0.15, 1.65);
    m.growth = clamp(0.62 + 0.75 * localConv * (0.35 + 0.65 * localHum) +
                     0.45 * stormGauss +
                     0.25 * max(localDev - 0.3, 0.0) +
                     0.15 * instability, 0.45, 2.0);
    m.anvilAdd = clamp(stormGauss * 0.85 +
                       max(localConv - 0.55, 0.0) * 0.35 +
                       localDev * 0.20 * smoothstep(0.5, 0.9, localWater),
                       0.0, 1.0);
    m.density = clamp(0.55 + 0.55 * localHum + 0.35 * localDev +
                      0.35 * stormGauss + 0.15 * frontBand, 0.45, 1.7);
    m.erosion = clamp(1.15 - 0.45 * (1.0 - localHum) + 0.25 * stormGauss,
                      0.5, 1.5);
    // Local precipitation distribution: wetter/more convective regions, the
    // frontal band and the storm cell produce localized rain; dry/clear gaps
    // stay below the global rate. Shared by the cloud renderer, post overlay
    // and (via packed params) the surface-water compute.
    m.precip = clamp((0.30 + 0.70 * localWater) *
                     (0.35 + 0.65 * localHum) *
                     (0.55 + 0.45 * localConv) +
                     0.75 * frontBand + 0.95 * stormGauss,
                     0.15, 1.6);
    return m;
}

// ── Phase 5 multi-scale LOD ────────────────────────────────────────────────
// Continuous filters of the same world-space hierarchical field:
//   meso  = secondary growth lobes / asymmetric anvil detail
//   micro = anchored secondary protrusions + fine edge erosion
//   fine  = detail/internal-variation noise bands (plus per-octave fBm filter)
struct CloudLod {
    float meso;
    float micro;
    float fine;
    float pixelDomain;   // camera pixel footprint in tier noise domain
    float featurePixels; // projected formation pixels (debug/metric)
};

CloudLod cloudFullLod() {
    CloudLod lod;
    lod.meso = 1.0;
    lod.micro = 1.0;
    lod.fine = 1.0;
    lod.pixelDomain = 0.0;
    lod.featurePixels = 1.0e4;
    return lod;
}

CloudLod cloudShadowLod() {
    CloudLod lod = cloudFullLod();
    float shadowDetail = clamp(sky.cloudLodB.y, 0.0, 1.0);
    lod.meso = mix(0.35, 1.0, shadowDetail);
    lod.micro = 0.0;
    lod.fine = 0.0;
    lod.featurePixels = 1.0e3;
    return lod;
}

float cloudLodFade(float px, float threshold, float width) {
    float w = clamp(width, 0.05, 1.9);
    float lo = threshold * max(1.0 - 0.5 * w, 0.05);
    float hi = threshold * (1.0 + 0.5 * w);
    return smoothstep(lo, hi, px);
}

float cloudLodPixelAngle(vec3 viewDir) {
    float deriv = max(length(dFdx(viewDir)), length(dFdy(viewDir)));
    float fallback = max(sky.invScreenSize.y, 1.0e-5);
    return max(max(deriv, fallback * 0.5), 1.0e-5);
}

// Projected screen-space LOD from sample distance, camera pixel angle, tier
// scale and slab thickness. Continuous in distance/angle/resolution; does not
// touch formation seeds/identity or world position.
CloudLod cloudComputeLod(int tier, float distance, float pixelAngle,
                         float thickness) {
    CloudLod lod;
    vec4 t;
    vec2 geom;
    bool enabled;
    cloudTierParams(tier, t, geom, enabled);
    CloudMorphParams m = cloudTierMorphology(tier);
    float scale = max(t.z, 1e-7);
    float fs = clamp(m.formationScale, 0.35, 2.0);
    float scaleEff = scale / fs;
    float dist = max(distance, 1.0);
    float pxPerMetre = 1.0 / max(pixelAngle * dist, 1.0e-4);
    float formationPx = (0.5 / scaleEff) * pxPerMetre;
    float minPx = clamp(sky.cloudLodA.x, 0.25, 12.0);
    float width = clamp(sky.cloudLodA.y, 0.1, 1.8);
    float closeDetail = clamp(sky.cloudLodA.z, 0.05, 1.0);
    float mediumDetail = clamp(sky.cloudLodA.w, 0.05, 1.0);
    float distant = clamp(sky.cloudLodB.x, 0.0, 1.0);
    float mesoThreshold = minPx * mix(2.6, 1.2, distant) /
                          max(mediumDetail, 0.15);
    float microThreshold = minPx * mix(3.0, 1.4, distant) /
                           max(closeDetail, 0.15);
    float fineThreshold = minPx * mix(3.2, 1.4, distant) /
                          max(closeDetail, 0.15);
    float finePx = (0.04 * max(thickness, 1.0)) * pxPerMetre;
    lod.featurePixels = formationPx;
    lod.meso = cloudLodFade(formationPx * 0.62, mesoThreshold, width);
    lod.micro = cloudLodFade(formationPx * 0.24, microThreshold, width);
    lod.fine = cloudLodFade(finePx, fineThreshold, width);
    lod.pixelDomain = pixelAngle * dist * scale;
    return lod;
}

// Band-limited procedural fBm: each octave's contribution is attenuated when
// its feature wavelength falls below the pixel footprint in the noise domain.
float cloudFbmLod(vec3 p, int octaves, float pixelDomain) {
    float total = 0.0;
    float amplitude = 0.5;
    float frequency = 1.0;
    float norm = 0.0;
    float footprint = max(pixelDomain, 1.0e-8);
    for (int i = 0; i < 6; ++i) {
        if (i >= octaves) break;
        float projectedPx = 1.0 / max(frequency * footprint, 1.0e-8);
        float weight = smoothstep(0.35, 1.2, projectedPx);
        total += sdfNoise(p * frequency) * amplitude * weight;
        norm += amplitude * weight;
        amplitude *= 0.5;
        frequency *= 2.0;
    }
    if (norm < 1.0e-4) return 0.5;
    return total / norm;
}

// ── Conservative cloud SDF helpers ─────────────────────────────────────────

// Cloud-local polynomial smooth union in world metres. Unlike the generic
// opSmoothUnion (whose k is clamped to [0,2] for scene-scale SDFs), cloud
// lobes need blends of tens to hundreds of metres. k is clamped non-negative
// only; the result is always <= min(a,b) and differs only for |a-b| < k.
float cloudSmoothUnion(float a, float b, float k) {
    if (k <= 1e-4) return min(a, b);
    float h = clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return mix(b, a, h) - k * h * (1.0 - h);
}

// Yaw rotation of xz by (c,s): local frame aligned with cs = (cos,sin).
vec2 cloudRotateXZ(vec2 q, vec2 cs) {
    return vec2(q.x * cs.x + q.y * cs.y, -q.x * cs.y + q.y * cs.x);
}

// Conservative ellipsoid lower bound in world metres. With q rotated into
// the ellipsoid frame, g = length(q/r) - 1 is 1/min(r)-Lipschitz, therefore
// |g| * min(r) lower-bounds geometric distance to the ellipsoid surface and
// preserves the empty-space skip contract.
float cloudEllipsoidBound(vec3 p, vec3 center, vec3 radii, vec2 cs) {
    vec3 r = max(radii, vec3(0.01));
    vec3 q = p - center;
    q.xz = cloudRotateXZ(q.xz, cs);
    float rmin = min(r.x, min(r.y, r.z));
    return (length(q / r) - 1.0) * rmin;
}

// Profile-dependent vertical density profile (flat convective bases, higher
// tops for developed convection). h01 in [0,1].
float cloudVerticalProfileForProfileG(float h01, int profile, float growth) {
    float bottomEnd = 0.07;
    float topStart = 0.62;
    if (profile == CLOUD_PROFILE_TOWERING_CUMULUS) {
        bottomEnd = 0.045;
        topStart = 0.80;
    } else if (profile == CLOUD_PROFILE_CUMULONIMBUS) {
        bottomEnd = 0.04;
        topStart = 0.88;
    } else if (profile == CLOUD_PROFILE_STRATOCUMULUS) {
        bottomEnd = 0.08;
        topStart = 0.58;
    } else if (profile == CLOUD_PROFILE_STRATUS) {
        bottomEnd = 0.04;
        topStart = 0.64;
    } else if (profile == CLOUD_PROFILE_CIRRUS) {
        bottomEnd = 0.10;
        topStart = 0.55;
    }
    // Dynamic vertical growth opens the upper density plateau smoothly
    // (taller towers/anvil) without changing the flat convective base.
    topStart = mix(topStart, 0.95, clamp((growth - 1.0) * 0.6, 0.0, 0.75));
    float bottom = smoothstep(0.0, bottomEnd, h01);
    float top = 1.0 - smoothstep(topStart, 1.0, h01);
    return bottom * top;
}

float cloudVerticalProfileForProfile(float h01, int profile) {
    return cloudVerticalProfileForProfileG(h01, profile, 1.0);
}

// Legacy wrapper (debug / external callers): resolves the tier profile.
float cloudVerticalProfile(float h01, int tier) {
    CloudMorphParams m = cloudTierMorphology(tier);
    return cloudVerticalProfileForProfile(h01, m.profile);
}

// Height where the projected shadow/coverage field probes each profile.
float cloudShadowProbeHeight(float thickness, int profile) {
    if (profile == CLOUD_PROFILE_CUMULUS) return thickness * 0.30;
    if (profile == CLOUD_PROFILE_TOWERING_CUMULUS) return thickness * 0.42;
    if (profile == CLOUD_PROFILE_CUMULONIMBUS) return thickness * 0.44;
    if (profile == CLOUD_PROFILE_STRATOCUMULUS) return thickness * 0.34;
    if (profile == CLOUD_PROFILE_STRATUS) return thickness * 0.36;
    return thickness * 0.42;
}

// Core depth band used by the density hierarchy (metres).
float cloudCoreBand(float thickness, float verticalDevelopment, float scaleEff) {
    float band = thickness * (0.22 + 0.10 * clamp(verticalDevelopment, 0.0, 1.5));
    float minBand = 0.05 / max(scaleEff, 1e-7);
    return max(band, max(minBand, 1.0));
}

// One formation cell's hierarchical cluster. `best` is updated with base
// mass, growth lobes/towers, secondary protrusions and (cumulonimbus only)
// anvil volumes. `comp` optionally receives component distances for debug
// mode 11. All shapes stay inside the 1.40/scaleEff cell bound used by the
// caller's conservative squared-distance cull.
float cloudCellCluster(vec3 p, vec2 cid, float sb, vec2 windDom,
                       float invScaleEff, float scaleEff, float thickness,
                       float slabBase, vec2 geom, vec4 t,
                       CloudMorphParams m, float region, float structMod,
                       vec2 warp, bool debugComp, out vec3 comp,
                       CloudLod lod) {
    comp = vec3(1e5);
    int prof = m.profile;
    float h1 = sdfHash(vec3(cid, sb + 11.0));
    float h2 = sdfHash(vec3(cid, sb + 12.0));
    float h3 = sdfHash(vec3(cid, sb + 13.0));
    float h4 = sdfHash(vec3(cid, sb + 14.0));
    float h5 = sdfHash(vec3(cid, sb + 15.0));

    vec2 centerCell = cid + 0.5 + (vec2(h1, h2) - 0.5) * 0.62 + warp;
    vec2 centerW = (centerCell - windDom) * invScaleEff;
    float cellMod = 0.80 + 0.40 * structMod;
    float baseRx = (0.24 + 0.12 * h3) * (0.65 + 0.55 * region) * cellMod;
    baseRx = min(baseRx, 0.45) * invScaleEff;

    float verticalDev = m.verticalDevelopment;
    float vMul = 0.45 + 0.85 * verticalDev;
    float baseVFrac = 0.16;
    float growVFrac = 0.18;
    float centerBase = 0.28;
    float centerRange = 0.26;
    float spread = 0.58;
    float lobeHFactor = 1.00;
    if (prof == CLOUD_PROFILE_TOWERING_CUMULUS) {
        baseVFrac = 0.16; growVFrac = 0.32; centerBase = 0.20;
        centerRange = 0.46; spread = 0.30; lobeHFactor = 0.86;
    } else if (prof == CLOUD_PROFILE_CUMULONIMBUS) {
        baseVFrac = 0.17; growVFrac = 0.38; centerBase = 0.18;
        centerRange = 0.56; spread = 0.26; lobeHFactor = 0.90;
    } else if (prof == CLOUD_PROFILE_STRATOCUMULUS) {
        baseVFrac = 0.075; growVFrac = 0.075; centerBase = 0.22;
        centerRange = 0.12; spread = 0.72; lobeHFactor = 1.08;
    } else if (prof == CLOUD_PROFILE_STRATUS) {
        baseVFrac = 0.055; growVFrac = 0.050; centerBase = 0.24;
        centerRange = 0.08; spread = 0.80; lobeHFactor = 1.15;
    } else if (prof == CLOUD_PROFILE_CIRRUS) {
        baseVFrac = 0.060; growVFrac = 0.055; centerBase = 0.26;
        centerRange = 0.10; spread = 0.62; lobeHFactor = 1.25;
    }

    float blendK = max(min(0.16 * baseRx, 0.09 * invScaleEff), 1.5);
    vec2 windDir = cloudWindDir();
    vec2 windPerp = vec2(-windDir.y, windDir.x);
    float windYaw = atan(windDir.y, windDir.x);

    // ── Base mass (clipped by the slab base and fast bottom density fade) ──
    float baseCenterY = slabBase + thickness * (0.06 + 0.06 * h2);
    float baseRy = thickness * baseVFrac * (0.75 + 0.35 * vMul) * (0.75 + 0.50 * h1);
    baseRy = clamp(baseRy, thickness * 0.02, thickness * 0.35);
    float baseRX = min(baseRx * (0.84 + 0.28 * h4), 0.45 * invScaleEff);
    float baseRZ = min(baseRx * (0.84 + 0.28 * h5), 0.45 * invScaleEff);
    float baseYaw = h4 * 6.2831853;
    vec2 baseCs = vec2(cos(baseYaw), sin(baseYaw));
    vec3 baseCenter = vec3(centerW.x, baseCenterY, centerW.y);
    vec3 baseRadii = vec3(baseRX, baseRy, baseRZ);
    float dBase = cloudEllipsoidBound(p, baseCenter, baseRadii, baseCs);
    float best = dBase;
    if (debugComp) comp.x = min(comp.x, dBase);

    // Growth lobe anchors for satellite protrusions.
    vec3 lobe0C = baseCenter;
    vec3 lobe0R = baseRadii;
    vec2 lobe0Cs = baseCs;
    vec3 lobe1C = baseCenter;
    vec3 lobe1R = baseRadii;
    vec2 lobe1Cs = baseCs;

    // ── Growth lobes / convective towers ──
    float growVyBase = growVFrac * vMul;
    float growVyFrac = clamp(growVyBase, 0.025, 0.46);
    for (int li = 0; li < 3; ++li) {
        if (li > 0 && lod.meso <= 0.002) continue;
        float liF = float(li);
        float lobeActive = 1.0;
        if (li == 1) lobeActive = smoothstep(0.12, 0.55, m.complexity);
        else if (li == 2) lobeActive = smoothstep(0.40, 0.85, m.complexity);
        if (lobeActive <= 0.01) continue;
        float hs = sdfHash(vec3(cid, sb + 21.0 + liF * 5.0));
        float hu = sdfHash(vec3(cid, sb + 22.0 + liF * 5.0));
        float hv = sdfHash(vec3(cid, sb + 23.0 + liF * 5.0));
        float phase = liF * 0.5;
        float centerFrac = centerBase + centerRange * phase + (hs - 0.5) * 0.08;
        centerFrac = clamp(centerFrac, 0.03, 0.97);
        float lobeH = baseRx * (0.50 + 0.24 * hu) * m.lobeScale * lobeHFactor;
        lobeH = min(lobeH, 0.60 * invScaleEff);
        float lobeVy = thickness * growVyFrac * (0.75 + 0.35 * hs);
        lobeVy = clamp(lobeVy, thickness * 0.02, thickness * 0.46);
        float offMag = baseRx * spread * (0.55 + 0.45 * hv);
        offMag = min(offMag, 0.30 * invScaleEff);
        float ang = hv * 6.2831853;
        vec2 dir;
        if (prof == CLOUD_PROFILE_CIRRUS) {
            float side = hv * 2.0 - 1.0;
            float crossSide = (hu - 0.5) * 0.5;
            dir = normalize(windDir * side + windPerp * crossSide + vec2(1e-4, 0.0));
        } else {
            dir = vec2(cos(ang), sin(ang));
        }
        vec2 lobeCenterW = centerW + dir * offMag;
        vec3 lobeCenter = vec3(lobeCenterW.x,
                               slabBase + thickness * centerFrac,
                               lobeCenterW.y);
        float yaw = (prof == CLOUD_PROFILE_CIRRUS)
            ? windYaw + (hu - 0.5) * 0.5
            : hv * 6.2831853;
        vec2 cs = vec2(cos(yaw), sin(yaw));
        float aniso = 0.82 + 0.36 * hu;
        float rx = lobeH * aniso;
        float rz = lobeH * (1.64 - aniso);
        if (prof == CLOUD_PROFILE_CIRRUS) {
            rx = min(lobeH * 1.35, 0.60 * invScaleEff);
            rz = lobeH * 0.62;
        }
        rx = min(rx, 0.60 * invScaleEff);
        rz = min(rz, 0.60 * invScaleEff);
        vec3 lobeR = vec3(rx, lobeVy, rz) * vec3(1.0, 1.0, 1.0);
        if (li > 0) {
            float mB = clamp(lod.meso, 0.0, 1.0);
            lobeCenter = mix(baseCenter, lobeCenter, mB);
            lobeR *= mB;
            vec2 csMix = mix(baseCs, cs, mB);
            float csLen = length(csMix);
            cs = csLen > 1.0e-3 ? csMix / csLen : baseCs;
        }
        float dLobe = cloudEllipsoidBound(p, lobeCenter, lobeR, cs);
        best = cloudSmoothUnion(best, dLobe, blendK);
        if (debugComp) comp.y = min(comp.y, dLobe);
        if (li == 0) { lobe0C = lobeCenter; lobe0R = lobeR; lobe0Cs = cs; }
        if (li == 1) { lobe1C = lobeCenter; lobe1R = lobeR; lobe1Cs = cs; }
    }

    // ── Secondary protrusions (attached to growth lobes, never free-floating) ──
    for (int si = 0; si < 2; ++si) {
        if (lod.micro <= 0.002) continue;
        float gate = (si == 0)
            ? smoothstep(0.0, 0.32, m.complexity)
            : smoothstep(0.42, 0.82, m.complexity);
        if (gate <= 0.01) continue;
        float hs = sdfHash(vec3(cid, sb + 41.0 + float(si) * 3.0));
        float hu = sdfHash(vec3(cid, sb + 42.0 + float(si) * 3.0));
        vec3 parentC = (si == 0) ? lobe0C : lobe1C;
        vec3 parentR = (si == 0) ? lobe0R : lobe1R;
        float parentMinH = min(parentR.x, parentR.z);
        float childH = parentMinH * (0.42 + 0.22 * hs) * gate
                     * clamp(m.lobeScale, 0.4, 1.8);
        childH = clamp(childH, 0.04 * invScaleEff, 0.34 * invScaleEff);
        float childVy = min(parentR.y * 0.55,
                            thickness * (0.035 + 0.045 * hs))
                      * (0.6 + 0.4 * gate);
        childVy = max(childVy, thickness * 0.015);
        float ang = hs * 6.2831853;
        vec2 offDir = vec2(cos(ang), sin(ang));
        vec3 childCenter = parentC + vec3(
            offDir.x * parentR.x * 0.58,
            parentR.y * (0.22 + 0.38 * hu),
            offDir.y * parentR.z * 0.58);
        float yaw = hu * 6.2831853;
        vec2 cs = vec2(cos(yaw), sin(yaw));
        vec3 childR = vec3(childH, childVy, childH * (0.80 + 0.32 * hs));
        {
            float mI = clamp(lod.micro, 0.0, 1.0);
            childCenter = mix(parentC, childCenter, mI);
            childR *= mI;
        }
        float dChild = cloudEllipsoidBound(p, childCenter, childR, cs);
        best = cloudSmoothUnion(best, dChild, blendK * 0.7);
        if (debugComp) comp.y = min(comp.y, dChild);
    }

    // ── Anvil (cumulonimbus only): broad, wind-aligned upper sheet emerging
    // from the tower tops. Two overlapping flattened ellipsoids per cell merge
    // across neighbouring cells into an irregular spreading anvil.
    if (prof == CLOUD_PROFILE_CUMULONIMBUS && m.anvil > 0.001) {
        float anv = m.anvil;
        for (int ai = 0; ai < 2; ++ai) {
            float hs = sdfHash(vec3(cid, sb + 51.0 + float(ai) * 4.0));
            float hu = sdfHash(vec3(cid, sb + 52.0 + float(ai) * 4.0));
            float hv = sdfHash(vec3(cid, sb + 53.0 + float(ai) * 4.0));
            float rx = baseRx * (1.20 + 1.25 * anv) * (0.85 + 0.30 * hv) * cellMod;
            rx = min(rx, 0.72 * invScaleEff);
            float rz = baseRx * (0.55 + 0.55 * anv) * (0.80 + 0.35 * hu);
            rz = min(rz, 0.46 * invScaleEff);
            float ry = thickness * (0.035 + 0.045 * anv) * (0.75 + 0.40 * hs);
            ry = clamp(ry, thickness * 0.015, thickness * 0.085);
            float aY = slabBase + thickness * clamp(
                0.80 + 0.08 * hv + (ai == 0 ? 0.0 : 0.045), 0.70, 0.96);
            float along = baseRx * (0.55 + 0.40 * hv) * (hs - 0.5);
            float cross = baseRx * (0.42 + 0.35 * hu) * (hv - 0.5);
            if (ai == 1) along -= baseRx * 0.35;
            vec2 anvXZ = centerW + windDir * along + windPerp * cross;
            // Clamp center offset so every anvil stays inside the cell bound.
            vec2 fromCell = anvXZ - centerW;
            float maxOff = 0.15 * invScaleEff;
            float fromLen = length(fromCell);
            if (fromLen > maxOff) anvXZ = centerW + fromCell * (maxOff / fromLen);
            vec3 anvCenter = vec3(anvXZ.x, aY, anvXZ.y);
            vec2 cs = vec2(cos(windYaw), sin(windYaw));
            float dAnv = cloudEllipsoidBound(
                p, anvCenter, vec3(rx, ry, rz), cs);
            best = cloudSmoothUnion(best, dAnv, blendK);
            if (debugComp) comp.z = min(comp.z, dAnv);
        }
    }
    return best;
}

// Core conservative puff SDF. Optional component distances support debug
// view 11; normal callers pass debugComp=false and ignore comp.
float cloudPuffSDFCore(vec3 p, int tier, bool debugComp, out vec3 comp,
                       CloudLod lod) {
    comp = vec3(1e5);
    vec4 t;
    vec2 geom;
    bool enabled;
    cloudTierParams(tier, t, geom, enabled);
    if (!enabled) return 1e5;
    float thickness = max(geom.y, 1.0);
    if (p.y <= geom.x || p.y >= geom.x + thickness) return 1e5;
    CloudMorphParams m = cloudTierMorphology(tier);
    CloudWeatherMod wm = cloudWeatherMods(p.xz, tier);
    m.verticalDevelopment = clamp(m.verticalDevelopment * wm.growth, 0.0, 1.5);
    m.anvil = clamp(m.anvil + wm.anvilAdd, 0.0, 1.0);
    m.lobeScale = clamp(m.lobeScale * (0.90 + 0.10 * wm.growth), 0.4, 1.8);
    m.edgeErosion = clamp(m.edgeErosion * wm.erosion, 0.0, 1.0);
    float scale = max(t.z, 1e-7);
    float fs = clamp(m.formationScale, 0.35, 2.0);
    float scaleEff = scale / fs;
    float invScaleEff = 1.0 / scaleEff;
    vec2 spFull = cloudTierDomain(p.xz, tier, t);
    vec2 sp = spFull / fs;
    vec2 windFull = cloudWindVec(t.w);
    vec2 windDom = windFull / fs;

    // Low-frequency regional mask + structural variation/warp. The warp moves
    // lobe placement only; it never distorts the SDF metric.
    float tSeed = float(tier) * 7.3 + 3.0;
    float region = sdfNoise(vec3(sp * 0.11, tSeed));
    float structMod = sdfNoise(vec3(sp * 0.23 + vec2(3.1, 7.7), tSeed + 21.0));
    vec2 warp;
    warp.x = (sdfNoise(vec3(sp * 0.31, tSeed + 31.0)) - 0.5) * 0.32;
    warp.y = (sdfNoise(vec3(sp * 0.31, tSeed + 37.0)) - 0.5) * 0.32;

    float cov = clamp(t.x * wm.coverage, 0.0, 1.0);
    float emptyFrac = (1.0 - cov) * 0.55 - region * 0.4;
    if (m.profile == CLOUD_PROFILE_TOWERING_CUMULUS) emptyFrac *= 0.85;
    else if (m.profile == CLOUD_PROFILE_CUMULONIMBUS) emptyFrac *= 0.72;
    else if (m.profile == CLOUD_PROFILE_STRATUS) emptyFrac *= 0.65;
    else if (m.profile == CLOUD_PROFILE_STRATOCUMULUS) emptyFrac *= 0.78;

    vec2 cellId = floor(sp);
    float sb = float(tier) * 17.0;
    float cellR = 1.40 * invScaleEff;
    float kCellMax = 0.10 * invScaleEff + 2.0;
    float best = 1e5;
    for (int ci = 0; ci < 9; ++ci) {
        vec2 cid = cellId + vec2(kCloudCellOffsets[ci]);
        float h0 = sdfHash(vec3(cid, sb + 1.0));
        if (h0 < emptyFrac) continue;
        vec2 cellRefCell = cid + 0.5;
        vec2 cellRefW = (cellRefCell - windDom) * invScaleEff;
        if (best < 5.0e3) {
            vec2 q = p.xz - cellRefW;
            float rejectR = best + kCellMax + cellR;
            if (rejectR <= 0.0 || dot(q, q) >= rejectR * rejectR) continue;
        }
        vec3 compLocal;
        float d = cloudCellCluster(p, cid, sb, windDom, invScaleEff,
                                   scaleEff, thickness, geom.x, geom, t, m,
                                   region, structMod, warp, debugComp,
                                   compLocal, lod);
        best = min(best, d);
        if (debugComp) comp = min(comp, compLocal);
    }
    return best;
}

float cloudPuffSDFLod(vec3 p, int tier, CloudLod lod) {
    vec3 unused;
    return cloudPuffSDFCore(p, tier, false, unused, lod);
}

float cloudPuffSDF(vec3 p, int tier) {
    return cloudPuffSDFLod(p, tier, cloudFullLod());
}

// ── Density model ───────────────────────────────────────────────────────────

// Animated domain warp (detailStrength-scaled). Returns the warp offset in
// scaled-domain units.
vec2 cloudWarpOffset(vec2 sp, int tier) {
    float tSeed = float(tier) * 7.3;
    float wamp = 0.10 + clamp(sky.detailStrength, 0.0, 1.0) * 0.45;
    float drift = sky.cloudTime * 0.02;
    float wx = sdfNoise(vec3(sp * 0.5 + vec2(drift, -drift * 0.6), tSeed));
    float wy = sdfNoise(vec3(sp * 0.5 + vec2(-drift * 0.7, drift), tSeed + 4.7));
    return (vec2(wx, wy) - 0.5) * 2.0 * wamp;
}

// Coverage shaping: field in [0,1] -> density in [0,1]. coverage 0 = clear.
float cloudShapeCoverage(float n, float coverage) {
    float lo = 1.0 - coverage * 0.92;
    return smoothstep(lo, lo + 0.35, n);
}

// Full SDF-backed density. Strict support contract: returns 0 whenever
// sdfW >= 0, because edge erosion only carves inward from the SDF boundary.
float cloudSlabDensityFromSdfLod(vec3 pos, int tier, bool cheap, float sdfW,
                                   CloudLod lod) {
    vec4 t;
    vec2 geom;
    bool enabled;
    cloudTierParams(tier, t, geom, enabled);
    if (!enabled) return 0.0;
    float thickness = max(geom.y, 1.0);
    float h01 = (pos.y - geom.x) / thickness;
    if (h01 <= 0.0 || h01 >= 1.0) return 0.0;
    if (sdfW >= 0.0) return 0.0;
    float scale = max(t.z, 1e-7);
    CloudMorphParams m = cloudTierMorphology(tier);
    CloudWeatherMod wm = cloudWeatherMods(pos.xz, tier);
    float effCoverage = clamp(t.x * wm.coverage, 0.0, 1.0);
    float fs = clamp(m.formationScale, 0.35, 2.0);
    float scaleEff = scale / fs;
    float tSeed = float(tier) * 7.3;
    vec2 sp = cloudTierDomain(pos.xz, tier, t);
    float coreBand = cloudCoreBand(thickness, m.verticalDevelopment * wm.growth, scaleEff);
    float core = clamp(-sdfW / coreBand, 0.0, 1.0);
    float interior = smoothstep(0.0, 1.0, core);
    // Support ramp: the thin hierarchical ellipsoids only reach ~0.3-0.65 of
    // the slab-scale core band, so this lets occupied formation interiors pass
    // the coverage threshold while keeping the structural interior term.
    float support = smoothstep(0.0, 0.35, core);
    float vp = cloudVerticalProfileForProfileG(h01, m.profile, wm.growth);
    if (vp <= 1e-5) return 0.0;

    if (cheap) {
        vec2 spCheap = sp;
        float base = cloudFbmLod(vec3(spCheap, tSeed), 3, lod.pixelDomain);
        float field = base * 0.55 + max(interior, support) * 0.45;
        float cov = cloudShapeCoverage(field, effCoverage);
        if (tier == 2) cov *= cov;
        float inside = smoothstep(0.0, thickness * 0.06, -sdfW);
        float coreMix = mix(0.84, 1.06, interior);
        float cheapVar = mix(1.0, coreMix,
                             clamp(m.internalVar, 0.0, 1.0) * 0.6);
        float dens = cov * inside * vp * cheapVar * wm.density *
                     max(t.y, 0.0);
        return max(dens, 0.0);
    }

    vec2 warped = sp + cloudWarpOffset(sp, tier)
                + cloudWindShear(pos, scale, t.w);
    int octs = (tier == 0) ? 5 : 4;
    float base = cloudFbmLod(vec3(warped, tSeed), octs, lod.pixelDomain);
    float field = base * 0.55 + max(interior, support) * 0.45;
    float cov = cloudShapeCoverage(field, effCoverage);
    if (tier == 2) cov *= cov;
    float dens = cov;
    if (sky.detailStrength > 0.001 && lod.fine > 0.01) {
        float d = cloudFbmLod(vec3(warped * 3.7 + 13.1, tSeed + 5.0), 3,
                              lod.pixelDomain * 3.7);
        dens = mix(dens, dens * (0.55 + 0.9 * d),
                   clamp(sky.detailStrength, 0.0, 1.0) *
                   clamp(lod.fine, 0.0, 1.0));
    }
    // Inward-only fine edge erosion: positive density requires sdfW < 0.
    // Micro LOD fades erosion width/amplitude to the crisp macro boundary.
    float erosion = clamp(m.edgeErosion * wm.erosion, 0.0, 1.0) *
                    clamp(lod.micro, 0.0, 1.0);
    float erW = thickness * (0.020 + 0.085 * erosion);
    float carve = 0.0;
    if (erosion > 0.001) {
        float fine = sdfNoise(vec3(warped * 7.3, tSeed + 9.0));
        carve = min(fine - 0.5, 0.0) * 2.0 * erW * erosion;
    }
    float edge = smoothstep(0.0, max(erW, 1e-3), -sdfW + carve);

    // Internal density structure: denser cores, softer periphery + medium
    // scale density variation. Controlled by internalDensityVariation.
    float coreFactor = mix(0.74, 1.08, interior);
    float variation = 1.0;
    if (m.internalVar > 0.001) {
        float medium = 1.0;
        float meso = clamp(lod.meso, 0.0, 1.0);
        if (meso > 0.01) {
            float varNoise = cloudFbmLod(
                vec3(warped * 1.9 + 7.3, tSeed + 2.0), 3,
                lod.pixelDomain * 1.9);
            medium = mix(1.0, mix(0.78, 1.22, varNoise), meso);
        }
        variation = mix(1.0, coreFactor * medium,
                        clamp(m.internalVar, 0.0, 1.0));
    }
    dens *= edge * variation * vp * wm.density * max(t.y, 0.0);
    return max(dens, 0.0);
}

float cloudSlabDensityFromSdf(vec3 pos, int tier, bool cheap, float sdfW) {
    return cloudSlabDensityFromSdfLod(pos, tier, cheap, sdfW, cloudFullLod());
}

float cloudSlabDensityLod(vec3 pos, int tier, bool cheap, CloudLod lod) {
    vec4 t;
    vec2 geom;
    bool enabled;
    cloudTierParams(tier, t, geom, enabled);
    if (!enabled) return 0.0;
    float thickness = max(geom.y, 1.0);
    float h01 = (pos.y - geom.x) / thickness;
    if (h01 <= 0.0 || h01 >= 1.0) return 0.0;
    return cloudSlabDensityFromSdfLod(pos, tier, cheap,
                                      cloudPuffSDFLod(pos, tier, lod), lod);
}

float cloudSlabDensity(vec3 pos, int tier, bool cheap) {
    vec4 t;
    vec2 geom;
    bool enabled;
    cloudTierParams(tier, t, geom, enabled);
    if (!enabled) return 0.0;
    float thickness = max(geom.y, 1.0);
    float h01 = (pos.y - geom.x) / thickness;
    if (h01 <= 0.0 || h01 >= 1.0) return 0.0;
    return cloudSlabDensityFromSdf(pos, tier, cheap,
                                   cloudPuffSDF(pos, tier));
}

// Shared density-to-extinction constant (1/m per unit density) used by the
// camera march, directional light march, lightning estimate and debug probes.
const float CLOUD_EXTINCTION = 0.012;

// Cheap density for the light march and multi-sample queries, plus the
// minimum conservative SDF skip distance for the current sample. If any tier
// contains the sample inside the cloud domain (SDF < 0) the skip distance is
// zeroed: cheap density may be zero due to coverage gaps while cloud still
// exists nearby, so skipping would be unsafe.
float cloudCheapDensityAndSdf(vec3 pos, CloudLod lod, out float skipDist) {
    skipDist = 1e5;
    if (sky.cloudsEnabled == 0u) return 0.0;
    float density = 0.0;
    float minPositive = 1e5;
    bool inDomain = false;
    for (int tier = 0; tier < 3; ++tier) {
        vec4 tt;
        vec2 geom;
        bool onTier;
        cloudTierParams(tier, tt, geom, onTier);
        if (!onTier) continue;
        float thick = max(geom.y, 1.0);
        if (pos.y <= geom.x || pos.y >= geom.x + thick) continue;
        float sdfW = cloudPuffSDFLod(pos, tier, lod);
        if (sdfW >= 0.0) {
            minPositive = min(minPositive, sdfW);
        } else {
            inDomain = true;
            density += cloudSlabDensityFromSdfLod(pos, tier, true, sdfW, lod);
        }
    }
    skipDist = inDomain ? 0.0 : minPositive;
    return density * max(sky.densityScale, 0.0);
}

float cloudDensityCheapAt(vec3 pos) {
    float skipDist;
    return cloudCheapDensityAndSdf(pos, cloudFullLod(), skipDist);
}

// Distance along `dir` to the next horizontal slab boundary of any enabled
// tier. Used to bound SDF skips in the light march so a jump cannot cross
// from one cloud layer into another.
float cloudNextSlabBoundary(vec3 pos, vec3 dir) {
    float best = 1e5;
    if (abs(dir.y) < 1e-5) return best;
    for (int tier = 0; tier < 3; ++tier) {
        vec4 tt;
        vec2 geom;
        bool onTier;
        cloudTierParams(tier, tt, geom, onTier);
        if (!onTier) continue;
        float thick = max(geom.y, 1.0);
        float t0 = (geom.x - pos.y) / dir.y;
        if (t0 > 1.0e-3) best = min(best, t0);
        float t1 = (geom.x + thick - pos.y) / dir.y;
        if (t1 > 1.0e-3) best = min(best, t1);
    }
    return best;
}

float cloudLightPathLength(vec3 pos, vec3 dir, vec2 geom) {
    float thick = max(geom.y, 1.0);
    float cap = thick * 4.0;
    if (abs(dir.y) < 1.0e-4) return min(cap, thick * 2.0);
    if (dir.y > 0.0) {
        return clamp((geom.x + thick - pos.y) / dir.y, thick * 0.15, cap);
    }
    return clamp((pos.y - geom.x) / (-dir.y), thick * 0.15, cap);
}

// Directional optical depth toward a light. Bounded by slab exit (capped at
// 4H), uses the existing lightSteps as the maximum number of density samples,
// early-outs at high optical depth and skips empty space with the conservative
// SDF limited by slab boundaries. The empty-space skip does not consume a
// density sample; a small iteration cap bounds worst-case skips.
float cloudLightOpticalDepth(vec3 p, vec3 dir, vec2 geom, int lsteps,
                             float attenuation, CloudLod lod) {
    float maxDist = cloudLightPathLength(p, dir, geom);
    int samples = int(clamp(lsteps, 1, 6));
    float baseStep = maxDist / float(samples);
    float tau = 0.0;
    float dist = 0.0;
    int used = 0;
    for (int iter = 0; iter < 16; ++iter) {
        if (dist >= maxDist - 1e-3 || used >= samples || tau > 36.0) break;
        float step = min(baseStep, maxDist - dist);
        vec3 lp = p + dir * (dist + step * 0.5);
        float skipDist;
        float dens = cloudCheapDensityAndSdf(lp, lod, skipDist);
        if (dens <= 1.0e-4 && skipDist > 0.0) {
            float boundary = cloudNextSlabBoundary(lp, dir);
            float jump = min(skipDist * 0.9, boundary);
            if (jump >= step * 0.5) {
                dist = min(dist + step * 0.5 + jump, maxDist);
                continue;
            }
        }
        tau += dens * step;
        dist += step;
        ++used;
    }
    return tau * CLOUD_EXTINCTION * max(attenuation, 0.0);
}

// Shared atmospheric transmittance/tint for cloud lighting when the sky shader
// has the Phase 9 atmosphere LUT compiled in (include order: AtmosphereLut
// before Clouds). Other consumers of Clouds.glsl (shadows/reflection helpers)
// never call raymarchClouds and evaluate the fallback identities.
vec3 cloudAtmosSunTransmittance(vec3 sunDir, float altitudeMeters) {
#ifdef ATMOSPHERE_LUT_GLSL
    // Phase 4 cloudAtmosphereAttenuation scales the shared LUT transmittance
    // (0 = unattenuated clouds, 1 = full atmospheric transport).
    float atten = clamp(sky.atmospherePlanet.w, 0.0, 1.0);
    return mix(vec3(1.0), atmosphereSunAttenuation(sunDir, altitudeMeters),
               atten);
#else
    return vec3(1.0);
#endif
}

vec3 cloudAtmosAmbientTint(vec3 sunDir, float altitudeMeters) {
#ifdef ATMOSPHERE_LUT_GLSL
    float atten = clamp(sky.atmospherePlanet.w, 0.0, 1.0);
    return mix(vec3(1.0), atmosphereAmbientTint(sunDir, altitudeMeters),
               atten);
#else
    return vec3(1.0);
#endif
}

// Henyey-Greenstein phase for the sun/Moon scattering lobe. The 0.25 factor
// normalises the isotropic case (g = 0) to 1/(4*pi).
float cloudPhaseHG(float cosTheta, float g) {
    float g2 = g * g;
    float denom = pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5);
    return (1.0 - g2) / max(denom, 1e-4) * 0.25;
}

// Profile-dependent scattering anisotropy scale (layered microphysics
// approximation): cirrus forward-scatters more, stratus/stratocumulus more
// isotropically; convective profiles stay near the authored value.
float cloudProfileAnisotropyScale(int profile) {
    if (profile == CLOUD_PROFILE_CIRRUS) return 1.15;
    if (profile == CLOUD_PROFILE_STRATUS) return 0.75;
    if (profile == CLOUD_PROFILE_STRATOCUMULUS) return 0.85;
    if (profile == CLOUD_PROFILE_CUMULONIMBUS) return 0.95;
    return 1.0;
}

// Slab ray intersection: parametric [t0,t1] of ray with horizontal slab.
bool cloudSlabIntersect(vec3 origin, vec3 dir, float base, float thickness,
                        out float t0, out float t1) {
    t0 = 0.0; t1 = -1.0;
    if (abs(dir.y) < 1e-5) return false;
    float tA = (base - origin.y) / dir.y;
    float tB = (base + thickness - origin.y) / dir.y;
    t0 = min(tA, tB);
    t1 = max(tA, tB);
    if (t1 < 0.0) return false;
    t0 = max(t0, 0.0);
    t1 = min(t1, 30000.0);
    return t1 > t0;
}

// Complete lighting components at one volumetric sample. Shared by the camera
// march and the Phase 2 lighting debug views so both always agree.
struct CloudLightSample {
    vec3 directSun;
    vec3 directMoon;
    vec3 multiScatter;
    vec3 ambientSky;
    vec3 silver;
    vec3 lightning;
    vec3 totalSource;
    float solarTau;
    float lunarTau;
    float solarTransmittance;
    float lunarTransmittance;
    float phaseSun;
    float phaseMoon;
};

// Evaluate direct sunlight, Moonlight, multiple-scattering diffusion, ambient
// sky, structural silver lining and localized lightning at one sample. All
// source terms are independent of the camera step size; extinction enters via
// directional optical depth and the caller's optical-depth integration.
CloudLightSample cloudEvaluateSampleLighting(
    vec3 p, vec3 viewDir, vec3 sunDir, vec3 moonDir,
    vec3 sunRadiance, vec3 moonRadiance, vec3 skyBackground,
    float dayFactor, bool moonActive, int lsteps, vec2 geom,
    float h01, float sdfW, float dens, float coreBand,
    float phaseSun, float phaseMs, float phaseMoon, float phaseMoonMs,
    float forwardRimBase, float moonForwardBase,
    vec3 horizonAmb, vec3 zenithAmb, vec3 ambientTint,
    vec3 lightningPos, bool lightningActive, vec3 lightningCol,
    float lightningFlash, CloudLod lod) {
    CloudLightSample ls;
    ls.directSun = vec3(0.0);
    ls.directMoon = vec3(0.0);
    ls.multiScatter = vec3(0.0);
    ls.ambientSky = vec3(0.0);
    ls.silver = vec3(0.0);
    ls.lightning = vec3(0.0);
    ls.totalSource = vec3(0.0);
    ls.phaseSun = phaseSun;
    ls.phaseMoon = phaseMoon;

    float attenuation = clamp(sky.cloudLightingA.z, 0.0, 2.5);
    float solarTau = 0.0;
    float lunarTau = 0.0;
    if (dayFactor > 0.001) {
        solarTau = cloudLightOpticalDepth(p, sunDir, geom, lsteps,
                                          attenuation, lod);
    }
    if (moonActive) {
        lunarTau = cloudLightOpticalDepth(p, moonDir, geom, lsteps,
                                          attenuation, lod);
    }
    ls.solarTau = solarTau;
    ls.lunarTau = lunarTau;
    float sunT = exp(-clamp(solarTau, 0.0, 40.0));
    float moonT = exp(-clamp(lunarTau, 0.0, 40.0));
    ls.solarTransmittance = sunT;
    ls.lunarTransmittance = moonT;

    float densityResp = clamp(sky.cloudLightingA.w, 0.0, 1.0);
    float rho = smoothstep(0.02, 0.85, max(dens, 0.0));
    float directDensity = mix(1.0, 1.0 - 0.30 * rho, densityResp);
    float msDensity = mix(1.0, 0.72 + 0.58 * rho, densityResp);
    float core = clamp(-sdfW / max(coreBand, 1.0), 0.0, 1.0);
    float thin = 1.0 - smoothstep(0.0, 1.0, core);
    float msControl = clamp(sky.cloudLightingA.y, 0.0, 1.0);
    float silverAmt = clamp(sky.silverLining, 0.0, 2.0);

    vec3 directSun = vec3(0.0);
    if (dayFactor > 0.001) {
        directSun = sunRadiance * phaseSun * 2.2 * sunT * directDensity;
        float tauS = clamp(solarTau, 0.0, 40.0);
        float msTrans = 0.65 * exp(-tauS * 0.35) * (1.0 - exp(-tauS * 0.8))
                      + 0.35 * exp(-tauS * 0.12) * (1.0 - exp(-tauS * 0.4));
        ls.multiScatter = sunRadiance *
            (msControl * msTrans * phaseMs * 2.2 * msDensity * 0.85);
        float silverLobe = forwardRimBase * silverAmt * thin *
                           (0.30 + 0.70 * sunT);
        ls.silver = sunRadiance * silverLobe;
        directSun += ls.silver;
    }
    ls.directSun = directSun;

    if (moonActive) {
        vec3 directMoon = moonRadiance * phaseMoon * 2.2 * moonT * directDensity;
        float tauM = clamp(lunarTau, 0.0, 40.0);
        float msTransM = 0.65 * exp(-tauM * 0.35) * (1.0 - exp(-tauM * 0.8))
                       + 0.35 * exp(-tauM * 0.12) * (1.0 - exp(-tauM * 0.4));
        directMoon += moonRadiance *
            (msControl * 0.5 * msTransM * phaseMoonMs * 2.2 * msDensity * 0.85);
        float silverM = moonForwardBase * silverAmt * 0.35 * thin *
                        (0.30 + 0.70 * moonT);
        directMoon += moonRadiance * silverM;
        ls.directMoon = directMoon;
    }

    // Height-dependent sky ambient: upper samples see more zenith sky, bases
    // see horizon; blended with sampled sky radiance and physical tint.
    vec3 ambLocal = mix(horizonAmb, zenithAmb,
                        smoothstep(0.0, 0.85, clamp(h01, 0.0, 1.0)));
    ambLocal = mix(ambLocal, skyBackground, 0.25 + 0.15 * dayFactor);
    ambLocal *= ambientTint;
    float ambientAmt = clamp(sky.cloudLightingB.x, 0.0, 2.0);
    float ambientBoost = 0.6 + 0.4 * clamp(sky.ambientBoost * 2.0, 0.0, 2.0);
    float ambientDensity = mix(1.0, 0.78 + 0.22 * thin, densityResp);
    ls.ambientSky = ambLocal * (ambientAmt * ambientBoost * ambientDensity);

    // Localized lightning: only evaluated during an active flash. Field is a
    // local source around the reconstructed strike position with density-based
    // transmission estimate and forward phase; accumulated with optical depth
    // so it reveals nearby interior structure rather than globally lifting.
    if (lightningActive) {
        vec3 lv = lightningPos - p;
        float ld = length(lv);
        vec3 ldir = lv / max(ld, 1.0e-4);
        float radius = max(geom.y * 2.0, 400.0);
        float q = ld / radius;
        float falloff = 1.0 / (1.0 + q * q);
        float sigmaLocal = max(dens, 0.0) * CLOUD_EXTINCTION * attenuation;
        float transEst = exp(-clamp(sigmaLocal * min(ld, geom.y * 2.0) * 0.5,
                                    0.0, 20.0));
        float phaseL = cloudPhaseHG(dot(ldir, viewDir), 0.30);
        float illum = clamp(sky.cloudLightingB.z, 0.0, 3.0);
        ls.lightning = lightningCol *
            (lightningFlash * illum * falloff * (0.4 + 0.6 * transEst) *
             (0.5 + phaseL * 2.0));
    }

    ls.totalSource = ls.directSun + ls.directMoon + ls.multiScatter
                   + ls.ambientSky + ls.lightning;
    return ls;
}

// Volumetric march through all enabled slabs.
// Returns vec4(rgb, transmittance). Energy-conserving front-to-back
// integration with a step-size-independent scattering source, bounded
// directional light marches, multiple-scattering diffusion, height-dependent
// sky ambient, structural silver lining, Moonlight and localized lightning.
vec4 raymarchClouds(vec3 camPos, vec3 viewDir, vec3 sunDir, vec3 sunColor,
                    vec3 skyBackground, float dayFactor, int maxSteps) {
    if (sky.cloudsEnabled == 0u) return vec4(vec3(0.0), 1.0);

    int steps = int(clamp(sky.raymarchSteps, 4.0, 24.0));
    if (maxSteps > 0) steps = min(steps, maxSteps);
    int lsteps = int(clamp(sky.lightSteps, 1.0, 6.0));

    float cosTheta = dot(viewDir, sunDir);
    const vec3 moonDir = normalize(sky.moonDirection);
    const vec3 moonColor = (sky.moonLightColor.w > 0.5)
        ? max(sky.moonLightColor.rgb, vec3(0.0)) : vec3(0.0);
    const bool moonActive = dot(moonColor, moonColor) > 1.0e-10;
    const float moonCos = dot(viewDir, moonDir);
    const float forwardRimBase = pow(max(cosTheta, 0.0), 6.0);
    const float moonForwardBase = pow(max(moonCos, 0.0), 6.0);

    const float lightningFlash = clamp(sky.lightningColorFlash.w, 0.0, 4.0);
    const vec3 lightningCol = max(sky.lightningColorFlash.rgb, vec3(0.0));
    const bool lightningActive =
        (sky.lightningParams.w > 0.5) && (lightningFlash > 0.001);
    vec3 lightningPos = camPos +
        normalize(sky.lightningDirectionDistance.xyz) *
        max(sky.lightningDirectionDistance.w, 1.0);

    // Ambient horizon/zenith colours: separate authored night dome from day
    // sky; per-sample height interpolation happens in the lighting helper.
    float nightAmt = clamp(sky.nightIntensity, 0.0, 1.0);
    vec3 horizonAmb = mix(sky.nightHorizonColor * nightAmt,
                          sky.horizonColor, dayFactor);
    vec3 zenithAmb = mix(sky.nightZenithColor * nightAmt,
                         sky.zenithColor, dayFactor);

    float lodPixelAngle = cloudLodPixelAngle(viewDir);
    vec3 accum = vec3(0.0);
    float transmittance = 1.0;

    for (int tier = 0; tier < 3; ++tier) {
        vec4 tt;
        vec2 geom;
        bool onTier;
        cloudTierParams(tier, tt, geom, onTier);
        if (!onTier) continue;
        float t0, t1;
        float thickness = max(geom.y, 1.0);
        if (!cloudSlabIntersect(camPos, viewDir, geom.x, thickness, t0, t1))
            continue;
        CloudMorphParams mt = cloudTierMorphology(tier);
        float gEff = clamp(sky.sunForwardG *
                           cloudProfileAnisotropyScale(mt.profile), -0.9, 0.9);
        float phaseSun = cloudPhaseHG(cosTheta, gEff);
        float phaseMs = cloudPhaseHG(cosTheta, clamp(gEff * 0.35, -0.9, 0.9));
        float phaseMoon = cloudPhaseHG(moonCos, gEff);
        float phaseMoonMs = cloudPhaseHG(moonCos, clamp(gEff * 0.35, -0.9, 0.9));
        float midAlt = geom.x + thickness * 0.5;
        vec3 sunAtten = cloudAtmosSunTransmittance(sunDir, midAlt);
        vec3 sunRadiance = sunColor * sunAtten *
            clamp(sky.cloudLightingA.x, 0.0, 3.0);
        vec3 moonRadiance = moonColor *
            clamp(sky.cloudLightingB.y, 0.0, 2.0);
        vec3 ambientTint = cloudAtmosAmbientTint(sunDir, midAlt);
        float scale = max(tt.z, 1e-7);
        float fs = clamp(mt.formationScale, 0.35, 2.0);
        float coreBand = cloudCoreBand(thickness, mt.verticalDevelopment,
                                       scale / fs);

        int tierSteps = (tier == 2) ? max(steps / 2, 2) : steps;
        float dtBig = (t1 - t0) / float(tierSteps);
        float dtSmall = dtBig * 0.3;
        float jitter = fract(sdfHash(vec3(gl_FragCoord.xy * 0.37, 1.7)));
        float t = t0 + dtBig * jitter;
        for (int i = 0; i < 24; ++i) {
            if (i >= tierSteps) break;
            if (transmittance < 0.02) break;
            if (t > t1) break;
            vec3 p = camPos + viewDir * t;
            CloudLod lod = cloudComputeLod(tier, t, lodPixelAngle, thickness);
            float sdfW = cloudPuffSDFLod(p, tier, lod);
            if (sdfW > 0.0) {
                float skip = min(sdfW * 0.9 + 1e-3, t1 - t);
                t += max(skip, 1e-3);
                continue;
            }
            float dt = clamp(-sdfW * 0.5 + dtSmall, dtSmall, dtBig);
            float dens = cloudSlabDensityFromSdfLod(p, tier, false, sdfW, lod)
                       * max(sky.densityScale, 0.0);
            if (dens > 0.003) {
                float h01 = (p.y - geom.x) / thickness;
                float tauStep = min(dens * dt * CLOUD_EXTINCTION, 40.0);
                CloudLightSample ls = cloudEvaluateSampleLighting(
                    p, viewDir, sunDir, moonDir, sunRadiance, moonRadiance,
                    skyBackground, dayFactor, moonActive, lsteps, geom,
                    h01, sdfW, dens, coreBand, phaseSun, phaseMs, phaseMoon,
                    phaseMoonMs, forwardRimBase, moonForwardBase,
                    horizonAmb, zenithAmb, ambientTint, lightningPos,
                    lightningActive, lightningCol, lightningFlash, lod);
                float stepT = exp(-tauStep);
                float a = (1.0 - stepT) * transmittance;
                accum += ls.totalSource * a;
                transmittance *= stepT;
            }
            t += dt;
        }
        if (transmittance < 0.02) break;
    }

    accum *= clamp(sky.exposure, 0.1, 3.0);
    accum *= max(sky.cloudTint, vec3(0.0));
    return vec4(accum, transmittance);
}

// SDF-backed coverage field for 2D projections (shadows, reflection approx).
float cloudShadowFieldEx(vec2 xz, int tier, float softness01, bool cheap) {
    vec4 t;
    vec2 geom;
    bool enabled;
    cloudTierParams(tier, t, geom, enabled);
    if (!enabled) return 0.0;
    float thickness = max(geom.y, 1.0);
    CloudMorphParams m = cloudTierMorphology(tier);
    CloudWeatherMod wm = cloudWeatherMods(xz, tier);
    float probeY = geom.x + cloudShadowProbeHeight(thickness, m.profile);
    vec3 probe = vec3(xz.x, probeY, xz.y);
    CloudLod shadowLod = cloudShadowLod();
    float sdfW = cloudPuffSDFLod(probe, tier, shadowLod);
    if (sdfW >= 0.0) return 0.0;
    vec2 sp = cloudTierDomain(xz, tier, t);
    float tSeed = float(tier) * 7.3;
    int octs = cheap ? 3 : ((tier == 0) ? 5 : 4);
    float base = sdfFbmOct(vec3(sp, tSeed), octs);
    float fs = clamp(m.formationScale, 0.35, 2.0);
    float scaleEff = max(t.z, 1e-7) / fs;
    float coreBand = cloudCoreBand(thickness, m.verticalDevelopment, scaleEff);
    float interior = smoothstep(0.0, 1.0, clamp(-sdfW / coreBand, 0.0, 1.0));
    float field = base * 0.55 + interior * 0.45;
    float effCoverage = clamp(t.x * wm.coverage, 0.0, 1.0);
    float lo = 1.0 - effCoverage * 0.92;
    float w = clamp(softness01, 0.0, 1.0) * 0.45;
    float cov = smoothstep(lo - w, lo + 0.35 + w, field);
    if (tier == 2) cov *= cov;
    float probeH01 = (probeY - geom.x) / thickness;
    cov *= cloudVerticalProfileForProfileG(probeH01, m.profile, wm.growth);
    cov *= wm.density;
    cov = clamp(cov, 0.0, 1.35);
    if (!cheap && sky.detailStrength > 0.001) {
        float d = sdfFbmOct(vec3(sp * 3.7 + 13.1, tSeed + 5.0), 3);
        cov = mix(cov, cov * (0.55 + 0.9 * d),
                  clamp(sky.detailStrength, 0.0, 1.0));
    }
    return max(cov, 0.0);
}

float cloudShadowField(vec2 xz, int tier) {
    return cloudShadowFieldEx(xz, tier, 0.0, false);
}

// Cloud sun transmittance (single source of truth for shadows). Phase 6:
// optical-depth accumulation from the SDF/coverage shadow field, density,
// slab thickness (denser/deeper cloud columns shadow more), sun-slant path
// factor, altitude/thickness-dependent penumbra and a minimum transmittance
// floor preventing black terrain under overlapping storm layers.
float cloudShadowTierContribution(vec3 worldPos, vec3 sunDirTo, float invY,
                                  int tier, float baseHeight, float thickness,
                                  float density, float weight, bool cheap) {
    float h = baseHeight - worldPos.y;
    if (h <= 0.0) return 0.0;
    vec2 hitXZ = worldPos.xz + sunDirTo.xz * h * invY;
    // Geometric penumbra grows with cloud altitude above the receiver and
    // with slab thickness; authored softness remains the base width.
    float softMeters = max(sky.cloudShadowSoftness, 0.0) +
                       h * 0.012 + max(thickness, 1.0) * 0.08;
    float soft01 = clamp(softMeters / 500.0, 0.0, 1.0);
    float field = cloudShadowFieldEx(hitXZ, tier, soft01, cheap);
    float thickW = 0.7 + 0.3 * clamp(thickness / 600.0, 0.4, 2.0);
    return field * max(density, 0.0) * weight * thickW;
}

float cloudSunTransmittanceEx(vec3 worldPos, vec3 sunDirTo, bool cheap) {
    if (sky.cloudsEnabled == 0u) return 1.0;
    if (sky.shadowStrength <= 0.001) return 1.0;
    if (sunDirTo.y < 0.02) return 1.0;
    const float invY = 1.0 / max(sunDirTo.y, 1e-4);
    const float sunY = max(sunDirTo.y, 0.15);
    const float slant = 1.0 + 0.35 * (clamp(1.0 / sunY, 1.0, 6.667) - 1.0);
    const float tauScale = max(sky.cloudShadowParams.x, 0.0) * 1.6;
    const float floorT = clamp(sky.cloudShadowParams.y, 0.0, 0.5);
    float shadow = 0.0;

    if (sky.lowEnabled != 0u) {
        shadow += cloudShadowTierContribution(
            worldPos, sunDirTo, invY, 0, sky.lowBaseHeight, sky.lowThickness,
            sky.lowDensity, 0.55, cheap);
    }
    const bool includeMidHigh = (!cheap) || (sky.atmosphereQuality >= 1u);
    if (includeMidHigh) {
        if (sky.midEnabled != 0u) {
            shadow += cloudShadowTierContribution(
                worldPos, sunDirTo, invY, 1, sky.midBaseHeight, sky.midThickness,
                sky.midDensity, 0.40, cheap);
        }
        if (sky.highEnabled != 0u) {
            shadow += cloudShadowTierContribution(
                worldPos, sunDirTo, invY, 2, sky.highBaseHeight, sky.highThickness,
                sky.highDensity, 0.18, cheap);
        }
    }
    float tau = max(shadow, 0.0) * slant * tauScale *
                max(sky.densityScale, 0.0) *
                clamp(sky.shadowStrength, 0.0, 1.0);
    float trans = exp(-clamp(tau, 0.0, 40.0));
    return max(trans, floorT);
}

float cloudSunTransmittance(vec3 worldPos, vec3 sunDirTo) {
    return cloudSunTransmittanceEx(worldPos, sunDirTo, false);
}

float cloudLightTransmittance(vec3 worldPos, vec3 dirToLight) {
    return cloudSunTransmittanceEx(worldPos, dirToLight, false);
}

float cloudSunTransmittanceLite(vec3 worldPos, vec3 sunDirTo) {
    return cloudSunTransmittanceEx(worldPos, sunDirTo, true);
}

#ifndef CLOUDS_NO_SCENE_UBO
float cloudShadowAt(vec3 worldPos) {
    if (sky.cloudsEnabled == 0u) return 0.0;
    if (sky.shadowStrength <= 0.001) return 0.0;
    vec3 sunDirTo = -normalize(ubo.lightDirection);
    if (sunDirTo.y < 0.03) return 0.0;
    return 1.0 - cloudSunTransmittance(worldPos, sunDirTo);
}
#endif // CLOUDS_NO_SCENE_UBO

vec3 cloudApproxForReflection(vec3 reflDir, vec3 sunDir, float dayFactor) {
    if (sky.cloudsEnabled == 0u || reflDir.y < 0.02) return vec3(0.0);
    const bool moonActive = sky.moonLightColor.w > 0.5 &&
                            dot(sky.moonLightColor.rgb, sky.moonLightColor.rgb) > 1.0e-10;
    if (dayFactor <= 0.01 && !moonActive) return vec3(0.0);
    float cov = 0.0;
    float wsum = 0.0;
    if (sky.lowEnabled != 0u) { cov += cloudShadowField(reflDir.xz / max(reflDir.y, 0.05) * 2000.0, 0) * 0.5; wsum += 0.5; }
    if (sky.midEnabled != 0u) { cov += cloudShadowField(reflDir.xz / max(reflDir.y, 0.05) * 4500.0, 1) * 0.35; wsum += 0.35; }
    if (sky.highEnabled != 0u) { cov += cloudShadowField(reflDir.xz / max(reflDir.y, 0.05) * 9000.0, 2) * 0.25; wsum += 0.25; }
    if (wsum <= 0.0) return vec3(0.0);
    cov /= wsum;
    vec3 result = vec3(0.0);
    if (dayFactor > 0.01) {
        float sunAmt = max(dot(reflDir, sunDir), 0.0);
        vec3 cloudCol = mix(vec3(0.75, 0.78, 0.82), vec3(1.05, 1.0, 0.95),
                            pow(sunAmt, 3.0) * dayFactor);
        cloudCol *= max(sky.cloudTint, vec3(0.0));
        result += cloudCol * cov * smoothstep(0.02, 0.25, reflDir.y) * dayFactor
                * clamp(sky.exposure, 0.1, 3.0);
    }
    if (moonActive) {
        float moonAmt = max(dot(reflDir, normalize(sky.moonDirection)), 0.0);
        vec3 moonCloud = max(sky.moonLightColor.rgb, vec3(0.0)) *
                         (0.55 + 0.45 * pow(moonAmt, 2.0)) *
                         max(sky.cloudTint, vec3(0.0));
        result += moonCloud * cov * smoothstep(0.02, 0.25, reflDir.y) * 1.6 *
                  clamp(sky.exposure, 0.1, 3.0);
    }
    return result;
}

// ---- Development debug views ----
// mode: 1 = SDF sign, 2 = base density, 3 = coverage, 4 = domain warp,
//       5 = erosion, 6 = final density, 7 = lighting transmittance,
//       8 = cloud shadows, 9 = ray-march steps, 10 = empty-space skipping,
//       11 = morphology components (R base, G lobes/protrusions, B anvil),
//       12 = morphology profile identity, 13 = continuous SDF distance,
//       14 = core/shell density structure, 15 = SDF/density consistency,
//       16 = direct light optical depth, 17 = direct sunlight,
//       18 = multiple-scattering fill, 19 = ambient sky, 20 = phase terms,
//       21 = structural silver lining, 22 = Moonlight/lightning,
//       23 = combined sample light source,
//       24 = LOD factors (R meso, G micro, B fine),
//       25 = projected formation pixels heat,
//       26 = LOD transition bands (white = mid transition),
//       27 = hierarchy components weighted by LOD,
//       28 = cloud shadow optical depth at probe ground projection,
//       29 = local spatial precipitation factor heat.
vec3 cloudDebugView(vec3 camPos, vec3 viewDir, vec3 sunDir, int mode) {
    if (sky.cloudsEnabled == 0u) return vec3(0.0);
    int tier = -1;
    float t0 = 0.0, t1 = -1.0;
    vec4 tt;
    vec2 geom;
    for (int k = 0; k < 3; ++k) {
        vec4 ltt;
        vec2 lgeom;
        bool onTier;
        cloudTierParams(k, ltt, lgeom, onTier);
        if (!onTier) continue;
        float a0, a1;
        if (cloudSlabIntersect(camPos, viewDir, lgeom.x, max(lgeom.y, 1.0), a0, a1)) {
            tier = k;
            t0 = a0;
            t1 = a1;
            tt = ltt;
            geom = lgeom;
            break;
        }
    }
    if (tier < 0) return vec3(0.0);
    float thickness = max(geom.y, 1.0);
    vec3 mid = camPos + viewDir * (0.5 * (t0 + t1));
    mid.y = clamp(mid.y, geom.x + thickness * 0.02, geom.x + thickness * 0.98);
    float h01 = (mid.y - geom.x) / thickness;
    CloudMorphParams m = cloudTierMorphology(tier);
    vec3 comp;
    CloudLod fullLod = cloudFullLod();
    CloudLod probeLod = cloudComputeLod(tier, length(mid - camPos),
                                        cloudLodPixelAngle(viewDir), thickness);
    bool lodMode = (mode >= 24 && mode <= 27);
    float sdfW = cloudPuffSDFCore(mid, tier, mode == 11 || mode == 27, comp,
                                  lodMode ? probeLod : fullLod);
    float scale = max(tt.z, 1e-7);
    float fs = clamp(m.formationScale, 0.35, 2.0);
    float scaleEff = scale / fs;
    vec2 sp = cloudTierDomain(mid.xz, tier, tt);
    float tSeed = float(tier) * 7.3;
    float coreBand = cloudCoreBand(thickness, m.verticalDevelopment, scaleEff);
    float core = clamp(-sdfW / coreBand, 0.0, 1.0);
    float interior = smoothstep(0.0, 1.0, core);
    float base = sdfFbmOct(vec3(sp, tSeed), (tier == 0) ? 5 : 4);

    if (mode == 1) {
        float band = thickness * 0.05;
        if (abs(sdfW) < band) return vec3(1.0);
        if (sdfW < 0.0) return mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 0.0, 0.15), clamp(-sdfW / (band * 8.0), 0.0, 1.0));
        return mix(vec3(1.0, 0.0, 0.0), vec3(0.15, 0.0, 0.0), clamp(sdfW / (band * 8.0), 0.0, 1.0));
    }
    if (mode == 2) return vec3(base);
    float support = smoothstep(0.0, 0.35, core);
    float cov = cloudShapeCoverage(base * 0.55 + max(interior, support) * 0.45,
                                   clamp(tt.x, 0.0, 1.0));
    if (tier == 2) cov *= cov;
    if (mode == 3) return vec3(cov);
    vec2 warp = cloudWarpOffset(sp, tier);
    if (mode == 4) return vec3(clamp(length(warp) * 2.0, 0.0, 1.0));
    float erosion = clamp(m.edgeErosion, 0.0, 1.0);
    float erW = thickness * (0.020 + 0.085 * erosion);
    float fine = sdfNoise(vec3(sp * 7.3, tSeed + 9.0));
    float carve = min(fine - 0.5, 0.0) * 2.0 * erW * erosion;
    float edge = smoothstep(0.0, max(erW, 1e-3), -sdfW + carve);
    if (mode == 5) return vec3(edge);
    if (mode == 6) {
        float dens = cloudSlabDensityFromSdf(mid, tier, false, sdfW);
        return vec3(clamp(dens * max(sky.densityScale, 0.0), 0.0, 1.0));
    }
    if (mode == 7) {
        int lsteps = int(clamp(sky.lightSteps, 1.0, 6.0));
        float attenuation = clamp(sky.cloudLightingA.z, 0.0, 2.5);
        float tau = cloudLightOpticalDepth(mid, sunDir, geom, lsteps,
                                           attenuation, fullLod);
        return vec3(exp(-clamp(tau, 0.0, 40.0)));
    }
    if (mode == 8) {
#ifndef CLOUDS_NO_SCENE_UBO
        return vec3(cloudShadowAt(mid));
#else
        return vec3(0.0);
#endif
    }
    if (mode == 11) {
        // Component ownership: exponent weights from conservative distances.
        float band = thickness * 0.10;
        vec3 w = exp(-clamp((comp - min(comp.x, min(comp.y, comp.z))) / max(band, 1.0), 0.0, 20.0));
        float ws = max(w.x + w.y + w.z, 1e-5);
        w /= ws;
        float shade = (sdfW < 0.0) ? 1.0 : 0.30;
        return vec3(w.x, w.y, w.z) * shade;
    }
    if (mode == 12) {
        vec3 profCol = vec3(1.0, 0.85, 0.40);
        if (m.profile == CLOUD_PROFILE_TOWERING_CUMULUS) profCol = vec3(1.0, 0.45, 0.10);
        else if (m.profile == CLOUD_PROFILE_CUMULONIMBUS) profCol = vec3(0.75, 0.15, 0.85);
        else if (m.profile == CLOUD_PROFILE_STRATOCUMULUS) profCol = vec3(0.30, 0.80, 1.0);
        else if (m.profile == CLOUD_PROFILE_STRATUS) profCol = vec3(0.50, 0.60, 0.70);
        else if (m.profile == CLOUD_PROFILE_CIRRUS) profCol = vec3(0.85, 0.95, 1.0);
        return profCol * (0.20 + 0.80 * cov);
    }
    if (mode == 13) {
        float n = clamp(sdfW / max(thickness * 0.5, 1.0), -1.0, 1.0);
        vec3 col = (n < 0.0)
            ? mix(vec3(0.55, 0.75, 1.0), vec3(0.0, 0.05, 0.25), clamp(-n, 0.0, 1.0))
            : mix(vec3(1.0, 0.85, 0.65), vec3(0.45, 0.05, 0.0), clamp(n, 0.0, 1.0));
        float contour = smoothstep(0.06, 0.0, abs(fract(abs(sdfW) / max(thickness * 0.1, 1.0)) - 0.5));
        return mix(col, vec3(1.0), contour * 0.6);
    }
    if (mode == 14) {
        float coreFactor = mix(0.74, 1.08, interior);
        float var = 0.5;
        if (m.internalVar > 0.001) {
            vec2 warped = sp + warp + cloudWindShear(mid, scale, tt.w);
            var = sdfFbmOct(vec3(warped * 1.9 + 7.3, tSeed + 2.0), 3);
        }
        return vec3(edge, smoothstep(0.0, 1.0, core), clamp(coreFactor * mix(0.78, 1.22, var), 0.0, 1.0));
    }
    if (mode == 15) {
        float fullDens = cloudSlabDensityFromSdf(mid, tier, false, sdfW);
        float cheapDens = cloudSlabDensityFromSdf(mid, tier, true, sdfW);
        bool violation = sdfW >= 0.0 && (fullDens > 1.0e-4 || cheapDens > 1.0e-4);
        if (violation) return vec3(1.0, 0.0, 0.0);
        if (fullDens > 1.0e-4) return vec3(0.0, clamp(fullDens, 0.0, 1.0), clamp(cheapDens, 0.0, 1.0));
        return vec3(0.0, 0.0, 0.0);
    }
    if (mode >= 24 && mode <= 27) {
        if (mode == 24) {
            return vec3(probeLod.meso, probeLod.micro, probeLod.fine);
        }
        if (mode == 25) {
            float h = clamp(probeLod.featurePixels / 64.0, 0.0, 1.0);
            return mix(vec3(0.05, 0.10, 0.40), vec3(1.0, 0.30, 0.05), h);
        }
        if (mode == 26) {
            return vec3(1.0 - abs(probeLod.meso * 2.0 - 1.0),
                        1.0 - abs(probeLod.micro * 2.0 - 1.0),
                        1.0 - abs(probeLod.fine * 2.0 - 1.0));
        }
        float band = thickness * 0.10;
        vec3 w = exp(-clamp((comp - min(comp.x, min(comp.y, comp.z))) /
                            max(band, 1.0), 0.0, 20.0));
        float ws = max(w.x + w.y + w.z, 1e-5);
        w /= ws;
        float shade = (sdfW < 0.0) ? 1.0 : 0.30;
        return vec3(w.x, w.y * mix(0.35, 1.0, probeLod.meso),
                    w.z * mix(0.35, 1.0, probeLod.micro)) * shade;
    }

    // Phase 2 lighting diagnostics: evaluate the same CloudLightSample helper
    // as the main march at the probe point (neutral debug sun colour; actual
    // sky/moon/lightning colours where available).
    if (mode >= 16 && mode <= 23) {
        float dens = cloudSlabDensityFromSdf(mid, tier, false, sdfW)
                   * max(sky.densityScale, 0.0);
        int lsteps = int(clamp(sky.lightSteps, 1.0, 6.0));
        float cosT = dot(viewDir, sunDir);
        vec3 moonDirD = normalize(sky.moonDirection);
        vec3 moonColD = (sky.moonLightColor.w > 0.5)
            ? max(sky.moonLightColor.rgb, vec3(0.0)) : vec3(0.0);
        bool moonAct = dot(moonColD, moonColD) > 1.0e-10;
        float dayF = smoothstep(-0.05, 0.15, sunDir.y);
        float gEff = clamp(sky.sunForwardG *
                           cloudProfileAnisotropyScale(m.profile), -0.9, 0.9);
        float phaseSunD = cloudPhaseHG(cosT, gEff);
        float phaseMsD = cloudPhaseHG(cosT, clamp(gEff * 0.35, -0.9, 0.9));
        float moonCosD = dot(viewDir, moonDirD);
        float phaseMoonD = cloudPhaseHG(moonCosD, gEff);
        float phaseMoonMsD = cloudPhaseHG(moonCosD,
                                          clamp(gEff * 0.35, -0.9, 0.9));
        float midAlt = geom.x + thickness * 0.5;
        vec3 sunRadD = vec3(1.0) *
            cloudAtmosSunTransmittance(sunDir, midAlt) *
            clamp(sky.cloudLightingA.x, 0.0, 3.0);
        vec3 moonRadD = moonColD * clamp(sky.cloudLightingB.y, 0.0, 2.0);
        vec3 skyBgD = mix(sky.horizonColor, sky.zenithColor, 0.5);
        float nAmt = clamp(sky.nightIntensity, 0.0, 1.0);
        vec3 hAmb = mix(sky.nightHorizonColor * nAmt, sky.horizonColor, dayF);
        vec3 zAmb = mix(sky.nightZenithColor * nAmt, sky.zenithColor, dayF);
        vec3 ambTintD = cloudAtmosAmbientTint(sunDir, midAlt);
        bool lightActD = (sky.lightningParams.w > 0.5) &&
                         (sky.lightningColorFlash.w > 0.001);
        vec3 lightPosD = camPos +
            normalize(sky.lightningDirectionDistance.xyz) *
            max(sky.lightningDirectionDistance.w, 1.0);
        CloudLightSample ls = cloudEvaluateSampleLighting(
            mid, viewDir, sunDir, moonDirD, sunRadD, moonRadD, skyBgD,
            dayF, moonAct, lsteps, geom, h01, sdfW, dens, coreBand,
            phaseSunD, phaseMsD, phaseMoonD, phaseMoonMsD,
            pow(max(cosT, 0.0), 6.0), pow(max(moonCosD, 0.0), 6.0),
            hAmb, zAmb, ambTintD, lightPosD, lightActD,
            max(sky.lightningColorFlash.rgb, vec3(0.0)),
            clamp(sky.lightningColorFlash.w, 0.0, 4.0), fullLod);
        if (mode == 16) {
            return vec3(1.0 - exp(-ls.solarTau * 0.2),
                        1.0 - exp(-ls.lunarTau * 0.2), 0.0);
        }
        if (mode == 17) return 1.0 - exp(-max(ls.directSun, vec3(0.0)));
        if (mode == 18) return 1.0 - exp(-max(ls.multiScatter, vec3(0.0)));
        if (mode == 19) return 1.0 - exp(-max(ls.ambientSky, vec3(0.0)));
        if (mode == 20) {
            return vec3(clamp(phaseSunD * 2.2 / 4.0, 0.0, 1.0),
                        clamp(phaseMsD * 2.2 / 4.0, 0.0, 1.0),
                        clamp(phaseMoonD * 2.2 / 4.0, 0.0, 1.0));
        }
        if (mode == 21) return 1.0 - exp(-max(ls.silver, vec3(0.0)));
        if (mode == 22) {
            float lm = dot(ls.directMoon, vec3(0.333333));
            float ll = dot(ls.lightning, vec3(0.333333));
            return vec3(1.0 - exp(-lm), 1.0 - exp(-ll),
                        1.0 - exp(-(lm + ll)));
        }
        return 1.0 - exp(-max(ls.totalSource, vec3(0.0)));
    }

    if (mode == 28) {
        vec3 groundPos = vec3(mid.x - 0.0, 0.0, mid.z);
        float tShadow = cloudSunTransmittanceEx(groundPos, normalize(sunDir), false);
        float tau = -log(clamp(tShadow, 1.0e-4, 1.0));
        return vec3(1.0 - exp(-tau * 0.5));
    }
    if (mode == 29) {
        CloudWeatherMod wmP = cloudWeatherMods(mid.xz, 0);
        float p = clamp(wmP.precip, 0.0, 1.6);
        return mix(vec3(0.03, 0.08, 0.25), vec3(0.25, 0.85, 1.0), p / 1.6) +
               vec3(0.0, 0.0, 1.0) * (p > 1.0 ? 0.2 : 0.0);
    }
    // Modes 9/10: bounded mini-march over the first tier, counting density
    // evaluations (heat) vs distance advanced by conservative SDF skips.
    {
        int tierSteps = (tier == 2) ? 8 : 16;
        float dtBig = (t1 - t0) / float(tierSteps);
        float dtSmall = dtBig * 0.3;
        float t = t0;
        int evals = 0;
        float skipped = 0.0;
        float span = max(t1 - t0, 1e-3);
        for (int i = 0; i < 24; ++i) {
            if (i >= tierSteps || t > t1) break;
            vec3 p = camPos + viewDir * t;
            float sd = cloudPuffSDF(p, tier);
            if (sd > 0.0) {
                float jump = min(sd * 0.9 + 1e-3, t1 - t);
                jump = max(jump, 1e-3);
                skipped += jump;
                t += jump;
                continue;
            }
            evals++;
            t += dtSmall;
        }
        if (mode == 9) {
            float h = clamp(float(evals) / float(tierSteps), 0.0, 1.0);
            return mix(vec3(0.0), vec3(1.0, 0.25, 0.0), h);
        }
        float f = clamp(skipped / span, 0.0, 1.0);
        return vec3(0.0, f, f * 0.6);
    }
}

#endif // CLOUDS_GLSL
