#version 450

// Persistent Level-A global Earth spherical representation + spherical
// atmosphere + volumetric procedural cloud pass.
//
// Full-screen analytic radial-graph ray march over the compact deterministic
// equirectangular global map (R=elevation metres, G=surface class id,
// B=water depth metres, A=moisture) composited with:
//   * a physically motivated spherical atmosphere (Rayleigh, Mie, ozone
//     absorption, visibility haze, exponential density by altitude, curved
//     shells, view/sun optical depth, transmittance, single scattering and a
//     bounded multiple-scattering approximation), independent of terrain
//     chunk residency and valid from space or inside the atmosphere;
//   * three planet-fixed spherical procedural cloud layers (low/mid/high)
//     using continuous 3D noise on the sphere, deterministic wind advection,
//     WeatherSystem cloud dynamics and sun/atmosphere/self-shadow lighting;
//   * physically coherent surface illumination (atmospheric sun transmittance,
//     cloud shadow, night side) and a star/moon space background.
//
// Geometry and camera position use double-single (hi/lo) arithmetic for the
// camera-relative planet-fixed ray so orbital and near-surface precision stays
// stable. The pass writes a far depth sentinel (just below 1.0 but above the
// post-process sky threshold) so closer local octree terrain stays on top and
// the legacy flat post-process atmosphere does not double-fog the sphere.

#include "../../ubo/EarthGlobeUniform.glsl"

layout(location = 0) out vec4 outColor;

layout(std140, set = 0, binding = 0) uniform EarthGlobeFrame {
    EarthGlobeUniform eg;
};

layout(set = 0, binding = 1) uniform sampler2D earthGlobalMap;

#include "../../includes/weather/EarthAtmosphere.glsl"
#include "../../includes/weather/EarthClouds.glsl"

const float PI = 3.14159265358979323846;
const float EARTH_FAR_DEPTH = 0.99999994;

vec3 quatRotate(vec4 q, vec3 v) {
    vec3 u = q.xyz;
    float w = q.w;
    return v + 2.0 * cross(u, cross(u, v) + w * v);
}

vec3 planetFixedToLocal(vec3 p) {
    return quatRotate(eg.orientation, p) + eg.planetCenterRadius.xyz;
}

vec3 localToPlanetFixed(vec3 p) {
    vec3 d = p - eg.planetCenterRadius.xyz;
    return quatRotate(vec4(-eg.orientation.xyz, eg.orientation.w), d);
}

vec3 localDirToPlanetFixed(vec3 d) {
    return normalize(quatRotate(vec4(-eg.orientation.xyz, eg.orientation.w), d));
}

vec2 directionToUv(vec3 dir) {
    float u = atan(dir.z, dir.x) / (2.0 * PI) + 0.5;
    float v = asin(clamp(dir.y, -1.0, 1.0)) / PI + 0.5;
    return vec2(u, v);
}

vec4 sampleMapDir(vec3 dir) {
    return texture(earthGlobalMap, directionToUv(dir));
}

bool classIsWater(float cls) {
    int c = int(floor(cls + 0.5));
    return c == 0 || c == 1 || c == 9 || c == 10;
}

float surfaceHeight(vec3 dir, out vec4 texel) {
    texel = sampleMapDir(dir);
    const float seaLevel = eg.reliefParams.y;
    if (texel.x <= seaLevel && classIsWater(texel.y)) return seaLevel;
    return texel.x;
}

// Radial graph field in planet-fixed space; pRaw is camera-relative point
// computed from the hi part, radius corrected with the camera residual.
float earthFieldAdjusted(vec3 pRaw, vec3 camLo, out vec3 outDir,
                         out vec4 outTexel) {
    float radius = length(pRaw);
    vec3 dir = radius > 1.0e-3 ? pRaw / radius : vec3(0.0, 1.0, 0.0);
    radius += dot(camLo, dir);
    outDir = dir;
    float h = surfaceHeight(dir, outTexel);
    const float lip = 1.75;
    return (radius - eg.planetCenterRadius.w - h) / lip;
}

vec3 classAlbedo(float cls, float elevation, float moisture, float waterDepth) {
    int c = int(floor(cls + 0.5));
    if (c == 0) {
        float depthMix = clamp(1.0 - waterDepth / 4200.0, 0.0, 1.0);
        return mix(vec3(0.040, 0.150, 0.340), vec3(0.060, 0.200, 0.420), depthMix);
    }
    if (c == 1) return vec3(0.080, 0.310, 0.470);
    if (c == 2) return vec3(0.700, 0.610, 0.420);
    if (c == 3) return mix(vec3(0.240, 0.380, 0.140), vec3(0.320, 0.460, 0.160), moisture);
    if (c == 4) return vec3(0.045, 0.190, 0.070);
    if (c == 5) return vec3(0.720, 0.560, 0.310);
    if (c == 6) return mix(vec3(0.300, 0.270, 0.240), vec3(0.460, 0.430, 0.390), moisture);
    if (c == 7) return vec3(0.850, 0.900, 0.950);
    if (c == 8) return mix(vec3(0.420, 0.340, 0.210), vec3(0.520, 0.450, 0.280), moisture);
    if (c == 9) return vec3(0.090, 0.310, 0.490);
    if (c == 10) return vec3(0.070, 0.270, 0.460);
    return vec3(0.3);
}

float classRoughness(float cls) {
    int c = int(floor(cls + 0.5));
    if (c <= 1 || c == 9 || c == 10) return 0.18;
    if (c == 2) return 0.85;
    if (c == 4) return 0.90;
    if (c == 7) return 0.55;
    return 0.80;
}

// Deterministic faint procedural star field in inertial local direction.
vec3 earthStars(vec3 d, float visibility) {
    vec3 q = d * 520.0;
    vec3 cell = floor(q);
    vec3 f = fract(q) - 0.5;
    uint h = pcgHash(floatBitsToUint(cell.x) ^ pcgHash(floatBitsToUint(cell.y) ^
        pcgHash(floatBitsToUint(cell.z) + 0x9E3779B9u)));
    float rnd = uintToUnitFloat(h);
    float star = smoothstep(0.9965, 0.9995, rnd) *
                 smoothstep(0.28, 0.02, length(f));
    float twinkle = 0.65 + 0.35 * uintToUnitFloat(pcgHash(h + 17u));
    return vec3(0.82, 0.88, 1.0) * star * twinkle * 1.7 * visibility;
}

// Apparent lunar disc lit coherently by the same sun direction as Earth.
vec3 earthMoonDisc(vec3 viewDirLocal, vec3 sunDirLocal, float visibility) {
    vec3 moonDir = normalize(eg.moonDirectionRadius.xyz);
    float angularRadius = max(eg.moonDirectionRadius.w, 1.0e-5);
    float cosR = cos(angularRadius);
    float mu = dot(viewDirLocal, moonDir);
    if (mu < cosR) return vec3(0.0);
    // Local disc coordinates (tangent basis) for a lit sphere approximation.
    vec3 up = abs(moonDir.y) > 0.95 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0);
    vec3 right = normalize(cross(up, moonDir));
    vec3 top = cross(moonDir, right);
    float r = sqrt(max(1.0 - mu * mu, 0.0));
    vec2 disc = vec2(dot(viewDirLocal, right), dot(viewDirLocal, top)) /
                max(sin(angularRadius), 1.0e-6);
    float rr = clamp(length(disc), 0.0, 1.0);
    float z = sqrt(max(1.0 - rr * rr, 0.0));
    vec3 normal = normalize(right * disc.x + top * disc.y - moonDir * z);
    float ndl = max(dot(normal, normalize(sunDirLocal)), 0.0);
    float limb = 0.85 + 0.15 * z;
    vec3 tint = eg.moonTintBrightness.rgb;
    float bright = max(eg.moonTintBrightness.w, 0.0);
    return tint * (ndl * limb * bright * 1.15) * visibility;
}

vec3 spaceBackground(vec3 rdLocal, vec3 sunDirLocal) {
    vec3 col = earthStars(rdLocal, 0.65);
    col += earthMoonDisc(rdLocal, sunDirLocal, 0.9);
    return max(col, vec3(0.0));
}

void main() {
    vec2 extent = max(eg.viewportSize.xy, vec2(1.0));
    vec2 ndc = gl_FragCoord.xy / extent * 2.0 - 1.0;
    vec3 roLocal = eg.cameraPosTime.xyz;
    vec3 rdLocal = normalize(
        eg.cameraForwardTanY.xyz +
        eg.cameraRightTanX.xyz * (ndc.x * eg.cameraRightTanX.w) -
        eg.cameraUp.xyz * (ndc.y * eg.cameraForwardTanY.w));

    vec3 rd = localDirToPlanetFixed(rdLocal);
    vec3 roHi = eg.cameraPlanetHi.xyz;
    vec3 roLo = eg.cameraPlanetLo.xyz;
    float cameraAltitude = eg.cameraPlanetHi.w;
    float R = max(eg.planetCenterRadius.w, 1000.0);

    vec3 sunDirLocal = normalize(eg.sunDirectionIntensity.xyz +
        (length(eg.sunDirectionIntensity.xyz) < 1.0e-4
             ? vec3(0.0, 1.0, 0.0) : vec3(0.0)));
    vec3 sunDir = localDirToPlanetFixed(sunDirLocal);
    vec3 sunColor = max(eg.sunColor.rgb, vec3(0.0));
    float sunIntensity = max(eg.sunDirectionIntensity.w, 0.0);

    // ── Surface ray march (radial graph over the global map) ──────────────
    bool surfaceHit = false;
    bool oceanWater = false;
    float tSurf = -1.0;
    vec3 hitDir = vec3(0.0);
    vec4 hitTexel = vec4(0.0);
    vec3 hitNormal = vec3(0.0);
    vec3 hitPoint = vec3(0.0);
    const float boundRadius = R + max(eg.reliefParams.x, 1.0) + 64.0;
    if (cameraAltitude > -R * 0.45) {
        float tNear = 0.0;
        float tFar = 0.0;
        bool boundHit = earthRaySphereDS(roHi, roLo, rd, boundRadius,
                                         tNear, tFar);
        // Analytic reference-sphere intersection guarantees grazing rays that
        // reach Earth never fall through the planet (sphere-trace fallback).
        float tGroundSphere = -1.0;
        float gs0 = 0.0;
        float gs1 = 0.0;
        if (earthRaySphereDS(roHi, roLo, rd, R, gs0, gs1)) {
            if (gs0 > 0.0) tGroundSphere = gs0;
            else if (gs1 > 0.0) tGroundSphere = gs1;
        }
        if (boundHit) {
            float t = max(tNear, 0.0);
            const int maxSteps = int(clamp(eg.renderParams.y, 16.0, 256.0));
            float epsScale = 3.0e-7;
            float marchLimit = (tGroundSphere > 0.0)
                ? min(tFar, tGroundSphere) : tFar;
            for (int i = 0; i < 192; ++i) {
                if (i >= maxSteps) break;
                vec3 pRaw = roHi + rd * t;
                vec3 dir;
                vec4 texel;
                float d = earthFieldAdjusted(pRaw, roLo, dir, texel);
                float eps = max(2.0, t * epsScale);
                if (d <= eps) {
                    surfaceHit = true;
                    tSurf = t;
                    hitDir = dir;
                    hitTexel = texel;
                    hitPoint = pRaw + roLo;
                    break;
                }
                if (tGroundSphere > 0.0 &&
                    t + eps * 0.5 >= marchLimit) {
                    vec3 gRaw = roHi + rd * marchLimit;
                    vec3 gDir = normalize(gRaw);
                    surfaceHit = true;
                    tSurf = marchLimit;
                    hitDir = gDir;
                    hitTexel = sampleMapDir(gDir);
                    hitPoint = gRaw + roLo;
                    break;
                }
                t += max(d * 0.72, eps * 0.5);
                if (t > marchLimit) {
                    if (tGroundSphere > 0.0) {
                        vec3 gRaw = roHi + rd * marchLimit;
                        vec3 gDir = normalize(gRaw);
                        surfaceHit = true;
                        tSurf = marchLimit;
                        hitDir = gDir;
                        hitTexel = sampleMapDir(gDir);
                        hitPoint = gRaw + roLo;
                    }
                    break;
                }
            }
        }
        // Grazing terrain above the reference sphere can exhaust the bounded
        // sphere-trace before reaching the radial-graph zero set; resolve it
        // with a few fixed-point sphere intersections against the terrain
        // height at the candidate hit direction.
        if (!surfaceHit) {
            float tClosestRay = max(-dot(roHi, rd), 0.0);
            vec3 pClosest = roHi + rd * tClosestRay;
            if (length(pClosest) > 10.0) {
                vec3 dC = normalize(pClosest);
                vec4 texC;
                float hC = surfaceHeight(dC, texC);
                float rS = R + max(hC, 0.0);
                float tc = -1.0;
                vec4 tHit = texC;
                vec3 dHit = dC;
                for (int it = 0; it < 3; ++it) {
                    float a0 = 0.0;
                    float a1 = 0.0;
                    if (!earthRaySphereDS(roHi, roLo, rd, rS, a0, a1)) {
                        tc = -1.0;
                        break;
                    }
                    tc = a0 > 0.0 ? a0 : (a1 > 0.0 ? a1 : -1.0);
                    if (tc <= 0.0) break;
                    vec3 pRawHit = roHi + rd * tc;
                    if (length(pRawHit) < 10.0) { tc = -1.0; break; }
                    dHit = normalize(pRawHit);
                    hC = surfaceHeight(dHit, tHit);
                    rS = R + max(hC, 0.0);
                }
                if (tc > 0.0) {
                    surfaceHit = true;
                    tSurf = tc;
                    hitDir = dHit;
                    hitTexel = tHit;
                    hitPoint = roHi + rd * tc + roLo;
                }
            }
        }
    }

    if (surfaceHit) {
        const float seaLevel = eg.reliefParams.y;
        oceanWater = hitTexel.x <= seaLevel && classIsWater(hitTexel.y);
        // Refined local octree terrain owns land inside active refinement
        // spheres; suppress compact global land there (never global ocean).
        if (!oceanWater) {
            const int refinedCount = int(eg.renderParams.w + 0.5);
            for (int ri = 0; ri < 8; ++ri) {
                if (ri >= refinedCount) break;
                vec4 sphere = eg.refinedTerrainRegions[ri];
                if (sphere.w > 0.0 &&
                    distance(hitPoint, sphere.xyz) < sphere.w * 0.995) {
                    surfaceHit = false;
                    break;
                }
            }
        }
    }

    if (surfaceHit) {
        hitNormal = normalize(hitDir);
        if (!oceanWater) {
            vec3 east = normalize(cross(hitDir,
                abs(hitDir.y) > 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0)));
            vec3 north = normalize(cross(hitDir, east));
            float du = 1.0 / max(eg.reliefParams.z, 1.0);
            float dv = 1.0 / max(eg.reliefParams.w, 1.0);
            float lon = atan(hitDir.z, hitDir.x);
            float lat = asin(clamp(hitDir.y, -1.0, 1.0));
            vec2 uv = vec2(lon / (2.0 * PI) + 0.5, lat / PI + 0.5);
            vec2 uvE = uv + vec2(du * 1.5, 0.0);
            vec2 uvN = uv + vec2(0.0, dv * 1.5);
            vec3 dirE = vec3(cos(lat) * cos((uvE.x - 0.5) * 2.0 * PI),
                             sin(lat),
                             cos(lat) * sin((uvE.x - 0.5) * 2.0 * PI));
            vec3 dirN = vec3(cos((uvN.y - 0.5) * PI) * cos(lon),
                             sin((uvN.y - 0.5) * PI),
                             cos((uvN.y - 0.5) * PI) * sin(lon));
            vec4 eTex;
            vec4 nTex;
            float hBase = surfaceHeight(hitDir, hitTexel);
            float hE = surfaceHeight(dirE, eTex);
            float hN = surfaceHeight(dirN, nTex);
            float stepE = acos(clamp(dot(hitDir, dirE), -1.0, 1.0)) * R;
            float stepN = acos(clamp(dot(hitDir, dirN), -1.0, 1.0)) * R;
            float slopeE = (hE - hBase) / max(stepE, 1.0);
            float slopeN = (hN - hBase) / max(stepN, 1.0);
            hitNormal = normalize(hitDir - east * slopeE - north * slopeN);
        }
    }

    // ── Spherical atmosphere segment ──────────────────────────────────────
    EarthAtmoMedium medium = earthAtmoMedium(
        eg.atmosphereShape, eg.atmosphereShape2, eg.atmosphereBetaR,
        eg.atmosphereBetaM, eg.atmosphereBetaO, eg.atmosphereHaze,
        eg.atmosphereDensity);
    float topRadius = medium.planetRadius + medium.topAltitude;
    float tAtmoStart = 0.0;
    float tAtmoEnd = 0.0;
    bool hasAtmosphere = false;
    float shellNear = 0.0;
    float shellFar = 0.0;
    if (cameraAltitude > -R * 0.45 &&
        earthRaySphereDS(roHi, roLo, rd, topRadius, shellNear, shellFar)) {
        hasAtmosphere = shellFar > 1.0e-3;
        tAtmoStart = max(shellNear, 0.0);
        tAtmoEnd = shellFar;
        if (surfaceHit && tSurf > 0.0 && tSurf < tAtmoEnd) {
            tAtmoEnd = max(tSurf, tAtmoStart);
        }
        if (!(tAtmoEnd > tAtmoStart + 1.0e-3)) hasAtmosphere = false;
    }

    vec3 atmTransmittance = vec3(1.0);
    vec3 atmScatter = vec3(0.0);
    if (hasAtmosphere) {
        int viewSteps = int(clamp(eg.renderDiagnostics2.x, 2.0, 24.0) + 0.5);
        int sunSteps = int(clamp(eg.renderDiagnostics2.y, 2.0, 12.0) + 0.5);
        atmScatter = earthAtmoScatter(
            roHi, roLo, rd, sunDir, sunColor, sunIntensity, medium,
            tAtmoStart, tAtmoEnd, viewSteps, sunSteps, atmTransmittance);
    }

    // ── Volumetric spherical cloud layers ─────────────────────────────────
    vec3 cloudColor = vec3(0.0);
    float cloudTransmittance = 1.0;
    if (eg.cloudTint.w > 0.5 && cameraAltitude > -R * 0.45) {
        vec4 layerA[3];
        vec4 layerB[3];
        layerA[0] = eg.cloudLayerLowA;  layerB[0] = eg.cloudLayerLowB;
        layerA[1] = eg.cloudLayerMidA;  layerB[1] = eg.cloudLayerMidB;
        layerA[2] = eg.cloudLayerHighA; layerB[2] = eg.cloudLayerHighB;
        int baseSteps[3];
        baseSteps[0] = int(clamp(eg.renderDiagnostics.x, 2.0, 24.0) + 0.5);
        baseSteps[1] = int(clamp(eg.renderDiagnostics.y, 2.0, 20.0) + 0.5);
        baseSteps[2] = int(clamp(eg.renderDiagnostics.z, 2.0, 16.0) + 0.5);
        int stepsFor[3] = int[3](baseSteps[0], baseSteps[1], baseSteps[2]);
        float grazeFor[3] = float[3](0.0, 0.0, 0.0);
        float enterT[3] = float[3](0.0, 0.0, 0.0);
        float exitT[3] = float[3](0.0, 0.0, 0.0);
        bool valid[3] = bool[3](false, false, false);
        float queryEnd = surfaceHit && tSurf > 0.0 ? min(tSurf, tAtmoEnd) : tAtmoEnd;
        for (int i = 0; i < 3; ++i) {
            if (layerA[i].z <= 0.0 || layerA[i].w <= 0.0 ||
                layerA[i].y <= 1.0) continue;
            float baseR = R + layerA[i].x;
            float topR = baseR + layerA[i].y;
            float enter = 0.0;
            float exit = 0.0;
            if (!earthCloudShellInterval(roHi, roLo, rd, baseR, topR,
                                         R + cameraAltitude, enter, exit))
                continue;
            exit = min(exit, queryEnd);
            if (exit > enter + 10.0) {
                enterT[i] = enter;
                exitT[i] = exit;
                valid[i] = true;
                float lengthFactor = (exit - enter) /
                                     max(layerA[i].y, 10.0);
                grazeFor[i] = clamp((lengthFactor - 4.0) / 20.0, 0.0, 1.0);
                stepsFor[i] = clamp(baseSteps[i] +
                    int(lengthFactor * 0.6), baseSteps[i], 24);
            }
        }
        // Front-to-back layer order by entry distance.
        int order[3] = int[3](0, 1, 2);
        for (int a = 0; a < 3; ++a) {
            for (int b = a + 1; b < 3; ++b) {
                float ta = valid[order[a]] ? enterT[order[a]] : 1.0e30;
                float tb = valid[order[b]] ? enterT[order[b]] : 1.0e30;
                if (tb < ta) {
                    int tmp = order[a];
                    order[a] = order[b];
                    order[b] = tmp;
                }
            }
        }
        int lightSteps = int(clamp(eg.renderDiagnostics.w, 1.0, 4.0) + 0.5);
        for (int k = 0; k < 3; ++k) {
            int idx = order[k];
            if (!valid[idx]) continue;
            float layerTrans = 1.0;
            vec3 midRaw = roHi + rd * (0.5 * (enterT[idx] + exitT[idx]));
            float midR = length(midRaw);
            float localMod = earthCloudWeatherMod(
                midR > 1.0 ? midRaw / midR : vec3(0.0, 1.0, 0.0), eg);
            vec3 midAtmSun = earthAtmoSunTransmittance(
                midRaw + roLo, sunDir, medium, 4);
            vec3 layerColor = earthCloudMarchLayer(
                roHi, roLo, rd, sunDir, sunColor, sunIntensity, medium,
                enterT[idx], exitT[idx], stepsFor[idx], layerA[idx],
                layerB[idx], idx, eg, localMod, midAtmSun, grazeFor[idx],
                lightSteps, layerTrans);
            // Atmospheric extinction between the camera and the cloud layer
            // fades distant (horizon/grazing) clouds into the sky in-scatter.
            float midT = 0.5 * (enterT[idx] + exitT[idx]);
            float atmoStart = hasAtmosphere ? tAtmoStart : 0.0;
            float atmoClip = hasAtmosphere ? min(midT, tAtmoEnd) : midT;
            vec3 frontT = earthAtmoTransmittanceSegment(
                roHi, roLo, rd, atmoStart, atmoClip, medium, 3);
            layerColor *= frontT;
            layerTrans = mix(1.0, layerTrans, clamp(frontT.g, 0.0, 1.0));
            cloudColor += cloudTransmittance * layerColor;
            cloudTransmittance *= layerTrans;
            if (cloudTransmittance < 0.01) break;
        }
    }

    // ── Surface illumination (atmospheric + cloud coherent) ───────────────
    vec3 surfaceRadiance = vec3(0.0);
    if (surfaceHit) {
        float elevation = hitTexel.x;
        float classId = hitTexel.y;
        float waterDepth = hitTexel.z;
        float moisture = hitTexel.w;
        vec3 viewDir = normalize(-rd);
        vec3 albedo = classAlbedo(classId, elevation, moisture, waterDepth);
        float roughness = classRoughness(classId);
        float variation = 0.92 + 0.08 * sin(hitDir.x * 23.0 + hitDir.y * 17.0) *
                                      sin(hitDir.z * 29.0);
        albedo *= variation;

        int atmSunSteps = int(clamp(eg.renderDiagnostics2.y, 2.0, 12.0) + 0.5);
        vec3 sunTrans = earthAtmoSunTransmittance(hitPoint, sunDir, medium,
                                                  atmSunSteps);
        float cloudShadow = earthCloudSunShadow(hitPoint, sunDir, eg);
        cloudShadow = max(cloudShadow,
                          clamp(eg.earthCloudShadow.x, 0.0, 0.5) + 0.08);
        vec3 sunRadiance = sunColor * sunIntensity * sunTrans * cloudShadow;
        float ndl = max(dot(hitNormal, sunDir), 0.0);
        float sunUp = max(dot(hitDir, sunDir), 0.0);
        float dayAmbient = sunIntensity * eg.atmosphereDensity.y *
            (0.25 + 0.75 * sunUp);
        vec3 ambient = sunColor * dayAmbient * vec3(0.35, 0.42, 0.55);
        ambient += vec3(0.006, 0.009, 0.016) * (0.4 + 0.6 * sunUp);
        vec3 lit = albedo * (ambient + sunRadiance * ndl);

        if (oceanWater) {
            vec3 halfVec = normalize(sunDir + viewDir);
            float ndh = max(dot(hitNormal, halfVec), 0.0);
            float shininess = mix(24.0, 220.0, 1.0 - roughness);
            float spec = pow(ndh, shininess) * (0.35 + 0.65 * (1.0 - roughness));
            float fresnel = pow(1.0 - clamp(dot(hitNormal, viewDir), 0.0, 1.0), 5.0);
            vec3 skyTint = vec3(0.20, 0.34, 0.52) * (0.20 + 0.80 * ndl) *
                           (0.4 + 0.6 * sunTrans.g);
            lit += albedo * (0.35 + 0.35 * ndl) * (0.25 + 0.75 * sunTrans.g);
            lit += skyTint * fresnel * 0.55 +
                   sunRadiance * spec * 0.9;
        } else {
            float snowGlint = classId > 6.5 && classId < 7.5 ? 0.15 : 0.0;
            lit += sunRadiance * snowGlint * pow(ndl, 2.0) *
                   vec3(0.9, 0.95, 1.0);
        }
        // Soft atmospheric limb in-scatter on the lit surface edge.
        float limb = pow(1.0 - clamp(dot(hitDir, viewDir), 0.0, 1.0), 3.0);
        lit += sunColor * sunIntensity * sunTrans * limb * ndl *
               vec3(0.05, 0.10, 0.18);
        surfaceRadiance = max(lit, vec3(0.0));
    }

    // ── Composite: space/surface behind atmosphere, clouds over it ────────
    vec3 background = spaceBackground(rdLocal, sunDirLocal);
    vec3 behindAtmosphere = background * atmTransmittance + atmScatter;
    if (surfaceHit) {
        behindAtmosphere = surfaceRadiance * atmTransmittance + atmScatter;
    }
    vec3 finalColor = cloudColor + cloudTransmittance * behindAtmosphere;
    finalColor = max(finalColor, vec3(0.0));
    if (any(isnan(finalColor)) || any(isinf(finalColor))) {
        finalColor = vec3(0.0);
    }
    outColor = vec4(finalColor, 1.0);
    gl_FragDepth = EARTH_FAR_DEPTH;
}
