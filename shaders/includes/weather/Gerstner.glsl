// Water wave field: legacy single Gerstner train + multi-band analytic spectral
// system (swell, wind waves, ripples, detail, cross-swell), shoreline
// shoaling/refraction/breaking and per-pixel FBM ripple normals.
//
// Requires WaterParamsNamed.glsl (decoded WaterParams) to be included first;
// callers provide the shared wind-blended direction and wind-scaled amplitude.
#ifndef GERSTNER_GLSL
#define GERSTNER_GLSL

#include "../../types/WaterParamsNamed.glsl"
#include "../../types/WaterWaveField.glsl"
#include "../noise/Perlin.glsl"
#include "WaterShoreline.glsl"

const int WAVE_MAX_BANDS = 4;

// Legacy single-band constants retained for source compatibility with the old
// raster-era naming; the spectral path reads WaterParamsNamed arrays instead.
const int   WAVE_BANDS = 1;
const float WAVE_BAND_K[WAVE_BANDS]     = float[WAVE_BANDS](1.0);
const float WAVE_BAND_AMP[WAVE_BANDS]   = float[WAVE_BANDS](1.0);
const float WAVE_BAND_STEEP[WAVE_BANDS] = float[WAVE_BANDS](1.0);
const float WAVE_BAND_PHASE[WAVE_BANDS] = float[WAVE_BANDS](0.0);

vec2 waterRotateDir(vec2 d, float radians) {
    float c = cos(radians);
    float s = sin(radians);
    return vec2(c * d.x - s * d.y, s * d.x + c * d.y);
}

// Analytic spectral envelope weighting for the explicit band table. No FFT:
// the profile's band amplitudes stay authoritative, the model redistributes
// energy around the dominant wavelength (Pierson-Moskowitz, JONSWAP peak
// enhancement, Phillips saturation).
float waterSpectrumBandWeight(int model, float wavelength, float peakWavelength) {
    if (model <= 0) return 1.0;
    float r = max(peakWavelength, 1.0e-3) / max(wavelength, 1.0e-3);
    if (model == 1) { // Pierson-Moskowitz-like peak rolloff
        float dr = r - 1.0;
        return clamp(exp(-0.22 * dr * dr) * pow(r, 0.35), 0.15, 1.5);
    }
    if (model == 2) { // JONSWAP: PM envelope + narrow peak enhancement
        float dr = r - 1.0;
        float pm = exp(-0.18 * dr * dr) * pow(r, 0.30);
        float peak = 1.0 + 0.55 * exp(-(dr * dr) / (2.0 * 0.35 * 0.35));
        return clamp(pm * peak, 0.15, 2.0);
    }
    // Phillips saturated range falloff toward high wavenumber.
    return clamp(1.0 / (0.35 + 0.65 * r * r), 0.12, 1.5);
}

// Deterministic shared-environment wave field.
//   xyz         world surface point
//   time        shared clock (sky.windTime)
//   depth       measured water depth (m), < 0 = deep/unknown sentinel
//   amp         wind-scaled authored Wave Height (m)
//   waveDirIn   wind/current-blended propagation direction (XZ)
//   wp          decoded water params
//   withFoam    request foam probability in WaterWaveField::foam
//   octBudget   active detail budget (also caps spectral band count 1..4)
//   dPosdx/dy   pixel footprint on the surface (world metres) for analytic AA
WaterWaveField waterWaveField(vec3 xyz, float time, float depth, float amp,
                              vec2 waveDirIn, WaterParamsNamed wp, bool withFoam,
                              int octBudget, vec2 dPosdx, vec2 dPosdy) {
    WaterWaveField f;
    f.height = 0.0;
    f.grad = vec3(0.0);
    f.foam = 0.0;
    f.contact = 0.0;
    f.calmMask = 0.0;
    f.swell = 0.0;
    f.swellSlope = 0.0;
    f.breaking = 0.0;
    f.steepness = 0.0;
    f.disp = vec2(0.0);
    if (!wp.enableWaves || amp <= 0.0 || octBudget <= 0) return f;

    const float TWO_PI = 6.28318530718;
    const float GRAVITY = 9.81;
    float d = (depth < 0.0)
        ? max(max(wp.shoreBreakingDepth * 4.0, wp.shoreWaveFade), 4.0)
        : max(depth, 0.0);

    vec2 baseDir = (dot(waveDirIn, waveDirIn) > 1.0e-6)
        ? normalize(waveDirIn)
        : normalize(wp.waveDirection + vec2(1.0e-5, 0.0));

    // Provisional shoaling state drives direction refraction (crest/slope
    // unknown before the sum; the final state uses the evaluated crest).
    WaterShoreState preShore = waterShoreState(wp, depth, baseDir, 0.0, 0.0,
                                               time, xyz);
    vec2 waveDir = waterShoreRefractDir(wp, baseDir, preShore.shoaling);
    float shoreScale = waterShoreHeightScale(preShore, wp);

    float h = 0.0;
    vec2 gParam = vec2(0.0);
    vec2 disp = vec2(0.0);
    mat2 jac = mat2(1.0);
    float domCrest = 0.0;
    float domSlope = 0.0;
    float steepScore = 0.0;
    bool spectral = wp.waveSpectrumModel > 0 && wp.waveComponentCount > 1;

    if (!spectral) {
        // ── Legacy single Gerstner train (bit-compatible with the old path) ──
        float kSw = TWO_PI * max(wp.wavePeriodScale, 1.0e-6);
        float omSw = kSw * max(wp.waveSpeed, 0.0);
        float phaseBase = dot(xyz.xz, waveDir);
        float shoreFade = (wp.shoreWaveFade > 0.0)
            ? smoothstep(0.0, wp.shoreWaveFade, d)
            : 1.0;
        float ampSwell = amp * max(wp.waveAmplitude, 0.0) * shoreFade * shoreScale;
        float phaseFw = kSw * (abs(dot(dPosdx, waveDir)) +
                               abs(dot(dPosdy, waveDir)));
        float aaFade = 1.0 - smoothstep(2.8, 5.6, phaseFw);
        if (aaFade > 0.0) {
            float Ai = ampSwell * aaFade;
            float Qi = clamp(wp.waveSteepness, 0.0, 0.92);
            float phase = kSw * phaseBase - omSw * time;
            if (wp.wavePhaseVariation > 0.0) {
                float var = clamp(wp.wavePhaseVariation, 0.0, 1.0);
                float p1 = dot(xyz.xz, vec2(0.021, 0.013)) + time * 0.13;
                float p2 = dot(xyz.xz, vec2(-0.031, 0.024)) - time * 0.09;
                phase += var * (sin(p1) + 0.5 * sin(p2));
            }
            float s = sin(phase);
            float c = cos(phase);
            float sharp = max(wp.waveCrestSharpness, 1.0);
            float a = max(abs(s), 1.0e-5);
            float prof = sign(s) * pow(a, sharp);
            float dprof = sharp * pow(a, sharp - 1.0) * c;
            h += Ai * prof;
            gParam += Ai * kSw * dprof * waveDir;
            disp += (Qi * Ai * c) * waveDir;
            jac += (-Qi * Ai * kSw * s) * outerProduct(waveDir, waveDir);
            domCrest = prof;
            domSlope = dprof;
        }
    } else {
        // ── Multi-scale analytic spectral Gerstner system ───────────────────
        int bandCount = clamp(wp.waveComponentCount, 1, WAVE_MAX_BANDS);
        bandCount = min(bandCount, octBudget);
        float peakLambda = max(wp.waveBandWavelength[0], 0.05);
        float globalAmp = amp * shoreScale;
        float groupStrength = clamp(wp.waveGrouping, 0.0, 1.0);
        float phaseVariation = clamp(wp.wavePhaseVariation, 0.0, 1.0);
        float baseSpread = clamp(wp.waveDirectionalSpread, 0.0, 1.5708);
        int quality = clamp(wp.simulationQuality, 0, 3);
        bool sideLobes = quality > 0;

        for (int i = 0; i < WAVE_MAX_BANDS; ++i) {
            if (i >= bandCount) break;
            float lambda = max(wp.waveBandWavelength[i], 0.05);
            float bandAmp = max(wp.waveBandAmplitude[i], 0.0) *
                            clamp(wp.waveBandWeight[i], 0.0, 2.0);
            if (bandAmp <= 0.0) continue;
            float ki = TWO_PI / lambda;
            float speed = wp.waveBandSpeed[i];
            if (speed <= 0.01) speed = sqrt(GRAVITY / max(ki, 1.0e-5));
            float oi = ki * speed;
            float specW = waterSpectrumBandWeight(wp.waveSpectrumModel, lambda,
                                                  peakLambda);
            float Ai0 = globalAmp * bandAmp * specW;
            float Qi = clamp(wp.waveBandSteepness[i], 0.0, 0.92);
            float dirOff = wp.waveBandDirectionOffset[i];
            vec2 dirMain = waterRotateDir(waveDir, dirOff);
            float spread = clamp(wp.waveBandSpread[i] +
                                 baseSpread * max(wp.waveWindSpreadInfluence, 0.0),
                                 0.0, 1.5708);

            // Wave-group envelope: slow spatial-temporal modulation.
            float env = 1.0;
            vec2 envGrad = vec2(0.0);
            if (groupStrength > 0.0) {
                vec2 gd = waterRotateDir(waveDir, 0.27 + 0.19 * float(i));
                float gp = dot(xyz.xz, gd) * 0.011 - time * 0.17 + float(i) * 1.3;
                float gp2 = dot(xyz.xz, waterRotateDir(gd, 0.9)) * 0.007
                          - time * 0.11 + float(i) * 2.1;
                float g1 = sin(gp);
                float g2 = sin(gp2);
                env = 1.0 + groupStrength * (0.32 * g1 + 0.14 * g2);
                envGrad = groupStrength * (0.32 * cos(gp) * gd * 0.011 +
                                           0.14 * cos(gp2) *
                                           waterRotateDir(gd, 0.9) * 0.007);
            }

            // Phase warp: deterministic irregularity without a second clock.
            float warp = 0.0;
            vec2 warpGrad = vec2(0.0);
            if (phaseVariation > 0.0) {
                float p1 = dot(xyz.xz, vec2(0.021, 0.013)) + time * 0.13 + float(i) * 1.7;
                float p2 = dot(xyz.xz, vec2(-0.031, 0.024)) - time * 0.09 + float(i) * 2.3;
                warp = phaseVariation * (sin(p1) + 0.5 * sin(p2));
                warpGrad = phaseVariation * (cos(p1) * vec2(0.021, 0.013) +
                                             0.5 * cos(p2) * vec2(-0.031, 0.024));
            }

            // Sub-components: main lobe + optional directional-spread pair.
            int subCount = (sideLobes && spread > 0.02 && quality >= 2) ? 3 : 1;
            for (int sub = 0; sub < 3; ++sub) {
                if (sub >= subCount) break;
                float subWeight = (subCount == 3) ? (sub == 0 ? 0.64 : 0.18) : 1.0;
                vec2 dir = dirMain;
                if (subCount == 3 && sub == 1)
                    dir = waterRotateDir(dirMain, spread * 0.85);
                else if (subCount == 3 && sub == 2)
                    dir = waterRotateDir(dirMain, -spread * 0.85);
                float phaseBase = dot(xyz.xz, dir);
                float phaseFw = ki * (abs(dot(dPosdx, dir)) +
                                      abs(dot(dPosdy, dir)));
                float aaFade = 1.0 - smoothstep(2.8, 5.6, phaseFw);
                if (aaFade <= 0.0) continue;
                float Ai = Ai0 * subWeight * env * aaFade;
                // Breaking crests sharpen/steepen: explicit crest profile
                // exponent widens with steepness for non-linear crests.
                float sharp = mix(1.0, max(wp.waveCrestSharpness, 1.0),
                                  0.35 + 0.65 * clamp(Qi, 0.0, 1.0));
                float phase = ki * phaseBase - oi * time +
                              wp.waveBandPhase[i] + warp +
                              (sub == 1 ? 0.6 : (sub == 2 ? -0.6 : 0.0));
                float s = sin(phase);
                float c = cos(phase);
                float a = max(abs(s), 1.0e-5);
                float prof = sign(s) * pow(a, sharp);
                float dprof = sharp * pow(a, sharp - 1.0) * c;
                vec2 phaseGrad = ki * dir + warpGrad;
                h += Ai * prof;
                gParam += Ai * dprof * phaseGrad;
                gParam += (envGrad * prof) * (Ai0 * subWeight * aaFade);
                // Gerstner horizontal pinch shares the envelope.
                disp += env * (Qi * Ai * c) * dir;
                jac += env * (-Qi * Ai * ki * s) * outerProduct(dir, dir);
                if (i == 0 && sub == 0) {
                    domCrest = prof;
                    domSlope = dprof;
                }
            }

            // Band steepness contribution for whitecap/breaking metrics.
            steepScore += clamp(Qi * bandAmp * specW, 0.0, 2.0);
        }

        // Cross-swell: an independent train rotated from the main direction.
        float crossRatio = clamp(wp.waveCrossSwellRatio, 0.0, 1.0);
        if (crossRatio > 0.005) {
            float lambda = max(wp.waveBandWavelength[0] * 0.68, 0.1);
            float ki = TWO_PI / lambda;
            float speed = max(wp.waveBandSpeed[0], 0.1) * 0.82;
            if (wp.waveBandSpeed[0] <= 0.01) speed = sqrt(GRAVITY / max(ki, 1.0e-5));
            float oi = ki * speed;
            vec2 dir = waterRotateDir(waveDir, wp.waveCrossSwellAngle);
            float phase = ki * dot(xyz.xz, dir) - oi * time + 2.17 +
                          phaseVariation * sin(dot(xyz.xz, vec2(0.027, -0.019)) +
                                               time * 0.10);
            float phaseFw = ki * (abs(dot(dPosdx, dir)) +
                                  abs(dot(dPosdy, dir)));
            float aaFade = 1.0 - smoothstep(2.8, 5.6, phaseFw);
            if (aaFade > 0.0) {
                float Ai = globalAmp * crossRatio * 0.62 * aaFade;
                float Qi = clamp(wp.waveBandSteepness[0], 0.0, 0.92);
                float s = sin(phase);
                float c = cos(phase);
                float sharp = max(wp.waveCrestSharpness, 1.0);
                float a = max(abs(s), 1.0e-5);
                float prof = sign(s) * pow(a, sharp);
                float dprof = sharp * pow(a, sharp - 1.0) * c;
                h += Ai * prof;
                gParam += Ai * dprof * ki * dir;
                disp += Qi * Ai * c * dir;
                jac += (-Qi * Ai * ki * s) * outerProduct(dir, dir);
            }
        }
    }

    // Exact parametric->surface Gerstner gradient: J^-T * d h/d x0.
    float det = jac[0][0] * jac[1][1] - jac[0][1] * jac[1][0];
    float detSafe = (abs(det) < 1.0e-4) ? 1.0e-4 : det;
    vec2 g = vec2(jac[1][1] * gParam.x - jac[0][1] * gParam.y,
                  -jac[1][0] * gParam.x + jac[0][0] * gParam.y) / detSafe;

    // Final shoreline state from the evaluated crest/slope (breaking curl and
    // whitewater probability stay coherent with the surface field).
    WaterShoreState shore = waterShoreState(wp, depth, waveDir, domCrest,
                                            domSlope, time, xyz);
    float curl = waterBreakingCurl(domCrest, domSlope, shore.breaking);
    float breakScale = mix(1.0, 0.88, shore.breaking);
    h *= breakScale;
    g *= breakScale;

    f.height = h;
    f.grad = vec3(g.x, 0.0, g.y);
    f.disp = disp;
    f.swell = curl;
    f.swellSlope = domSlope;
    f.breaking = shore.breaking;
    f.steepness = clamp(steepScore + abs(det - 1.0), 0.0, 4.0);
    f.calmMask = 1.0;
    // Raw whitewater probability: offshore whitecaps from steepness, surf
    // breaking near shore. WaterFoam adds noise/decay and final lighting.
    float whitecap = 0.0;
    if (wp.enableFoam && wp.foamWhitecapStrength > 0.0) {
        float wc = smoothstep(wp.foamWhitecapThreshold,
                              wp.foamWhitecapThreshold + 0.35,
                              f.steepness * 0.6 + abs(domCrest) * 0.35);
        whitecap = wc * wp.foamWhitecapStrength;
    }
    f.foam = clamp(max(whitecap, shore.breaking * wp.foamBreakingStrength), 0.0, 1.0);
    f.contact = withFoam ? clamp(shore.runup, 0.0, 1.0) : 0.0;
    return f;
}

// Per-pixel FBM ripple detail for the shading normal (and displaced normal).
// Shared by the octree ray-marched water path and atmospheric SDF water.
vec3 waterRippleNormal(vec3 normal, vec3 baseN, vec3 basePos, vec2 waveDir,
                       float time, WaterParamsNamed wp, float detail) {
    vec3 n = normalize(normal);
    float rippleIntensity = clamp(wp.surfaceRippleIntensity, 0.0, 4.0);
    float detailScale = mix(1.0, clamp(wp.smallWaveDetail, 0.0, 3.0), 0.35);
    float rippleHeight = max(wp.rippleHeight, 0.0) * rippleIntensity
                       * clamp(wp.waveSteepness, 0.0, 1.0) * detail * detailScale;
    if (!(rippleHeight > 0.0) || !(wp.noiseScale > 0.0)) return n;

    vec3 up = abs(baseN.y) < 0.999 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(up, baseN));
    vec3 B = cross(baseN, T);

    float rippleScale = max(wp.surfaceRippleScale, 0.05);
    int octaves = clamp(int(max(wp.simulationQuality, 0)) + 1, 2, 5);
    vec3 drift = vec3(waveDir.x, 0.0, waveDir.y) * (wp.waveSpeed * time);
    vec4 g = fbmGrad4D(vec4((basePos - drift) * (wp.noiseScale * rippleScale),
                            time * wp.noiseTimeSpeed),
                       octaves, wp.noisePersistence, wp.noiseLacunarity);
    vec3 rg = vec3(g.y, 0.0, g.w) * (wp.noiseScale * rippleScale);
    n = normalize(n - dot(rg, T) * rippleHeight * T
                    - dot(rg, B) * rippleHeight * B);
    // Also fold the finest spectral band into the normal for wind chop.
    if (wp.waveSpectrumModel > 0 && wp.waveComponentCount >= 4) {
        float lambda = max(wp.waveBandWavelength[3], 0.05);
        float k = 6.28318530718 / lambda;
        float omega = k * max(wp.waveBandSpeed[3], 0.2);
        float ph = k * dot(basePos.xz, waveDir) - omega * time +
                   wp.waveBandPhase[3];
        float amp = wp.waveBandAmplitude[3] * wp.waveAmplitudeMeters *
                    detail * 0.35;
        vec3 dg = waveDir.x * cos(ph) * k * amp * vec3(1.0, 0.0, 0.0) +
                  waveDir.y * cos(ph) * k * amp * vec3(0.0, 0.0, 1.0);
        n = normalize(n - dg + dot(dg, baseN) * baseN);
    }
    if (!(dot(n, n) > 0.25)) n = normalize(baseN);
    return n;
}

#endif // GERSTNER_GLSL
