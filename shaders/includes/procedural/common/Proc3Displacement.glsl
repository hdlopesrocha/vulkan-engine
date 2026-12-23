#ifndef PROC3_DISPLACEMENT_GLSL
#define PROC3_DISPLACEMENT_GLSL

// Continuous 3D coordinate controls and multi-scale asymmetric true-SDF
// displacement shared by geometry, normals, shading, the Lab and the
// generator preview path.
//
// The fixed 288-byte profile record stores the controls in its reserved
// fields (no layout change):
//   lipParams.z    signed coordinate frequency (positive world, negative local)
//   lipParams.w    packed 24-bit displacement control word
//   cellOffset.xyz material-local coordinate origin (metres)
//   cellOffset.w   material-local yaw rotation (radians)
// Coordinates are always continuous functions of world position; world mode is
// q = p * worldScale * |frequency|, local mode is
// q = R_y(yaw) * (p - origin) * worldScale * |frequency|. Rotation is
// orthogonal, so the Lipschitz scale is uniform.

#include "Proc3SubtypeDetail.glsl"

const float PROC3_DETAIL_AMPLITUDE = 0.24;

struct Proc3CoordinateControls {
    float frequency;
    bool local;
    vec3 origin;
    float yaw;
};

struct Proc3DisplacementControlsGpu {
    float positiveGain;
    float negativeGain;
    float strength;
    float detailScale;
    float noiseIntensity;
    float influence;
    int scales;
};

float proc3CoordinateFrequencyField(float signedZ) {
    return (abs(signedZ) > 1.0e-5)
        ? clamp(abs(signedZ), 0.05, 32.0) : 1.0;
}

bool proc3CoordinateLocalField(float signedZ) { return signedZ < -1.0e-5; }

Proc3CoordinateControls proc3DecodeCoordinate(
        const ProceduralTextureParamsGpu p) {
    Proc3CoordinateControls c;
    const float z = p.lipParams.z;
    c.frequency = proc3CoordinateFrequencyField(z);
    c.local = proc3CoordinateLocalField(z);
    c.origin = c.local ? p.cellOffset.xyz : vec3(0.0);
    c.yaw = c.local ? p.cellOffset.w : 0.0;
    return c;
}

float proc3CoordinateFrequency(const ProceduralTextureParamsGpu p) {
    return proc3CoordinateFrequencyField(p.lipParams.z);
}

vec3 proc3RotateY(vec3 v, float yaw) {
    const float c = cos(yaw);
    const float s = sin(yaw);
    return vec3(c * v.x + s * v.z, v.y, -s * v.x + c * v.z);
}

// Field-direct transforms avoid copying the 288-byte profile record through
// the hot geometry loop.
vec3 proc3CoordinateTransformFields(float signedZ, vec3 origin, float yaw,
                                    vec3 worldPos, float baseWorldScale) {
    const bool local = proc3CoordinateLocalField(signedZ);
    const float freq = proc3CoordinateFrequencyField(signedZ);
    vec3 v = local ? (worldPos - origin) : worldPos;
    if (local) v = proc3RotateY(v, yaw);
    return v * (max(baseWorldScale, 1.0e-6) * freq);
}

vec3 proc3CoordinateDirectionFields(float signedZ, float yaw,
                                    vec3 worldDir, float baseWorldScale) {
    const bool local = proc3CoordinateLocalField(signedZ);
    const float freq = proc3CoordinateFrequencyField(signedZ);
    vec3 v = local ? proc3RotateY(worldDir, yaw) : worldDir;
    return v * (max(baseWorldScale, 1.0e-6) * freq);
}

float proc3CoordinateWorldScaleField(float signedZ, float baseWorldScale) {
    return max(baseWorldScale, 1.0e-6) *
           proc3CoordinateFrequencyField(signedZ);
}

// Transform a world position at the given base world frequency (the existing
// UV-scale-derived isotropic tiling density) into the continuous 3D material
// coordinate including the profile coordinate frequency and optional local
// rigid frame.
vec3 proc3CoordinateTransform(const ProceduralTextureParamsGpu p,
                              vec3 worldPos, float baseWorldScale) {
    return proc3CoordinateTransformFields(p.lipParams.z, p.cellOffset.xyz,
                                          p.cellOffset.w, worldPos,
                                          baseWorldScale);
}

// Direction transform matching proc3CoordinateTransform; used by cell-boundary
// distance clamps and debug walks.
vec3 proc3CoordinateDirection(const ProceduralTextureParamsGpu p,
                              vec3 worldDir, float baseWorldScale) {
    return proc3CoordinateDirectionFields(p.lipParams.z, p.cellOffset.w,
                                          worldDir, baseWorldScale);
}

// World frequency multiplier implied by coordinate controls.
float proc3CoordinateWorldScale(const ProceduralTextureParamsGpu p,
                                float baseWorldScale) {
    return proc3CoordinateWorldScaleField(p.lipParams.z, baseWorldScale);
}

Proc3DisplacementControlsGpu proc3DecodeDisplacement(
        const ProceduralTextureParamsGpu p) {
    Proc3DisplacementControlsGpu d;
    const uint word = uint(max(p.lipParams.w, 0.0) + 0.5);
    if (word == 0u) {
        // Legacy serialized profile defaults: standard single-scale,
        // symmetric displacement with no extra detail wave.
        d.positiveGain = 1.0;
        d.negativeGain = 1.0;
        d.strength = 1.0;
        d.detailScale = 1.0;
        d.noiseIntensity = 0.0;
        d.influence = 0.0;
        d.scales = 1;
        return d;
    }
    d.positiveGain = float(word & 15u) / 7.5;
    d.negativeGain = float((word >> 4u) & 15u) / 7.5;
    d.strength = float((word >> 8u) & 15u) / 10.0;
    d.detailScale = exp2((float((word >> 12u) & 15u) - 8.0) * 0.25);
    d.noiseIntensity = float((word >> 16u) & 15u) / 15.0;
    const uint si = (word >> 20u) & 15u;
    d.scales = int(si & 3u) + 1;
    d.influence = float((si >> 2u) & 3u) / 3.0;
    return d;
}

float proc3DisplacementInfluence(const ProceduralTextureParamsGpu p) {
    return clamp(proc3DecodeDisplacement(p).influence, 0.0, 1.0);
}

float proc3AsymmetricGain(float r, float positiveGain, float negativeGain) {
    return (r >= 0.0) ? r * positiveGain : r * negativeGain;
}

// Integer detail frequencies derived from the existing profile scale controls
// and the displacement detail-scale multiplier. Frequencies are rounded to
// integers so every wave wraps exactly at the tile boundary.
float proc3DetailFreq(const ProceduralTextureParamsGpu p, int layer,
                      float detailScale) {
    float base;
    if (layer == 0) {
        base = max(2.0, floor(p.extraA.x * 1.5 + 0.5));
    } else if (layer == 1) {
        base = max(2.0, floor(p.shapeB.x * 0.5 + 0.5));
    } else if (layer == 2) {
        base = max(2.0, floor(p.shapeB.x + 0.5));
    } else {
        base = max(2.0, floor(p.shapeC.x * 0.35 + 0.5));
    }
    return clamp(floor(base * detailScale + 0.5), 2.0, 64.0);
}

float proc3DetailWeight(const ProceduralTextureParamsGpu p, int layer) {
    const float micro = clamp(p.surfaceB.y, 0.0, 1.0);
    const float pore = clamp(p.shapeC.y, 0.0, 1.0);
    if (layer == 0) return 0.42;
    if (layer == 1) return 0.28;
    if (layer == 2) return 0.18 * (0.50 + 0.50 * micro);
    return 0.12 * (0.35 + 0.65 * micro) * (0.50 + 0.50 * pore);
}

// Normalized multi-scale detail field in approximately [-0.8, 0.8].
float proc3DetailHeight(const ProceduralTextureParamsGpu p,
                        Proc3DisplacementControlsGpu d,
                        vec3 q, float seed) {
    const float ds = clamp(d.detailScale, 0.25, 3.36);
    const float f0 = proc3DetailFreq(p, 0, ds);
    const float f1 = proc3DetailFreq(p, 1, ds);
    const float f2 = proc3DetailFreq(p, 2, ds);
    const float f3 = proc3DetailFreq(p, 3, ds);
    const float f0y = max(2.0, floor(f0 * 0.5 + 0.5));
    const float f2y = max(2.0, floor(f2 * 0.72 + 0.5));
    const float s = float(p.header.w % 100000u) + seed;
    const float w0 = proc3DetailWeight(p, 0);
    const float w1 = proc3DetailWeight(p, 1);
    const float w2 = proc3DetailWeight(p, 2);
    const float w3 = proc3DetailWeight(p, 3);
    float h = w0 * proc3Wave(q, vec3(f0, f0y, f0), s + 101.0);
    float wsum = w0;
    if (d.scales > 1) {
        h += w1 * proc3Wave1(q, f1, s + 103.0);
        wsum += w1;
    }
    if (d.scales > 2) {
        h += w2 * proc3Wave(q, vec3(f2, f2y, f2), s + 105.0);
        wsum += w2;
    }
    if (d.scales > 3) {
        h += w3 * proc3Wave1(q, f3, s + 107.0);
        wsum += w3;
    }
    const float generic = h / max(wsum, 1.0e-4);
    const float subtype = proc3SubtypeDetailHeight(p, q, seed + 17.0);
    return clamp(0.62 * generic + 0.55 * subtype, -1.0, 1.0);
}

// Conservative q-space gradient bound of proc3DetailHeight.
float proc3DetailHeightLipschitzQ(const ProceduralTextureParamsGpu p,
                                  Proc3DisplacementControlsGpu d) {
    const float ds = clamp(d.detailScale, 0.25, 3.36);
    const float f0 = proc3DetailFreq(p, 0, ds);
    const float f1 = proc3DetailFreq(p, 1, ds);
    const float f2 = proc3DetailFreq(p, 2, ds);
    const float f3 = proc3DetailFreq(p, 3, ds);
    const float f0y = max(2.0, floor(f0 * 0.5 + 0.5));
    const float f2y = max(2.0, floor(f2 * 0.72 + 0.5));
    const float w0 = proc3DetailWeight(p, 0);
    const float w1 = proc3DetailWeight(p, 1);
    const float w2 = proc3DetailWeight(p, 2);
    const float w3 = proc3DetailWeight(p, 3);
    float l = w0 * procLipWave3(vec3(f0, f0y, f0));
    float wsum = w0;
    if (d.scales > 1) {
        l += w1 * procLipWave1(f1);
        wsum += w1;
    }
    if (d.scales > 2) {
        l += w2 * procLipWave3(vec3(f2, f2y, f2));
        wsum += w2;
    }
    if (d.scales > 3) {
        l += w3 * procLipWave1(f3);
        wsum += w3;
    }
    const float genericBound = l / max(wsum, 1.0e-4);
    const float subtypeBound = proc3SubtypeDetailLipschitzQ(p);
    return 0.62 * genericBound + 0.55 * subtypeBound;
}

// World-metre detail displacement (positive/negative gains do not apply to
// the noise term, which is symmetric around the material surface).
float proc3DetailDisplacementMeters(const ProceduralTextureParamsGpu p,
                                    vec3 q, float reliefMeters, float seed) {
    const Proc3DisplacementControlsGpu d = proc3DecodeDisplacement(p);
    if (d.strength <= 1.0e-4 || d.noiseIntensity <= 1.0e-4 ||
        reliefMeters <= 1.0e-6) return 0.0;
    return proc3DetailHeight(p, d, q, seed) * reliefMeters * d.strength *
           d.noiseIntensity * PROC3_DETAIL_AMPLITUDE;
}

// Full scalar surface shift for a signed material field sd (tile units):
// asymmetric structural relief + multi-scale detail, in world metres.
float proc3ShiftFromSignedRelief(const ProceduralTextureParamsGpu p, vec3 q,
                                 float sd, float reliefMeters, float seed) {
    const Proc3DisplacementControlsGpu d = proc3DecodeDisplacement(p);
    if (d.strength <= 1.0e-4 || reliefMeters <= 1.0e-6) return 0.0;
    const float r = clamp(-sd * 1.65, -1.0, 1.0);
    const float asym = proc3AsymmetricGain(r, d.positiveGain, d.negativeGain);
    float h = asym * reliefMeters * d.strength;
    if (d.noiseIntensity > 1.0e-4) {
        h += proc3DetailHeight(p, d, q, seed) * reliefMeters * d.strength *
             d.noiseIntensity * PROC3_DETAIL_AMPLITUDE;
    }
    return h;
}

// World-space Lipschitz bound of proc3ShiftFromSignedRelief for the profile's
// coordinate frequency and base world scale (worldScale = ws * coordFreq).
float proc3ShiftLipschitzWorld(const ProceduralTextureParamsGpu p,
                               float reliefMeters, float worldScale) {
    const Proc3DisplacementControlsGpu d = proc3DecodeDisplacement(p);
    if (d.strength <= 1.0e-4 || reliefMeters <= 1.0e-6) return 0.0;
    const float Lq = max(p.lipParams.x, 1.0e-4);
    const float gain = max(max(d.positiveGain, d.negativeGain), 0.0);
    const float Lstruct = 1.65 * abs(reliefMeters) * d.strength * gain * Lq;
    float Ldetail = 0.0;
    if (d.noiseIntensity > 1.0e-4) {
        Ldetail = abs(reliefMeters) * d.strength * d.noiseIntensity *
                  PROC3_DETAIL_AMPLITUDE *
                  proc3DetailHeightLipschitzQ(p, d);
    }
    return (Lstruct + Ldetail) * max(worldScale, 1.0e-6);
}

// Conservative maximum |h| in metres for the scalar shift path.
float proc3ShiftMaxAbs(const ProceduralTextureParamsGpu p,
                       float reliefMeters) {
    const Proc3DisplacementControlsGpu d = proc3DecodeDisplacement(p);
    if (d.strength <= 1.0e-4 || reliefMeters <= 1.0e-6) return 0.0;
    const float gain = max(max(d.positiveGain, d.negativeGain), 0.0);
    // proc3DetailHeight() is clamped to [-1,1]; use the full worst-case
    // amplitude so the max bound is strictly conservative.
    const float detailMax = d.noiseIntensity * PROC3_DETAIL_AMPLITUDE;
    return abs(reliefMeters) * d.strength * (gain + detailMax);
}

// Conservative maximum |h_detail| in metres for the CSG surface detail.
float proc3DetailMaxAbs(const ProceduralTextureParamsGpu p,
                        float reliefMeters) {
    const Proc3DisplacementControlsGpu d = proc3DecodeDisplacement(p);
    if (d.strength <= 1.0e-4 || reliefMeters <= 1.0e-6) return 0.0;
    return abs(reliefMeters) * d.strength * d.noiseIntensity *
           PROC3_DETAIL_AMPLITUDE;
}

float proc3DetailLipschitzWorld(const ProceduralTextureParamsGpu p,
                                float reliefMeters, float worldScale) {
    const Proc3DisplacementControlsGpu d = proc3DecodeDisplacement(p);
    if (d.strength <= 1.0e-4 || reliefMeters <= 1.0e-6 ||
        d.noiseIntensity <= 1.0e-4) return 0.0;
    return abs(reliefMeters) * d.strength * d.noiseIntensity *
           PROC3_DETAIL_AMPLITUDE *
           proc3DetailHeightLipschitzQ(p, d) *
           max(worldScale, 1.0e-6);
}

#endif // PROC3_DISPLACEMENT_GLSL
