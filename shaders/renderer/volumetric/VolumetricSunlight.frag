#version 460

// ── Volumetric sunlight / crepuscular rays (shadow-aware post pass) ────────
//
// Full-screen fragment pass recorded after the solid colour+depth pass, while
// the solid target is already in SHADER_READ_ONLY_OPTIMAL and before the solid
// timeline signals. It integrates the atmosphere medium from the camera to the
// opaque scene depth (or the configured maximum distance on sky rays) with:
//   * Beer-Lambert extinction (chromatic Rayleigh/Mie + height/homogeneous/
//     local fog density),
//   * dual-lobe Henyey-Greenstein Mie phase + Rayleigh phase,
//   * scene SDF shadow visibility through the shared RaymarchShadow library
//     and dynamic-SDF analytic occluders,
//   * cloud shadow transmittance from the shared Clouds.glsl field,
//   * general illumination plus an independently configurable crepuscular
//     forward lobe with visibility contrast,
//   * per-frame step jitter and temporal accumulation with reprojection and
//     depth-based disocclusion rejection,
//   * optional debug visualisations selected by the uniforms.
//
// Descriptor sets:
//   set 0: scene layout (UniformObject binding 0, SkyUniform binding 6,
//          materials/textures/wind field for the shared include libraries)
//   set 1: empty placeholder layout, left unbound (no shader reads set 1)
//   set 2: octree node/root/compressed/dynamic-SDF tables
//   set 3: binding 0 scene depth sampler, binding 1 previous colour history,
//          binding 2 previous history depth, binding 3/4 visibility dummy
//          storage buffers, binding 5 VolumetricSunlightUniform
//
// Outputs:
//   location 0 RGBA16F: rgb linear in-scattered radiance, a luminance
//                       transmittance (debug views write their colour here)
//   location 1 R32F:    current linear ray limit (positive opaque distance,
//                       negative sentinel for sky) for next-frame rejection

#define OCTREE_NO_DIFFUSE_GI 1
#define SURFACE_MAPPING_DISABLED 1
#define OCTREE_PROCEDURAL_GEOMETRY_ONLY 1
#define OCTREE_NO_HIT_STACK 1
#define OCTREE_NO_TRANSPORT_DEBUG 1

#include "../../includes/octree/RaymarchPrelude.glsl"
#include "../../includes/octree/RaymarchField.glsl"
#include "../../includes/octree/RaymarchRootSchedule.glsl"
#include "../../includes/octree/RaymarchShadow.glsl"

#include "../../includes/weather/Atmosphere.glsl"
#include "../../includes/weather/Clouds.glsl"
#include "../../ubo/VolumetricSunlightUniform.glsl"

layout(set = 3, binding = 0) uniform sampler2D sceneDepthTex;
layout(set = 3, binding = 1) uniform sampler2D historyColorTex;
layout(set = 3, binding = 2) uniform sampler2D historyDepthTex;
layout(set = 3, binding = 3) readonly buffer VolumetricVisibilityDummy {
    uvec2 vmVisibilityDummy[];
};
layout(set = 3, binding = 4) readonly buffer VolumetricStatsDummy {
    uint vmStatsDummy[];
};
layout(std140, set = 3, binding = 5) uniform VolumetricBlock {
    VolumetricSunlightUniform v;
};

layout(location = 0) out vec4 outVolumetric;
layout(location = 1) out float outDepth;

const float VM_PI = 3.14159265358979323846;
const vec3 VM_LUMA = vec3(0.2126, 0.7152, 0.0722);
const float VM_EPS = 1.0e-7;

// Per-pixel/frame low-cost hash for step jitter and temporal offsets.
float vmHash12(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.x + p3.y) * p3.z);
}

float vmLuma(vec3 c) {
    return dot(max(c, vec3(0.0)), VM_LUMA);
}

bool vmIsFinite(vec3 c) {
    return !(any(isnan(c)) || any(isinf(c)));
}

// Normalised physical phase functions (integrate to 1 over the sphere).
float vmRayleighPhase(float mu) {
    return (3.0 / (16.0 * VM_PI)) * (1.0 + mu * mu);
}

float vmMieHG(float mu, float g) {
    float gg = clamp(g, -0.95, 0.95);
    float g2 = gg * gg;
    float denom = pow(max(1.0 + g2 - 2.0 * gg * mu, 1.0e-4), 1.5);
    return (1.0 - g2) / max(denom, 1.0e-4) * (1.0 / (4.0 * VM_PI));
}

float vmDualLobeMie(float mu, float g, float forwardWeight,
                    float backwardWeight) {
    float wf = max(forwardWeight, 0.0);
    float wb = max(backwardWeight, 0.0);
    float wsum = max(wf + wb, 1.0e-6);
    return (wf * vmMieHG(mu, g) + wb * vmMieHG(-mu, g)) / wsum;
}

// Scalar height/homogeneous/local extinction (1/m).
float vmFogDensity(vec3 p, float viewT) {
    float scaleH = max(v.medium0.z, 1.0);
    float falloff = 1.0 / scaleH;
    float height = max(v.medium0.x, 0.0) *
        exp(clamp(-falloff * (p.y - v.medium0.w), -60.0, 60.0));
    float homogeneous = max(v.medium0.y, 0.0);
    float local = max(v.medium1.x, 0.0) *
        exp(-clamp(viewT / max(v.medium1.y, 1.0), 0.0, 60.0));
    return max(height + homogeneous + local, 0.0);
}

// Simplified sky-dome radiance from the shared SkyUniform (matches the
// baseline gradient/night/warmth response; clouds/sun disc are rendered by the
// sky pass and are not needed for the multiple-scattering ambient estimate).
vec3 vmSkyRadiance(vec3 dir, vec3 sunDir) {
    float sunElev = clamp(sunDir.y, -1.0, 1.0);
    float warmth = clamp(sky.warmth, 0.0, 1.0);
    float sunFactor = pow(clamp((1.0 - sunElev) * 0.75, 0.0, 1.0), 1.5);
    vec3 warmTint = vec3(1.0, 0.45, 0.2);
    vec3 horizon = mix(sky.horizonColor, warmTint, sunFactor * warmth);
    vec3 zenith = mix(sky.zenithColor, warmTint * 0.6,
                      smoothstep(0.0, 0.4, sunFactor) * 0.35 * warmth);
    float exponent = max(sky.exponent, 0.01) * mix(1.0, 1.6, pow(sunFactor, 0.8));
    float t = clamp(dir.y * 0.5 + 0.5, 0.0, 1.0);
    float tt = pow(t, exponent);
    vec3 dayColor = mix(horizon, zenith, tt);
    float dayF = smoothstep(-0.2, 0.2, sunElev);
    vec3 nightColor = mix(sky.nightHorizonColor, sky.nightZenithColor, tt) *
                      clamp(sky.nightIntensity, 0.0, 1.0);
    return mix(nightColor, dayColor, dayF);
}

// Shadow visibility at an air sample: 1 = lit, 0 = occluded. Reuses the exact
// shared SDF shadow march (rmShadowMarchRoot) with an explicit volume-sample
// LOD cell/budget and the analytic dynamic-SDF occluder test. Visibility-map
// stats/rejection are not used here.
float vmShadowVisibility(vec3 p, vec3 sunDir, float rangeLimit,
                         float softness, int stepBudget, float fixedCell,
                         float viewT) {
    if (v.shadowParams.x < 0.5 || ubo.shadowsEnabled == 0u) return 1.0;
    if (!(rangeLimit > 0.0)) return 1.0;

    // Automatic distance-scaled cell snapped down to an octree power-of-two
    // cell size so the shadow march's inherited-LOD contract matches stored
    // cells (an intermediate value such as 0.42 m breaks the fixed-LOD field
    // lookup on 0.25/0.5 m leaves).
    float autoCell = clamp(0.35 + 0.015 * max(viewT, 0.0), 0.35, 16.0);
    float lodCell = fixedCell > 0.0 ? fixedCell : exp2(floor(log2(autoCell)));
    lodCell = max(lodCell, 1.0e-4);
    rmInheritedLodSize = lodCell;
    rmShadowFieldPass = true;
    rmShadowDebugMissingLod = 0;
    rmShadowDebugLodMismatch = 0;
    rmDebugShadowSteps = 0;
    fragDisplacementBound = 0.0;
    fragShadowBias = 0.0;

    float eps = max(lodCell * 2.0e-3, 1.0e-4);
    float disp = max(ubo.displacementMaxBound, 0.0);
    float bias = max(eps * 4.0, max(disp * 0.05, lodCell * 0.05));
    vec3 ro = p + sunDir * bias;
    vec3 rd = sunDir;
    vec3 invRd = vec3(rmInvComp(rd.x), rmInvComp(rd.y), rmInvComp(rd.z));

    float maxT = rangeLimit;
    if (!(maxT > 0.0)) maxT = max(ubo.farPlane, 1.0);
    const bool shadowExact = (pc.flags & RM_FLAG_SHADOW_EXACT) != 0u;

    RmRootInterval iv[RM_MAX_ROOTS];
    int ivCount = 0;
    float rayEnd = 0.0;
    const uint sortedRoots = min(pc.rootCount, uint(RM_MAX_ROOTS));
    for (uint i = 0u; i < sortedRoots; ++i) {
        if (rmRoots[i].kind != 0u || !rmRootVisible(i)) continue;
        vec3 testMin, testMax;
        if (shadowExact) rmShadowRootTestBox(i, testMin, testMax);
        else rmRootTestBox(i, testMin, testMax);
        float t0, t1;
        if (!rmRayBoxInv(testMin, testMax - testMin, ro, invRd, t0, t1))
            continue;
        if (t1 <= 0.0 || t0 >= maxT) continue;
        rayEnd = max(rayEnd, min(t1, maxT));
        rmInsertRootInterval(iv, ivCount, i, t0, t1);
    }
    float rayLimit = (pc.rootCount > sortedRoots) ? maxT : min(rayEnd, maxT);
    int budget = clamp(stepBudget, 1, RM_SHADOW_STEPS);
    budget = min(budget, max(RM_SHADOW_MIN_STEPS,
        int(ceil(rayLimit / max(lodCell, eps))) + RM_SHADOW_DESCENT_MARGIN));

    float visibility = 1.0;
    const int shadowCount = ivCount + int(pc.rootCount - sortedRoots);
    for (int k = 0; k < shadowCount; ++k) {
        uint root;
        float t0, t1;
        if (k < ivCount) {
            root = iv[k].root;
            t0 = iv[k].t0;
            t1 = iv[k].t1;
            if (t0 >= rayLimit) continue;
        } else {
            root = uint(k - ivCount) + sortedRoots;
            if (rmRoots[root].kind != 0u || !rmRootVisible(root)) continue;
            vec3 testMin, testMax;
            if (shadowExact) rmShadowRootTestBox(root, testMin, testMax);
            else rmRootTestBox(root, testMin, testMax);
            if (!rmRayBoxInv(testMin, testMax - testMin, ro, invRd, t0, t1))
                continue;
            if (t1 <= 0.0 || t0 >= rayLimit) continue;
        }
        float occlT;
        if (rmShadowMarchRoot(root, ro, rd, invRd, rayLimit, lodCell,
                              bias, budget, softness, shadowExact,
                              t0, t1, occlT, visibility)) {
            rmShadowFieldPass = false;
            return 0.0;
        }
    }
    rmShadowFieldPass = false;
    float staticOccl = clamp(1.0 - visibility, 0.0, 1.0);
    float dynamicOccl = rmDynamicOccluded(ro, sunDir, maxT, 0xFFFFFFFFu)
                            ? 1.0 : 0.0;
    return clamp(1.0 - max(staticOccl, dynamicOccl), 0.0, 1.0);
}

vec3 vmHeatRamp(float t) {
    t = clamp(t, 0.0, 1.0);
    return mix(vec3(0.04, 0.05, 0.18),
           mix(vec3(0.05, 0.45, 0.85),
           mix(vec3(0.15, 0.85, 0.35),
           mix(vec3(0.98, 0.85, 0.12), vec3(0.95, 0.20, 0.08),
               smoothstep(0.75, 1.0, t)),
               smoothstep(0.5, 0.75, t)),
               smoothstep(0.25, 0.5, t)),
               smoothstep(0.0, 0.25, t));
}

void main() {
    // The volumetric target extent is encoded in pc.viewport (passed by the
    // renderer as the scaled output size); scene depth has its own resolution.
    vec2 outSize = max(pc.viewport.xy, vec2(1.0));
    vec2 uv = gl_FragCoord.xy / outSize;

    float sceneDepth = textureLod(sceneDepthTex, uv, 0.0).r;
    if (sceneDepth > 0.9999999) sceneDepth = 1.0;
    const bool skyRay = sceneDepth >= 1.0;

    vec2 ndc = uv * 2.0 - 1.0;
    vec4 farPoint = ubo.invViewProjection * vec4(ndc, 1.0, 1.0);
    vec3 ro = ubo.viewPosition;
    vec3 rd;
    if (abs(farPoint.w) < 1.0e-8) {
        rd = vec3(0.0, 0.0, 1.0);
    } else {
        rd = normalize(farPoint.xyz / farPoint.w - ro);
    }
    vec3 worldPos = ro + rd * max(ubo.farPlane, 1.0);
    if (!skyRay) {
        vec4 clip = vec4(ndc, sceneDepth, 1.0);
        vec4 w = ubo.invViewProjection * clip;
        if (abs(w.w) > 1.0e-8) worldPos = w.xyz / w.w;
    }

    float maxDistance = clamp(v.rangeParams.x, 10.0, max(ubo.farPlane, 10.0));
    float rayLen;
    if (skyRay) {
        rayLen = maxDistance;
    } else {
        rayLen = clamp(length(worldPos - ro), 0.0, maxDistance);
        // Recompute world point at the clipped ray end so depth rejection and
        // sky reprojection stay consistent with the integrated segment.
        worldPos = ro + rd * rayLen;
    }

    vec3 sunDir = v.sunDirectionDay.xyz;
    float sunLen = length(sunDir);
    sunDir = sunLen > 1.0e-5 ? sunDir / sunLen : vec3(0.0, 1.0, 0.0);
    float dayFactor = clamp(v.sunDirectionDay.w, 0.0, 1.0);
    // Display-exposure calibration: the engine writes linear radiance straight
    // to the sRGB swapchain without a tonemap stage. The shared atmosphere
    // uses AtmosphereSettings::sunScattering (0.25 default) to keep dense fog
    // near the sky's own magnitude; use a 0.5 reference here so the authored
    // volumetric sunScattering control is a relative multiplier, not a raw
    // solar-irradiance scale that would clip the whole frame.
    const float kVolumetricSunExposure = 0.5;
    vec3 sunRadiance = max(v.sunColor.rgb, vec3(0.0)) *
                       max(v.sunColor.w, 0.0) * dayFactor *
                       kVolumetricSunExposure;

    const float sunLum = vmLuma(sunRadiance);
    const bool sunActive = sunLum > 1.0e-5;
    const int debugView = int(floor(v.debugParams.x + 0.5));
    const bool wantDebug = debugView > 0;

    // Shared medium coefficients (chromatic Rayleigh/Mie).
    vec3 betaR = max(sky.scatterRayleigh, vec3(0.0)) * max(v.phase.x, 0.0);
    vec3 betaM = max(sky.scatterMie, vec3(0.0)) * max(v.phase.y, 0.0);
    float gM = clamp(v.phase.z, -0.95, 0.95);
    vec3 scatteringTint = max(v.scatteringColor.rgb, vec3(0.0));
    float scatterStrength = max(v.medium1.w, 0.0);
    float intensity = max(v.medium1.z, 0.0);

    // Ambient / multiple-scattering fill matching the shared atmosphere model.
    vec3 skyRadiance = vmSkyRadiance(rd, sunDir);
    float lSky = max(vmLuma(skyRadiance), 1.0e-5);
    vec3 ambient = mix(skyRadiance, max(sky.fogColor, vec3(0.0)) * lSky,
                       clamp(sky.sunScatterAmbient, 0.0, 1.0));
    float blend = clamp(sky.scatterStrength, 0.0, 1.0);
    vec3 baseAmbient = mix(skyRadiance, ambient, blend);

    int n = int(clamp(v.rangeParams.z, 8.0, 128.0));
    float invN = 1.0 / float(n);
    float jitter = fract(vmHash12(gl_FragCoord.xy) +
                         v.temporalParams.w * 0.61803398875);
    jitter *= clamp(v.debugParams.y, 0.0, 1.0);

    vec3 accum = vec3(0.0);
    vec3 T = vec3(1.0);

    // Debug accumulators.
    float dbgDensity = 0.0;
    float dbgSunVis = 0.0;
    float dbgShadowVis = 0.0;
    float dbgDistance = 0.0;
    float dbgScatter = 0.0;

    // Shadow range bound mirrors solidShadowTrace().
    float shadowRange = v.shadowParams.y > 0.0
        ? min(v.shadowParams.y, max(ubo.farPlane, 1.0))
        : max(ubo.farPlane, 1.0);
    int shadowBudget = int(clamp(v.shadowParams.w, 1.0, 256.0));
    float shadowSoft = clamp(v.shadowParams.z, 0.0, 100.0);
    float shadowCell = max(v.shadowParams2.x, 0.0);

    for (int i = 0; i < 128; ++i) {
        if (i >= n) break;
        float f0 = (float(i) + jitter) * invN;
        float f1 = (float(i) + 1.0 + jitter) * invN;
        float f0c = clamp(f0, 0.0, 1.0);
        float f1c = clamp(f1, 0.0, 1.0);
        float t0 = f0c * rayLen;
        float t1 = max(f1c * rayLen, t0);
        float ds = max(t1 - t0, 1.0e-4);
        float tm = 0.5 * (t0 + t1);
        vec3 p = ro + rd * tm;

        float fogDensity = vmFogDensity(p, tm);
        vec3 sigmaT = max(betaR + betaM + vec3(fogDensity), vec3(VM_EPS));
        vec3 tau = sigmaT * ds;
        vec3 Tseg = exp(-clamp(tau, vec3(0.0), vec3(40.0)));
        float tLumSeg = clamp(vmLuma(exp(-clamp(tau, vec3(0.0), vec3(40.0)))),
                              1.0e-5, 1.0);

        float shadowVis = 1.0;
        float cloudVis = 1.0;
        float atmVis = 1.0;
        vec3 sunAtmT = vec3(1.0);
        if (sunActive) {
            sunAtmT = atmosphereSunTransmittance(p, sunDir);
            atmVis = clamp(vmLuma(sunAtmT), 0.0, 1.0);
            if (v.shadowParams2.y > 0.5 && sky.cloudsEnabled != 0u &&
                sky.shadowStrength > 0.001) {
                float cloudT = cloudSunTransmittanceLite(p, sunDir);
                float strength = clamp(v.shadowParams2.z, 0.0, 2.0);
                cloudVis = clamp(1.0 - strength * (1.0 - cloudT), 0.0, 1.0);
            }
            shadowVis = vmShadowVisibility(p, sunDir, shadowRange, shadowSoft,
                                           shadowBudget, shadowCell, tm);
        }

        float mu = clamp(dot(rd, sunDir), -1.0, 1.0);
        float phaseR = vmRayleighPhase(mu);
        float phaseM = vmDualLobeMie(mu, gM, v.phase.w, v.phase2.x);
        float vis = shadowVis * cloudVis;

        vec3 sunInscatter = vec3(0.0);
        if (sunActive) {
            vec3 sigmaPhase = betaR * phaseR +
                              betaM * phaseM +
                              vec3(fogDensity) * scatteringTint * phaseM;
            sunInscatter = sigmaPhase * sunRadiance * sunAtmT *
                           (vis * scatterStrength);
            if (v.rangeParams.w > 0.5) {
                float gShaft = clamp(v.phase2.y, -0.95, 0.95);
                float shaftPhase = vmMieHG(mu, gShaft);
                float contrast = max(v.phase2.w, 0.1);
                float shaftVis = pow(clamp(vis, 0.0, 1.0), contrast);
                float shaftSigma = fogDensity +
                    vmLuma(betaM) * 0.75 + vmLuma(betaR) * 0.25;
                sunInscatter += scatteringTint *
                    (shaftSigma * shaftPhase * max(v.phase2.z, 0.0) * shaftVis *
                     sunRadiance * sunAtmT * scatterStrength);
            }
        }
        vec3 innov = sunInscatter / sigmaT;
        if (any(isnan(innov)) || any(isinf(innov))) innov = vec3(0.0);
        innov = clamp(innov, vec3(0.0), vec3(64.0));

        vec3 ambientSource = baseAmbient * intensity * 0.35;
        vec3 sunSource = innov * intensity;
        // Exposure guard for the un-tonemapped sRGB composite: keep the
        // multiple-scattering ambient fill modest and cap the forward
        // Mie/HG peak to the local sky radiance with a smooth rational
        // shoulder. Ordinary haze stays linear, lit shafts keep high contrast
        // against shadowed ambient air, and an arbitrarily sharp solar peak
        // cannot clip the frame to white. Sky rays use a tighter cap so the
        // long dense column toward the sun never washes out the sky.
        float skyRef = max(vmLuma(baseAmbient), 0.10);
        float sunCap = (skyRay ? 1.25 : 2.25) * skyRef;
        float sunLum = vmLuma(sunSource);
        if (sunLum > 1.0e-5) {
            float mapped = sunLum * sunCap / (sunLum + sunCap);
            sunSource *= mapped / sunLum;
        }
        vec3 sourceRadiance = max(ambientSource + sunSource, vec3(0.0));
        vec3 dL = (vec3(1.0) - Tseg) * sourceRadiance;
        accum += T * dL;

        // Debug averages (transmittance-weighted or plain distance average).
        dbgDensity += fogDensity * ds;
        dbgDistance += ds;
        dbgSunVis += atmVis * cloudVis * ds;
        dbgShadowVis += shadowVis * ds;
        dbgScatter += vmLuma(dL) * vmLuma(T) * ds;

        T *= Tseg;
        float tLumStep = clamp(vmLuma(T), 0.0, 1.0);
        if (!wantDebug && tLumStep <= clamp(v.rangeParams.y, 0.0, 0.2)) break;
    }

    if (!vmIsFinite(accum)) accum = vec3(0.0);
    if (!vmIsFinite(T)) T = vec3(1.0);
    accum = max(accum, vec3(0.0));
    T = clamp(T, vec3(0.0), vec3(1.0));
    float tLum = clamp(vmLuma(T), 0.0, 1.0);

    // ── Optional debug views (bypass temporal accumulation) ────────────────
    if (wantDebug) {
        float invDist = 1.0 / max(dbgDistance, 1.0e-4);
        float meanDensity = dbgDensity * invDist;
        float densityNorm = clamp(meanDensity /
            max(max(v.medium0.x, 0.0) + max(v.medium0.y, 0.0) +
                max(v.medium1.x, 0.0), 1.0e-5), 0.0, 1.0);
        float meanSunVis = clamp(dbgSunVis * invDist, 0.0, 1.0);
        float meanShadowVis = clamp(dbgShadowVis * invDist, 0.0, 1.0);
        float scatterLum = max(dbgScatter * invDist, 0.0);
        float scatterNorm = clamp(scatterLum / (scatterLum + 0.35), 0.0, 1.0);
        vec3 dbg = vec3(0.0);
        if (debugView == 1) {
            dbg = accum;
        } else if (debugView == 2) {
            dbg = vec3(densityNorm);
        } else if (debugView == 3) {
            dbg = vec3(meanSunVis);
        } else if (debugView == 4) {
            dbg = vec3(meanShadowVis);
        } else if (debugView == 5) {
            dbg = vmHeatRamp(scatterNorm);
        } else if (debugView == 6) {
            dbg = vec3(tLum);
        } else {
            dbg = accum;
        }
        if (!vmIsFinite(dbg)) dbg = vec3(0.0);
        outVolumetric = vec4(clamp(dbg, vec3(0.0), vec3(64.0)), 1.0);
        outDepth = skyRay ? -1.0 : max(rayLen, 1.0e-3);
        return;
    }

    // ── Temporal accumulation / reprojection / disocclusion rejection ──────
    float historyWeight = 0.0;
    vec4 histColor = vec4(0.0);
    bool historyValid = false;
    if (v.shadowParams2.w > 0.5 && v.temporalParams.z > 0.5 &&
        v.temporalParams.x > 0.0) {
        vec3 reprojPoint = skyRay
            ? (v.prevViewPosition.xyz +
               rd * max(max(ubo.farPlane, 1.0), 1000.0))
            : worldPos;
        vec4 prevClip = v.prevViewProjection * vec4(reprojPoint, 1.0);
        historyValid = prevClip.w > 1.0e-5;
        vec2 prevUV = vec2(0.0);
        if (historyValid) {
            prevUV = prevClip.xy / prevClip.w * 0.5 + 0.5;
            historyValid = all(greaterThanEqual(prevUV, vec2(0.0))) &&
                           all(lessThanEqual(prevUV, vec2(1.0)));
        }
        if (historyValid) {
            float prevDepth = textureLod(historyDepthTex, prevUV, 0.0).r;
            bool prevSky = prevDepth < 0.0;
            if (prevSky != skyRay) {
                historyValid = false;
            } else if (!skyRay) {
                float prevCamDist = length(worldPos - v.prevViewPosition.xyz);
                float tol = clamp(v.temporalParams.y, 0.0, 0.5) *
                            max(prevCamDist, 1.0);
                if (abs(prevDepth - prevCamDist) > tol) historyValid = false;
            }
        }
        if (historyValid) {
            histColor = textureLod(historyColorTex, prevUV, 0.0);
            if (!vmIsFinite(histColor.rgb) || any(isnan(histColor)) ||
                any(isinf(histColor))) {
                historyValid = false;
            } else {
                historyWeight = clamp(v.temporalParams.x, 0.0, 0.97);
            }
        }
    }

    vec3 finalRadiance = accum;
    float finalT = tLum;
    if (historyWeight > 0.0) {
        // Upper-clamp history to suppress stale bright ghosting without
        // destroying normal temporal accumulation.
        vec3 current = accum;
        vec3 histRgb = max(histColor.rgb, vec3(0.0));
        vec3 maxHist = current * 4.0 + vec3(0.05);
        histRgb = min(histRgb, maxHist);
        float histT = clamp(histColor.a, 0.0, 1.0);
        finalRadiance = mix(current, histRgb, historyWeight);
        finalT = mix(tLum, histT, historyWeight);
    }
    if (!vmIsFinite(finalRadiance)) finalRadiance = accum;
    finalRadiance = max(finalRadiance, vec3(0.0));
    outVolumetric = vec4(finalRadiance, clamp(finalT, 0.0, 1.0));
    outDepth = skyRay ? -1.0 : max(rayLen, 1.0e-3);
}
