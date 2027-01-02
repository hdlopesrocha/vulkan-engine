#ifndef OCTREE_RAYMARCH_DYNAMIC_SHADE_GLSL
#define OCTREE_RAYMARCH_DYNAMIC_SHADE_GLSL

#include "../lighting/SceneLighting.glsl"
#include "../weather/SkyView.glsl"
#include "../weather/Clouds.glsl"
#include "../weather/AtmosphereLut.glsl"

// Shading for dynamic SDF bodies (brick wall/fragments, projectile sphere,
// debris). Shares the scene UBO lights and the octree SDF shadow march: the
// solidShadowTraceRange call inside the lighting loop also adds dynamic SDF
// occlusion, so fragments cast shadows on the octree floor, on each other and
// receive them from the rest of the scene. The metal projectile traces a
// secondary dynamic-SDF reflection ray before falling back to the procedural
// sky environment.

// Henyey-Greenstein phase for light scattering through airborne dust puffs.
float rmDynDustPhase(float cosTheta, float g) {
    float g2 = g * g;
    float denom = max(1.0 + g2 - 2.0 * g * cosTheta, 1.0e-4);
    return (1.0 - g2) / (4.0 * 3.14159265 * denom * sqrt(denom));
}

// ── Parameter-driven procedural skin sidecar helpers ────────────────────
// Layout mirrors CharacterSkinGpuSidecar.hpp (version 3): 8 header vec4,
// 36*4 region vec4 and 20*3 nail-frame vec4 = 212-word legacy prefix, followed
// by 2 global pigmentation words and 36*2 regional pigmentation words = 286
// vec4 words (4,576 bytes). The body's previously unused cutMax.z stores the
// sidecar word offset; the 192 B body record is unchanged. Legacy sidecar
// versions 1.5..2.5 decode the 212-word prefix only (version-dependent
// bounds), never treating absent extension words as version-3 data.
const int RM_CHAR_SKIN_HEADER_WORDS = 8;
const int RM_CHAR_SKIN_REGION_OFFSET = 8;
const int RM_CHAR_SKIN_REGION_WORDS = 4;
const int RM_CHAR_SKIN_NAIL_OFFSET = 152;
const int RM_CHAR_SKIN_LEGACY_WORDS = 212;
const int RM_CHAR_SKIN_PIG_HEADER_OFFSET = 212;
const int RM_CHAR_SKIN_PIG_REGION_OFFSET = 214;
const int RM_CHAR_SKIN_PIG_REGION_WORDS = 2;
const int RM_CHAR_SKIN_TOTAL_WORDS = 286;

struct RmCharSkinData {
    vec4 regA;   // roughness, pore size, wrinkle, sss
    vec4 regB;   // oiliness, legacy melanin, thicknessMm, wrinkleDriver
    vec4 regC;   // poreFrequency, poreIntensity, microNormal, fineDetail
    vec4 regD;   // macroColour, follicle, freckle, reserved
    vec4 globA;  // legacy melanin, roughness, poreSize, sssStrength
    vec4 globB;  // oiliness, wrinkleDepth, epidermis, dermis
    vec4 globC;  // elasticity, tension, reserved, inspectionMode
    vec4 globD;  // poreFrequency, poreIntensity, microNormal, fineDetail
    vec4 globE;  // macroColour, follicle, freckle, reserved
    vec4 nailRoughness; // leftHand, rightHand, leftFoot, rightFoot
    vec4 nailLunula;    // leftHand, rightHand, leftFoot, rightFoot
    vec4 pigGlobalA;    // modelEnabled, eumelanin, pheomelanin, oxyHb
    vec4 pigGlobalB;    // deoxyHb, carotenoid, reserved, reserved
    vec4 regPigA;       // effective eumelanin, pheomelanin, oxyHb, deoxyHb
    vec4 regPigB;       // effective carotenoid, reserved, reserved, reserved
};

uint rmCharSkinHash3(ivec3 c, uint seed) {
    uint h = seed;
    h ^= uint(c.x) * 0x8da6b343u;
    h ^= uint(c.y) * 0xd8163841u;
    h ^= uint(c.z) * 0xcb1ab31fu;
    h ^= h >> 16u;
    h *= 0x7feb352du;
    h ^= h >> 15u;
    h *= 0x846ca68bu;
    h ^= h >> 16u;
    return h;
}

float rmCharSkinHash01(ivec3 c, uint seed) {
    return float(rmCharSkinHash3(c, seed) & 0x00FFFFFFu) / 16777215.0;
}

// Coherent trilinear value noise returning (value, d/dx, d/dy, d/dz) in
// noise coordinates. The analytic derivatives avoid extra taps and give
// stable camera-independent micro normals without grid/sinusoidal banding.
vec4 rmCharSkinNoiseGrad(vec3 p, uint seed) {
    vec3 fl = floor(p);
    ivec3 i = ivec3(fl);
    vec3 f = p - fl;
    vec3 f2 = f * f;
    vec3 f3 = f2 * f;
    vec3 u = f3 * (f * (f * 6.0 - 15.0) + 10.0);
    vec3 du = 30.0 * f2 * (f * (f - 2.0) + 1.0);
    const ivec3 o000 = ivec3(0, 0, 0);
    const ivec3 o100 = ivec3(1, 0, 0);
    const ivec3 o010 = ivec3(0, 1, 0);
    const ivec3 o110 = ivec3(1, 1, 0);
    const ivec3 o001 = ivec3(0, 0, 1);
    const ivec3 o101 = ivec3(1, 0, 1);
    const ivec3 o011 = ivec3(0, 1, 1);
    const ivec3 o111 = ivec3(1, 1, 1);
    const float n000 = rmCharSkinHash01(i + o000, seed);
    const float n100 = rmCharSkinHash01(i + o100, seed);
    const float n010 = rmCharSkinHash01(i + o010, seed);
    const float n110 = rmCharSkinHash01(i + o110, seed);
    const float n001 = rmCharSkinHash01(i + o001, seed);
    const float n101 = rmCharSkinHash01(i + o101, seed);
    const float n011 = rmCharSkinHash01(i + o011, seed);
    const float n111 = rmCharSkinHash01(i + o111, seed);
    const float nx00 = mix(n000, n100, u.x);
    const float nx10 = mix(n010, n110, u.x);
    const float nx01 = mix(n001, n101, u.x);
    const float nx11 = mix(n011, n111, u.x);
    const float nxy0 = mix(nx00, nx10, u.y);
    const float nxy1 = mix(nx01, nx11, u.y);
    const float value = mix(nxy0, nxy1, u.z);
    const float dx = mix(mix(n100 - n000, n110 - n010, u.y),
                         mix(n101 - n001, n111 - n011, u.y), u.z) * du.x;
    const float dy = mix(mix(n010 - n000, n110 - n100, u.x),
                         mix(n011 - n001, n111 - n101, u.x), u.z) * du.y;
    const float dz = mix(mix(n001 - n000, n101 - n100, u.x),
                         mix(n011 - n010, n111 - n110, u.x), u.y) * du.z;
    return vec4(value * 2.0 - 1.0, dx * 2.0, dy * 2.0, dz * 2.0);
}

// Deterministic jittered 3D cellular (Worley F1) distance field. Returns the
// nearest feature-point distance in cell units, the per-cell random value and
// the radial direction from the feature point toward the sample. Used for
// round, irregularly placed pores and sparse follicular openings; the cell
// lattice is domain-warped and rotated in the skin branch so no visible grid
// or hash-cell block pattern survives.
float rmCharSkinWorley(vec3 p, out float cellRand, out vec3 radial) {
    const ivec3 base = ivec3(floor(p));
    const vec3 f = p - vec3(base);
    float best = 1.0e9;
    vec3 bestDelta = vec3(0.0, 1.0, 0.0);
    float bestRand = 0.0;
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                const ivec3 cell = base + ivec3(x, y, z);
                const uint h = rmCharSkinHash3(cell, 0x6a09e667u);
                const vec3 jitter = vec3(
                    float(h & 0xFFu),
                    float((h >> 8u) & 0xFFu),
                    float((h >> 16u) & 0xFFu)) * (1.0 / 255.0);
                const vec3 point = vec3(float(x), float(y), float(z)) +
                                   0.15 + 0.70 * jitter;
                const vec3 delta = point - f;
                const float d2 = dot(delta, delta);
                if (d2 < best) {
                    best = d2;
                    bestDelta = delta;
                    bestRand = float((h >> 24u) & 0xFFu) * (1.0 / 255.0);
                }
            }
        }
    }
    const float dist = sqrt(max(best, 1.0e-9));
    radial = -bestDelta / dist;
    cellRand = bestRand;
    return dist;
}

bool rmCharSkinRead(uint idx, uint region, out RmCharSkinData d) {
    d.regA = vec4(1.0, 1.0, 1.0, 1.0);
    d.regB = vec4(1.0, 1.0, 1.40, 0.0);
    d.regC = vec4(1.0, 1.0, 1.0, 1.0);
    d.regD = vec4(1.0, 1.0, 1.0, 0.0);
    d.globA = vec4(0.35, 0.45, 0.50, 0.45);
    d.globB = vec4(0.35, 0.35, 0.08, 1.40);
    d.globC = vec4(0.55, 0.50, 0.0, 0.0);
    d.globD = vec4(0.50, 0.55, 0.55, 0.50);
    d.globE = vec4(0.45, 0.40, 0.25, 0.0);
    d.nailRoughness = vec4(0.35, 0.35, 0.35, 0.35);
    d.nailLunula = vec4(0.50, 0.50, 0.50, 0.50);
    d.pigGlobalA = vec4(0.0, 0.12, 0.07, 0.45);
    d.pigGlobalB = vec4(0.25, 0.22, 0.0, 0.0);
    d.regPigA = vec4(0.12, 0.07, 0.45, 0.25);
    d.regPigB = vec4(0.22, 0.0, 0.0, 0.0);
    if (idx >= min(rmDynParams.x, 2048u)) return false;
    DynamicSdfBody b = rmDynBodies[idx];
    const uint base = uint(b.cutMax.z + 0.5);
    if (base == 0u) return false;
    const float version = rmCharWords[base].x;
    if (version < 1.5 || version > 3.5) return false;
    const bool version3 = version > 2.5;
    const uint required = version3 ? uint(RM_CHAR_SKIN_TOTAL_WORDS)
                                   : uint(RM_CHAR_SKIN_LEGACY_WORDS);
    if (rmDynParams.z < base + required) return false;
    const uint regionCount = uint(rmCharWords[base].y + 0.5);
    if (regionCount != 36u) return false;
    d.globA = rmCharWords[base + 1u];
    d.globB = rmCharWords[base + 2u];
    d.globC = rmCharWords[base + 3u];
    d.globD = rmCharWords[base + 4u];
    d.globE = rmCharWords[base + 5u];
    d.nailRoughness = rmCharWords[base + 6u];
    d.nailLunula = rmCharWords[base + 7u];
    const uint r = min(region, regionCount - 1u);
    const uint w = base + uint(RM_CHAR_SKIN_REGION_OFFSET) +
                   r * uint(RM_CHAR_SKIN_REGION_WORDS);
    d.regA = rmCharWords[w + 0u];
    d.regB = rmCharWords[w + 1u];
    d.regC = rmCharWords[w + 2u];
    d.regD = rmCharWords[w + 3u];
    if (version3) {
        d.pigGlobalA = rmCharWords[base + uint(RM_CHAR_SKIN_PIG_HEADER_OFFSET)];
        d.pigGlobalB = rmCharWords[base + uint(RM_CHAR_SKIN_PIG_HEADER_OFFSET) + 1u];
        const uint pw = base + uint(RM_CHAR_SKIN_PIG_REGION_OFFSET) +
                        r * uint(RM_CHAR_SKIN_PIG_REGION_WORDS);
        d.regPigA = rmCharWords[pw + 0u];
        d.regPigB = rmCharWords[pw + 1u];
    } else {
        // Legacy v1/v2 212-word prefix: explicit legacy palette path and
        // neutral pigmentation diagnostics, never misread extension words.
        d.pigGlobalA.x = 0.0;
        d.regPigA = vec4(d.regB.y, 0.0, 0.0, 0.0);
        d.regPigB = vec4(0.0, 0.0, 0.0, 0.0);
    }
    return true;
}

bool rmCharSkinNailFrame(uint idx, uint frame, out vec4 n0, out vec4 n1,
                         out vec4 n2) {
    n0 = vec4(0.0);
    n1 = vec4(0.0, 0.0, 1.0, 0.0);
    n2 = vec4(0.0, 1.0, 0.0, 0.0);
    if (frame >= 20u || idx >= min(rmDynParams.x, 2048u)) return false;
    DynamicSdfBody b = rmDynBodies[idx];
    const uint base = uint(b.cutMax.z + 0.5);
    if (base == 0u) return false;
    const float version = rmCharWords[base].x;
    if (version < 1.5 || version > 3.5) return false;
    const uint required = version > 2.5 ? uint(RM_CHAR_SKIN_TOTAL_WORDS)
                                        : uint(RM_CHAR_SKIN_LEGACY_WORDS);
    if (rmDynParams.z < base + required) return false;
    if (uint(rmCharWords[base].z + 0.5) != 20u) return false;
    const uint w = base + uint(RM_CHAR_SKIN_NAIL_OFFSET) + frame * 3u;
    n0 = rmCharWords[w];
    n1 = rmCharWords[w + 1u];
    n2 = rmCharWords[w + 2u];
    return n0.w > 1.0e-5;
}

// Reduced-basis dermatological optical response mirrored from
// SkinOpticalModel.cpp (450, 500, 550, 600, 650 nm; CIE 1931/D65 -> linear
// sRGB). Relative optical gains for normalised artistic controls, not molar
// concentrations. Reads only enabled controls; no per-pixel wavelength loops
// beyond the fixed five-band basis.
vec3 rmCharSkinOpticalColor(vec4 regPigA, vec4 regPigB, float epidermisMm,
                            float dermisMm, float totalThicknessMm,
                            float freckleLoad, float palmMask,
                            float vascularMask, float macroWave,
                            float microWave) {
    // Fixed five-band basis (450, 500, 550, 600, 650 nm), fully unrolled into
    // two vector groups (3+2 bands) so the large octree shading pipeline gets
    // two vector sqrts rather than local arrays, loops or five scalar calls.
    // Constants mirror SkinOpticalModel.cpp.
    float e = clamp(regPigA.x, 0.0, 1.5);
    float p = clamp(regPigA.y, 0.0, 1.5);
    float o = clamp(regPigA.z, 0.0, 1.5);
    float d = clamp(regPigA.w, 0.0, 1.5);
    float c = clamp(regPigB.x, 0.0, 1.5);
    const float palm = clamp(palmMask, 0.0, 1.0);
    const float vascular = clamp(vascularMask, 0.0, 1.0);
    const float macro = clamp(macroWave, -1.0, 1.0);
    const float micro = clamp(microWave, -1.0, 1.0);
    const float epi = clamp(epidermisMm, 0.02, 0.30);
    const float derm = clamp(dermisMm, 0.4, 4.0);
    const float total = clamp(totalThicknessMm, 0.1, 12.0);
    const float thickScale = clamp(
        total / max((epi + derm) * 0.925, 0.05), 0.35, 2.5);
    const float pathE = clamp(epi / 0.08 * thickScale, 0.25, 4.0);
    const float pathD = clamp(derm / 1.40 * thickScale, 0.25, 4.0);
    e = max(0.0, e + clamp(freckleLoad, 0.0, 1.0) * 0.35) *
        (1.0 - 0.25 * palm) * (1.0 + 0.04 * macro);
    p = p * (1.0 - 0.25 * palm) * (1.0 + 0.03 * macro);
    o = o * (1.0 + 0.10 * vascular) * (1.0 + 0.05 * macro);
    d = d * (1.0 + 0.08 * vascular) * (1.0 + 0.05 * macro);
    c = c * (1.0 - 0.08 * palm) * (1.0 + 0.02 * macro);
    const float baseK = 0.12 * (1.0 + 0.15 * palm) *
                        (1.0 + 0.06 * macro) * (1.0 + 0.025 * micro);
    const float scatterScale = 1.40 * (1.0 + 0.25 * palm);
    const float eK = 4.80 * pathE * e;
    const float pK = 4.80 * pathE * p * 0.9045167;
    const float oK = 1.50 * pathD * o * 0.8053621;
    const float dK = 1.50 * pathD * d;
    const float cK = 0.70 * pathE * c;
    const vec3 eumA = vec3(1.3231298, 1.0, 0.7557837);
    const vec3 pheoA = vec3(1.5449631, 1.0, 0.6472647);
    const vec3 oxyA = vec3(1.4602938, 0.4866282, 1.0);
    const vec3 deoxyA = vec3(1.9338725, 0.3905864, 1.0);
    const vec3 carA = vec3(1.0, 0.2354867, 0.0098702);
    const vec3 scatterA = vec3(1.7111111, 1.54, 1.4);
    const vec3 aA = max(
        (baseK + eK * eumA + pK * pheoA + oK * oxyA +
         dK * deoxyA + cK * carA) / (scatterScale * scatterA), 0.0);
    const vec3 rA = clamp(1.0 + aA - sqrt(aA * aA + 2.0 * aA), 0.0, 1.0);
    const vec2 eumB = vec2(0.5712091, 0.4317105);
    const vec2 pheoB = vec2(0.4189516, 0.2711725);
    const vec2 oxyB = vec2(0.0743909, 0.0085550);
    const vec2 deoxyB = vec2(0.2747922, 0.0702112);
    const vec2 carB = vec2(0.0052920, 0.0039942);
    const vec2 scatterB = vec2(1.2831169, 1.1846154);
    const vec2 aB = max(
        (baseK + eK * eumB + pK * pheoB + oK * oxyB +
         dK * deoxyB + cK * carB) / (scatterScale * scatterB), 0.0);
    const vec2 rB = clamp(1.0 + aB - sqrt(aB * aB + 2.0 * aB), 0.0, 1.0);
    vec3 rgb = vec3(0.04117386, -0.06161750, 0.89244281) * rA.x;
    rgb += vec3(-0.29209351, 0.34972922, 0.20923113) * rA.y;
    rgb += vec3(0.02698411, 0.60551937, -0.06363221) * rA.z;
    rgb += vec3(0.38924341, -0.02638689, -0.00458937) * rB.x;
    rgb += vec3(0.83469213, 0.13275580, -0.03345236) * rB.y;
    return clamp(rgb, vec3(0.0), vec3(1.0));
}

// Anatomical crease family shared by the material normal/albedo hooks. The
// CPU SkinParameters::wrinkleField() supplies the per-region physical driver;
// this function supplies region-specific fold direction/location (forehead
// lines, periorbital arcs, perioral folds, neck rings, flexure/abdominal
// folds) plus a coherent warped patch mask. It returns 0..1 crease coverage
// and the gradient of the fold height used for micro-normal perturbation.
float rmCharSkinWrinkle(uint region, vec3 p, float warpA, float warpB,
                        out vec3 grad) {
    const uint r = region;
    const bool left18 = (r == 18u);
    const bool left20 = (r == 20u);
    const bool left5 = (r == 5u);
    const bool left7 = (r == 7u);
    const bool left11 = (r == 11u);
    const bool left13 = (r == 13u);
    const bool left24 = (r <= 28u);
    const float f18 = left18 ? 0.0315 : -0.0315;
    const float f20 = left20 ? 0.072 : -0.072;
    const float f5 = left5 ? 0.18 : -0.18;
    const float f7 = left7 ? 0.18 : -0.18;
    const float f11 = left11 ? 0.10 : -0.10;
    const float f13 = left13 ? 0.09 : -0.09;
    const float f24 = left24 ? 0.21 : -0.21;
    vec3 dir = vec3(0.0, 1.0, 0.0);
    dir = (r == 17u) ? normalize(vec3(0.06, 1.0, 0.04)) : dir;
    dir = (r == 18u || r == 19u) ? normalize(vec3(0.62, 0.78, 0.05)) : dir;
    dir = (r == 22u) ? normalize(vec3(1.0, 0.08, 0.0)) : dir;
    dir = (r == 23u) ? normalize(vec3(0.08, 1.0, 0.10)) : dir;
    dir = (r == 20u || r == 21u) ? normalize(vec3(0.30, 0.95, 0.08)) : dir;
    dir = (r == 1u) ? normalize(vec3(0.0, 1.0, 0.06)) : dir;
    dir = (r == 2u) ? normalize(vec3(0.16, 0.98, 0.05)) : dir;
    dir = (r == 3u) ? normalize(vec3(0.08, 0.99, 0.08)) : dir;
    dir = (r == 4u) ? normalize(vec3(0.36, 0.92, 0.06)) : dir;
    dir = (r == 5u || r == 6u) ? normalize(vec3(0.24, 0.96, 0.06)) : dir;
    dir = (r == 7u || r == 8u) ? normalize(vec3(0.12, 0.99, 0.06)) : dir;
    dir = (r == 9u || r == 10u) ? normalize(vec3(0.30, 0.92, 0.20)) : dir;
    dir = (r == 11u || r == 12u) ? normalize(vec3(0.20, 0.97, 0.05)) : dir;
    dir = (r == 13u || r == 14u) ? normalize(vec3(0.10, 0.99, 0.04)) : dir;
    dir = (r == 15u || r == 16u) ? normalize(vec3(0.16, 0.98, 0.08)) : dir;
    dir = (r == 34u || r == 35u) ? normalize(vec3(0.25, 0.94, 0.12)) : dir;
    dir = (r >= 24u && r <= 33u) ? normalize(vec3(0.14, 0.98, 0.10)) : dir;
    vec3 centre = vec3(0.0, 1.1, 0.05);
    centre = (r == 0u) ? vec3(0.0, 1.68, 0.05) : centre;
    centre = (r == 17u) ? vec3(0.0, 1.65, 0.08) : centre;
    centre = (r == 18u || r == 19u) ? vec3(f18, 1.634, 0.085) : centre;
    centre = (r == 22u) ? vec3(0.0, 1.568, 0.09) : centre;
    centre = (r == 23u) ? vec3(0.0, 1.605, 0.10) : centre;
    centre = (r == 20u || r == 21u) ? vec3(f20, 1.61, 0.0) : centre;
    centre = (r == 1u) ? vec3(0.0, 1.50, 0.03) : centre;
    centre = (r == 2u) ? vec3(0.0, 1.33, 0.05) : centre;
    centre = (r == 3u) ? vec3(0.0, 1.12, 0.06) : centre;
    centre = (r == 4u) ? vec3(0.0, 0.94, 0.04) : centre;
    centre = (r == 5u || r == 6u) ? vec3(f5, 1.28, 0.02) : centre;
    centre = (r == 7u || r == 8u) ? vec3(f7, 1.02, 0.02) : centre;
    centre = (r == 9u || r == 10u) ? vec3(0.0, 0.79, 0.01) : centre;
    centre = (r == 11u || r == 12u) ? vec3(f11, 0.70, 0.04) : centre;
    centre = (r == 13u || r == 14u) ? vec3(f13, 0.34, -0.02) : centre;
    centre = (r == 15u || r == 16u) ? vec3(0.0, 0.04, 0.04) : centre;
    centre = (r == 34u || r == 35u) ? vec3(0.0, 0.035, 0.11) : centre;
    centre = (r >= 24u && r <= 33u) ? vec3(f24, 0.70, 0.01) : centre;
    float freq = 175.0;
    freq = (r == 0u) ? 185.0 : freq;
    freq = (r == 17u) ? 205.0 : freq;
    freq = (r == 18u || r == 19u) ? 360.0 : freq;
    freq = (r == 22u) ? 390.0 : freq;
    freq = (r == 23u) ? 310.0 : freq;
    freq = (r == 20u || r == 21u) ? 295.0 : freq;
    freq = (r == 1u) ? 145.0 : freq;
    freq = (r == 2u) ? 170.0 : freq;
    freq = (r == 3u) ? 128.0 : freq;
    freq = (r == 4u) ? 160.0 : freq;
    freq = (r == 5u || r == 6u) ? 180.0 : freq;
    freq = (r == 7u || r == 8u) ? 230.0 : freq;
    freq = (r == 9u || r == 10u) ? 285.0 : freq;
    freq = (r == 11u || r == 12u) ? 165.0 : freq;
    freq = (r == 13u || r == 14u) ? 225.0 : freq;
    freq = (r == 15u || r == 16u) ? 260.0 : freq;
    freq = (r == 34u || r == 35u) ? 330.0 : freq;
    freq = (r >= 24u && r <= 33u) ? 390.0 : freq;
    float faceGroup = 0.60;
    faceGroup = (r == 0u) ? 0.90 : faceGroup;
    faceGroup = (r == 17u) ? 0.95 : faceGroup;
    faceGroup = (r == 18u || r == 19u) ? 1.0 : faceGroup;
    faceGroup = (r == 22u) ? 1.0 : faceGroup;
    faceGroup = (r == 23u) ? 0.95 : faceGroup;
    faceGroup = (r == 20u || r == 21u) ? 0.85 : faceGroup;
    faceGroup = (r == 1u) ? 1.0 : faceGroup;
    faceGroup = (r == 2u) ? 0.75 : faceGroup;
    faceGroup = (r == 3u) ? 1.0 : faceGroup;
    faceGroup = (r == 4u) ? 0.70 : faceGroup;
    faceGroup = (r == 5u || r == 6u) ? 0.60 : faceGroup;
    faceGroup = (r == 7u || r == 8u) ? 1.0 : faceGroup;
    faceGroup = (r == 9u || r == 10u) ? 1.0 : faceGroup;
    faceGroup = (r == 11u || r == 12u) ? 0.60 : faceGroup;
    faceGroup = (r == 13u || r == 14u) ? 0.95 : faceGroup;
    faceGroup = (r == 15u || r == 16u) ? 1.0 : faceGroup;
    faceGroup = (r == 34u || r == 35u) ? 0.95 : faceGroup;
    faceGroup = (r >= 24u && r <= 33u) ? 1.0 : faceGroup;

    const bool localised = r >= 18u && r <= 23u;
    const float radius = length(p - centre);
    const float limit = (r == 20u || r == 21u) ? 0.075 : 0.085;
    const float localMask =
        0.30 + 0.70 * (1.0 - smoothstep(limit * 0.55, limit, radius));
    const float frontHead =
        smoothstep(-0.02, 0.045, p.z);
    const float headMask = 0.45 + 0.55 * frontHead;
    const float frontChest =
        smoothstep(-0.06, 0.03, p.z);
    const float chestMask = 0.55 + 0.45 * frontChest;
    float centreMask = 1.0;
    centreMask = localised ? localMask : centreMask;
    centreMask = (r == 0u || r == 17u) ? headMask : centreMask;
    centreMask = (r >= 2u && r <= 4u) ? chestMask : centreMask;

    const float coordA = dot(p - centre, dir) * freq +
                         warpA * 1.6 + warpB * 0.8 +
                         float(region) * 0.61;
    const vec3 crossDir = normalize(dir + vec3(0.35, -0.18, 0.22));
    const float coordB = dot(p - centre, crossDir) * (freq * 0.63) +
                         warpB * 1.4 + warpA * 0.6 +
                         float(region) * 1.07;
    const float waveA = 0.5 + 0.5 * cos(coordA);
    const float waveB = 0.5 + 0.5 * cos(coordB);
    const float ridgeA = pow(waveA, 2.3);
    const float ridgeB = pow(waveB, 3.2);
    const float dRidgeA = -2.3 * pow(waveA, 1.3) * 0.5 * sin(coordA);
    const float dRidgeB = -3.2 * pow(waveB, 2.2) * 0.5 * sin(coordB);
    const float patchMask = 0.5 + 0.5 * smoothstep(-0.25, 0.30,
                                                   warpB + 0.35 * warpA);
    const float envelope = patchMask * centreMask * faceGroup;
    const float shaped = (0.76 * ridgeA + 0.24 * ridgeB) * envelope;
    grad = (dir * (0.76 * dRidgeA * freq) +
            crossDir * (0.24 * dRidgeB * freq * 0.63)) * envelope;
    return clamp(0.24 + 0.76 * shaped, 0.0, 1.0);
}

vec3 rmCharSkinHsv(float h, float s, float v) {
    vec3 rgb = clamp(abs(mod(h * 6.0 + vec3(0.0, 4.0, 2.0), 6.0) - 3.0)
                         - 1.0, 0.0, 1.0);
    return v * mix(vec3(1.0), rgb, s);
}

vec3 rmShadeDynamicHit(vec3 hitPos, vec3 normal, uint bodyIndex, int material,
                       vec3 rd) {
    if (bodyIndex >= min(rmDynParams.x, 2048u)) return vec3(0.05, 0.05, 0.05);
    DynamicSdfBody body = rmDynBodies[bodyIndex];
    const uint type = body.meta.w;
    uint charStyle = uint(material);
    uint charRegion = 0u;
    uint charNailFrame = 0u;
    bool hairHit = false;
    uint hairStrandIndex = 0u;
    if (type == RM_DYN_CHARACTER_FIELD) {
        const uint packedMaterial = uint(material);
        if ((packedMaterial & RM_CHAR_HAIR_MATERIAL_FLAG) != 0u) {
            hairHit = true;
            hairStrandIndex = packedMaterial & RM_CHAR_HAIR_STRAND_MASK;
            charStyle = RM_CHAR_STYLE_HAIR;
            RmCharHairInfo hitHairInfo = rmCharHairRead(bodyIndex);
            if (hitHairInfo.valid &&
                hairStrandIndex < hitHairInfo.strandCount) {
                uint sBase = hitHairInfo.base + hitHairInfo.strandOffset +
                             hairStrandIndex * RM_CHAR_HAIR_STRAND_WORDS;
                float ignoreBits;
                uint hitDomain;
                uint hitStyle;
                float hitClump;
                float hitAsym;
                uint hitRank;
                rmCharHairMetaBits(rmCharWords[sBase + 3u].w, ignoreBits,
                                   hitDomain, hitStyle, hitClump, hitAsym,
                                   hitRank);
                charRegion = rmCharHairRegionFromDomain(hitDomain);
            } else {
                hairHit = false;
            }
        } else if ((packedMaterial & 0x100000u) != 0u) {
            charStyle = packedMaterial & 0xFFu;
            charRegion = (packedMaterial >> 8u) & 0x3Fu;
            charNailFrame = (packedMaterial >> 14u) & 0x1Fu;
        } else {
            uint tmpStyle = 0u;
            uint tmpRegion = 0u;
            uint tmpSubId = 0u;
            rmCharacterFieldSdfInfo(bodyIndex, hitPos, tmpStyle, tmpRegion,
                                    tmpSubId);
            charStyle = tmpStyle;
            charRegion = tmpRegion;
            charNailFrame = tmpSubId & 0x1Fu;
        }
        body.meta.z = charStyle;
    }
    float detailAo = 1.0;
    float wearMask = 0.0;
    rmDynamicSurfaceDetail(bodyIndex, hitPos,
                           type == RM_DYN_CHARACTER_FIELD ? charStyle
                                                          : uint(material),
                           detailAo, wearMask);
    const vec3 outwardN = (dot(normal, normal) > 1.0e-12)
        ? normalize(normal)
        : vec3(0.0, 1.0, 0.0);
    vec3 N = outwardN;
    if (dot(N, rd) > 0.0) N = -N;
    vec3 V = normalize(ubo.viewPosition - hitPos);
    vec3 albedo = type == RM_DYN_CHARACTER_FIELD
        ? rmCharacterStyleAlbedo(charStyle)
        : rmDynamicAlbedoAt(bodyIndex, hitPos);
    float roughness = 0.82;
    float metallic = 0.0;
    float specStrength = 0.05;
    float envStrength = 0.04;
    bool castShadow = true;
    bool dustLike = false;
    float subsurfaceWrap = 0.0;
    float subsurfaceStrength = 0.0;
    float subsurfaceTransmission = 0.0;
    float subsurfaceAmbient = 0.0;
    vec3 subsurfaceColor = vec3(0.0);
    float microNormalStrength = 0.0;
    bool hairShading = false;
    vec3 hairTangent = vec3(0.0, 1.0, 0.0);
    float hairRootT = 0.5;
    float hairSpecAniso = 0.0;

#ifdef OCTREE_CHARACTER_COMPACT_SHADE
    if (rmDynIsCharacterType(type)) {
#else
    if (type == RM_DYN_SPHERE) {
        albedo = vec3(0.34, 0.36, 0.40);
        roughness = 0.20;
        metallic = 0.90;
        specStrength = 1.00;
        envStrength = 0.88;
    } else if (type == RM_DYN_DUST) {
        dustLike = true;
        roughness = 1.0;
        specStrength = 0.0;
        envStrength = 0.0;
        castShadow = false;
        detailAo = 1.0;
    } else if (type == RM_DYN_CHIP) {
        roughness = 0.86 + 0.08 * (1.0 - wearMask);
        specStrength = 0.04 + 0.04 * wearMask;
        envStrength = 0.025;
    } else if (type == RM_DYN_BOX) {
        roughness = 0.85;
        specStrength = 0.04;
        envStrength = 0.04;
    } else if (rmDynIsCharacterType(type)) {
#endif
        const uint style = body.meta.z;
        const vec3 local = rmDynRotateInv(body.rot, hitPos - body.posType.xyz);
        const float seed = float(body.meta.x & 0xFFFFu) * 0.0113;
        const uint charSeed = body.meta.x ^ 0x9e3779b9u;
        vec4 charNoiseLow = vec4(0.0);
        vec4 charNoiseMid = vec4(0.0);
        vec4 charNoiseHigh = vec4(0.0);
        const bool skinStyle = style == RM_CHAR_STYLE_SKIN ||
                               style == RM_CHAR_STYLE_SKIN_EPIDERMIS ||
                               style == RM_CHAR_STYLE_SKIN_DERMIS;
        const bool lipStyle = style == RM_CHAR_STYLE_LIP_VERMILION;
        if (skinStyle || lipStyle || style == RM_CHAR_STYLE_MUCOSA ||
            style == RM_CHAR_STYLE_EYELASH || style == RM_CHAR_STYLE_NAIL) {
            // Body-local coherent noise keeps detail fixed to the skin during
            // camera motion and across anatomical region boundaries.
            charNoiseLow = rmCharSkinNoiseGrad(
                local * 27.0 + vec3(3.7, 1.9, 8.3),
                charSeed ^ 0x1234abcdu);
            charNoiseMid = rmCharSkinNoiseGrad(
                local * 330.0 + vec3(4.1, 7.3, 1.7),
                charSeed ^ 0x51ed270bu);
            if (!skinStyle) {
                charNoiseHigh = rmCharSkinNoiseGrad(
                    local * 2300.0 + vec3(9.2, 2.4, 5.6),
                    charSeed ^ 0x7f4a7c15u);
            }
        }
        if (skinStyle || lipStyle) {
            RmCharSkinData sd;
            rmCharSkinRead(bodyIndex, charRegion, sd);
            const float camDist = length(hitPos - ubo.viewPosition);
            const float fadeLow = 1.0 - smoothstep(2.5, 6.0, camDist);
            const float fadeMid = 1.0 - smoothstep(0.8, 3.5, camDist);
            const float fadePore = 1.0 - smoothstep(0.55, 2.7, camDist);
            const float fadeMicro = 1.0 - smoothstep(0.35, 1.9, camDist);
            const float fadeRidge = 1.0 - smoothstep(0.15, 0.36, camDist);
            const int skinInspection =
                int(clamp(floor(sd.globC.w + 0.5), 0.0, 11.0));
            const bool handRegion =
                charRegion == 7u || charRegion == 10u ||
                (charRegion >= 24u && charRegion <= 33u);
            const bool footRegion =
                charRegion == 13u || charRegion == 16u ||
                charRegion == 34u || charRegion == 35u;
            const bool facialRegion =
                charRegion == 0u || (charRegion >= 17u && charRegion <= 23u);
            // Anatomical side is derived from the outward SDF normal in body
            // space, not the camera-facing shading normal, so palms/finger
            // pads/soles stay stable under camera motion and back views.
            const vec3 localOutward =
                normalize(rmDynRotateInv(body.rot, outwardN));
            const bool palmSide = handRegion && localOutward.z > 0.18;
            const bool soleSide = footRegion && localOutward.y < -0.25;
            const bool palmSole = palmSide || soleSide;
            // Smooth physical masks for the chromophore model: palmar/plantar
            // thick stratum corneum has less active pigment and more
            // scattering; facial cheek/nose zones get gently higher vascular
            // content; there is no universal blush constant in the model path.
            const float palmSoleMask = clamp(
                (handRegion ? smoothstep(0.08, 0.35, localOutward.z) : 0.0) +
                (footRegion ? smoothstep(0.15, 0.45, -localOutward.y) : 0.0),
                0.0, 1.0);
            const float melanin = clamp(sd.regB.y, 0.0, 1.0);
            const bool usePigmentModel = sd.pigGlobalA.x > 0.5;
            const float eumelaninEff = clamp(sd.regPigA.x, 0.0, 1.5);
            const float pheomelaninEff = clamp(sd.regPigA.y, 0.0, 1.5);
            const float oxyHbEff = clamp(sd.regPigA.z, 0.0, 1.5);
            const float deoxyHbEff = clamp(sd.regPigA.w, 0.0, 1.5);
            const float carotenoidEff = clamp(sd.regPigB.x, 0.0, 1.5);
            const float roughEff = clamp(sd.regA.x, 0.0, 1.6);
            const float poreParam = clamp(sd.regA.y, 0.0, 1.6);
            const float sssEff = clamp(sd.regA.w, 0.0, 1.6);
            const float oilEffBase = clamp(sd.regB.x, 0.0, 1.6);
            const float thicknessMm = clamp(sd.regB.z, 0.4, 4.5);
            const float wrinkleEff = clamp(sd.regA.z, 0.0, 1.6);
            const float wrinkleDriver = clamp(sd.regB.w, 0.0, 1.0);
            const float poreFreqEff = clamp(sd.regC.x, 0.0, 1.5);
            const float poreIntEff = clamp(sd.regC.y, 0.0, 1.5);
            const float microNormalEff = clamp(sd.regC.z, 0.0, 1.5);
            const float fineDetailEff = clamp(sd.regC.w, 0.0, 1.5);
            const float macroColourEff = clamp(sd.regD.x, 0.0, 1.5);
            const float follicleEff = clamp(sd.regD.y, 0.0, 1.5);
            const float freckleEff = clamp(sd.regD.z, 0.0, 1.5);

            // Smooth anatomical face zones (forehead/nose bridge/cheeks) in
            // local body coordinates; no hard region blocks. They modulate the
            // already region-driven parameters gently for natural T-zone oil
            // and pore continuity across face primitives.
            const float noseZone = smoothstep(1.585, 1.630, local.y) *
                (1.0 - smoothstep(1.665, 1.690, local.y)) *
                (1.0 - smoothstep(0.018, 0.048, abs(local.x))) *
                smoothstep(0.055, 0.100, local.z);
            const float foreheadZone = smoothstep(1.645, 1.685, local.y) *
                (1.0 - smoothstep(1.760, 1.790, local.y)) *
                smoothstep(0.040, 0.095, local.z);
            const float cheekZone = smoothstep(1.585, 1.615, local.y) *
                (1.0 - smoothstep(1.645, 1.675, local.y)) *
                smoothstep(0.018, 0.040, abs(local.x)) *
                smoothstep(0.045, 0.100, local.z) *
                (1.0 - smoothstep(0.060, 0.090, abs(local.x)));
            const float faceTZone = clamp(
                noseZone * 0.90 + foreheadZone * 0.65 + cheekZone * 0.20,
                0.0, 1.0);
            const float vascularZone = clamp(
                noseZone * 0.60 + cheekZone * 0.45, 0.0, 1.0);
            const float oilEff = clamp(oilEffBase * (1.0 + 0.10 * faceTZone),
                                       0.0, 1.7);
            const float poreIntensityEff = clamp(
                poreIntEff * (1.0 + 0.12 * faceTZone), 0.0, 1.7);
            const float poreFrequencyEff = clamp(
                poreFreqEff * (1.0 + 0.04 * faceTZone), 0.0, 1.6);

            // Fine detail scale controls the high-frequency coherent grain.
            const float fineFrequency =
                4300.0 * exp2((clamp(fineDetailEff, 0.0, 1.5) - 0.5) * 1.4);
            charNoiseHigh = rmCharSkinNoiseGrad(
                local * fineFrequency + vec3(9.2, 2.4, 5.6),
                charSeed ^ 0x7f4a7c15u);
            const vec4 lowN = charNoiseLow;
            const vec4 med0 = charNoiseMid;
            const vec4 fineN = charNoiseHigh;

            // Cellular pores/follicles: deterministic jittered Worley F1 in a
            // rotated, domain-warped body-local coordinate field. Palm/sole
            // surfaces replace this with warped dermatoglyphic ridges.
            float poreMask = 0.0;
            float follicleMask = 0.0;
            float follicleHalo = 0.0;
            float ridge = 0.0;
            float ridgeSlope = 0.0;
            vec3 poreRadial = vec3(0.0);
            vec3 ridgeDir = vec3(0.0, 1.0, 0.0);
            float ridgeCoord = 0.0;
            if (!palmSole && fadePore > 0.01 &&
                (poreIntensityEff > 0.005 || follicleEff > 0.005)) {
                const float poreCellFreq =
                    1400.0 * exp2((clamp(poreFrequencyEff, 0.0, 1.5) - 0.5) *
                                  1.2);
                const mat3 latticeRot = mat3(
                    0.81065, 0.51436, -0.27979,
                    -0.45610, 0.85435, 0.24914,
                    0.36718, -0.07435, 0.92717);
                vec3 poreP = (latticeRot * local) * poreCellFreq;
                poreP += lowN.yzw * 0.035 + med0.yzw * 0.015;
                float cellRand = 0.0;
                vec3 radial = vec3(0.0);
                const float f1 = rmCharSkinWorley(poreP, cellRand, radial);
                poreRadial = transpose(latticeRot) * radial;
                const float radius = mix(0.10, 0.30,
                                         clamp(poreParam, 0.0, 1.0));
                const float present = smoothstep(0.12, 0.70, cellRand);
                const float pm = (1.0 - smoothstep(radius * 0.28,
                                                   radius, f1)) * present;
                poreMask = pm * clamp(poreIntensityEff, 0.0, 1.5) *
                           fadePore * (palmSole ? 0.0 : 1.0);
                const float follicleThreshold =
                    1.0 - 0.28 * clamp(follicleEff, 0.0, 1.0);
                const float selected = smoothstep(follicleThreshold - 0.025,
                                                  follicleThreshold + 0.035,
                                                  cellRand);
                const float fr = radius * 1.55 + 0.045;
                follicleMask = (1.0 - smoothstep(radius * 0.45, fr, f1)) *
                    selected * clamp(follicleEff, 0.0, 1.5) * fadePore;
                follicleHalo = (1.0 - smoothstep(fr, fr * 2.2, f1)) *
                    selected * clamp(follicleEff, 0.0, 1.5) * fadePore;
            }
            if (palmSole && fadeRidge > 0.01) {
                ridgeDir = normalize(palmSide ? vec3(0.78, 0.32, 0.54)
                                              : vec3(0.66, 0.42, 0.62));
                const float ridgeFreq =
                    1900.0 * exp2((clamp(fineDetailEff, 0.0, 1.5) - 0.5) *
                                  0.8);
                ridgeCoord = dot(local, ridgeDir) * ridgeFreq +
                             med0.x * 1.10 + lowN.x * 0.55;
                const float wave = 0.5 + 0.5 * cos(ridgeCoord);
                ridge = wave * fadeRidge;
                ridgeSlope = -sin(ridgeCoord) * 0.85 * fadeRidge;
            }
            const float pores = clamp(poreMask + follicleMask * 0.85,
                                      0.0, 1.5);
            // Coherent medium-scale pigment clustering; freckles are filtered
            // low/medium noise spots, never individual hash cells.
            float freckleField = 0.0;
            if (freckleEff > 0.005 && fadeMid > 0.01 && !palmSole) {
                const float cluster = smoothstep(-0.18, 0.52,
                                                 lowN.x * 0.65 + 0.35);
                const float spot = smoothstep(0.24, 0.50,
                                              med0.x * 0.72 + lowN.x * 0.28);
                const float breakUp = 0.66 + 0.34 * (fineN.x * 0.5 + 0.5);
                freckleField = clamp(spot * cluster * breakUp *
                                     clamp(freckleEff, 0.0, 1.5) * fadeMid,
                                     0.0, 1.0);
            }

            const float macroStrength =
                clamp(0.35 + 0.65 * clamp(macroColourEff, 0.0, 1.5), 0.0, 1.0);
            vec3 skinBase;
            float blush = 0.0;
            if (usePigmentModel) {
                // Reduced-basis dermatological optical model: linear-light
                // diffuse reflectance from chromophore absorption + tissue
                // scattering, converted with the fixed CIE/D65 matrix. The
                // explicit regional chromophore values include the legacy
                // regional melanin modifier; smooth physical masks add
                // palmar/plantar and facial vascular variation. Freckles act
                // as local eumelanin pigment, never a global darkening mix.
                const float macroWave = lowN.x * fadeLow;
                const float microWave =
                    (fineN.x * 0.65 + med0.x * 0.35) * fadeMicro;
                skinBase = rmCharSkinOpticalColor(
                    sd.regPigA, sd.regPigB, sd.globB.z, sd.globB.w,
                    thicknessMm, freckleField, palmSoleMask, vascularZone,
                    macroWave, microWave);
                skinBase *= 1.0 - 0.14 * clamp(pores, 0.0, 1.2) -
                            0.060 * ridge;
            } else {
                // Legacy version 1/2 scalar-melanin three-stop palette and
                // hard-coded regional terms, preserved exactly for old
                // profiles/scenes and legacy sidecar decoding.
                const float melaninLow = clamp(melanin * 2.0, 0.0, 1.0);
                const float melaninHigh = clamp(melanin * 2.0 - 1.0, 0.0, 1.0);
                skinBase = mix(vec3(0.64, 0.47, 0.38),
                               vec3(0.36, 0.235, 0.175), melaninLow);
                skinBase = mix(skinBase, vec3(0.135, 0.082, 0.058),
                               melaninHigh);
                const float regionalWarm = clamp(
                    (handRegion || footRegion ? 0.62 : 0.0) +
                    (facialRegion ? 0.28 : 0.0), 0.0, 1.0);
                skinBase *= mix(vec3(1.0), vec3(1.038, 0.982, 0.960),
                                regionalWarm);
                skinBase *= 1.0 +
                    (0.045 + 0.11 * clamp(macroColourEff, 0.0, 1.5)) *
                        lowN.x * fadeLow;
                skinBase *= mix(vec3(1.0),
                                mix(vec3(0.985, 1.0, 1.012),
                                    vec3(1.012, 1.0, 0.985),
                                    lowN.x * 0.5 + 0.5),
                                macroStrength * fadeLow);
                skinBase *= 1.0 + 0.04 * med0.x * fadeMid *
                                   (0.4 + 0.6 * macroStrength);
                skinBase *= 1.0 + 0.022 * fineN.x * fadeMicro;
                if (charRegion == 23u) blush = 0.14;
                else if (charRegion == 20u || charRegion == 21u) blush = 0.10;
                else if (charRegion == 17u) blush = 0.06;
                else if (handRegion || footRegion) blush = 0.05;
                blush = clamp(blush * (0.65 + 0.35 * (lowN.x * 0.5 + 0.5)) *
                              (1.0 - 0.35 * melanin), 0.0, 0.20);
                skinBase *= mix(vec3(1.0), vec3(1.055, 0.965, 0.945), blush);
                skinBase = mix(skinBase, skinBase * vec3(0.68, 0.56, 0.46),
                               clamp(freckleField * 0.65, 0.0, 0.65));
                skinBase *= 1.0 - 0.14 * clamp(pores, 0.0, 1.2) -
                            0.060 * ridge;
                skinBase *= 1.0 + 0.012 * (1.0 - smoothstep(0.0, 1.0,
                                   clamp((thicknessMm - 0.55) / 1.9,
                                         0.0, 1.0)));
            }

            // Deformation-driven crease families: CPU wrinkleField() supplies
            // the physical driver (bend/expression/tension/fat/posture);
            // shader selects anatomical orientation/location and warped patch
            // masks. Neutral face/body remains smooth when driver is zero.
            float wrinkleMask = 0.0;
            vec3 wrinkleGrad = vec3(0.0);
            const float wrinkleDrive = clamp(wrinkleDriver * 3.2, 0.0, 1.0);
            if (wrinkleEff * wrinkleDrive > 0.002) {
                const float pattern = rmCharSkinWrinkle(
                    charRegion, local, lowN.x * 0.25 + med0.x * 0.15,
                    med0.x + 0.35 * lowN.x, wrinkleGrad);
                wrinkleMask = clamp(wrinkleEff * wrinkleDrive * pattern,
                                    0.0, 1.0);
                skinBase *= 1.0 - 0.18 * wrinkleMask;
            }
            albedo = skinBase;
            if (style == RM_CHAR_STYLE_SKIN_DERMIS) {
                albedo = mix(albedo, vec3(0.46, 0.21, 0.18), 0.38);
            }
            if (lipStyle) {
                if (!usePigmentModel) {
                    // Legacy muted rose lip palette preserved for old
                    // profiles/sidecars.
                    const vec3 lipTone = mix(vec3(0.44, 0.18, 0.17),
                                             vec3(0.54, 0.25, 0.22),
                                             macroStrength *
                                                 (0.4 + 0.6 * fadeLow));
                    albedo = mix(lipTone *
                                     (0.90 + 0.12 * (lowN.x * 0.5 + 0.5)),
                                 lipTone, 0.35);
                }
                // Model mode keeps the chromophore-derived vermilion base
                // (Mouth region has explicit high blood / lower melanin
                // multipliers) and only reduces pore contrast here.
                albedo *= 1.0 - 0.10 * clamp(pores, 0.0, 1.0);
            }

            const float thicknessN = clamp((thicknessMm - 0.55) / 1.9,
                                           0.0, 1.0);
            const float sssPigment = usePigmentModel
                ? clamp(eumelaninEff + 0.5 * pheomelaninEff, 0.0, 1.0)
                : melanin;
            const float palmSoleF = palmSole ? 1.0 : 0.0;
            roughness = clamp(0.16 + 0.74 * roughEff +
                              0.070 * med0.x * fadeMid +
                              0.045 * fineN.x * fadeMicro -
                              0.14 * oilEff + 0.11 * palmSoleF -
                              0.03 * clamp(pores, 0.0, 1.0), 0.14, 0.94);
            metallic = 0.0;
            specStrength = clamp(0.065 + 0.155 * oilEff +
                                 0.025 * (1.0 - smoothstep(0.0, 1.0, roughEff)),
                                 0.045, 0.30);
            envStrength = 0.022 + 0.050 * oilEff;
            subsurfaceWrap = clamp(0.34 + 0.24 * sssEff +
                                   0.10 * (1.0 - thicknessN), 0.24, 0.85);
            subsurfaceStrength = clamp(
                (0.12 + 0.50 * sssEff) *
                    mix(1.18, 0.65, thicknessN) *
                    (palmSole ? 0.62 : 1.0),
                0.0, 0.90);
            subsurfaceTransmission = clamp(
                (0.10 + 0.35 * sssEff) * (1.0 - thicknessN) *
                    (1.0 - 0.35 * sssPigment) * (palmSole ? 0.40 : 1.0),
                0.0, 0.55);
            subsurfaceAmbient = clamp(
                0.10 * sssEff * (0.70 + 0.30 * clamp(oilEff, 0.0, 1.0)) *
                    (1.0 - 0.30 * sssPigment), 0.0, 0.20);
            vec3 sssTint = mix(vec3(0.58, 0.30, 0.22),
                               vec3(0.36, 0.18, 0.13),
                               smoothstep(0.10, 0.85, sssPigment));
            subsurfaceColor = mix(skinBase * 1.04, sssTint, 0.42);
            subsurfaceColor *= mix(1.0, 0.86, thicknessN * 0.5);
            subsurfaceColor = mix(subsurfaceColor,
                                  subsurfaceColor * vec3(1.04, 0.98, 0.94),
                                  0.15 * clamp(oilEff, 0.0, 1.0));
            if (lipStyle) {
                roughness = clamp(0.36 + 0.10 * roughEff +
                                  0.035 * med0.x * fadeMid, 0.30, 0.58);
                specStrength = 0.19 + 0.04 * oilEff;
                envStrength = 0.055 + 0.015 * oilEff;
                subsurfaceWrap = 0.44;
                subsurfaceStrength = 0.26;
                subsurfaceTransmission = 0.10;
                subsurfaceAmbient = 0.09;
                subsurfaceColor = vec3(0.60, 0.20, 0.17);
            }
            microNormalStrength = 0.0;

            // Coarse pore/follicle/ridge cavity occlusion and coherent
            // micro-normal from fine grain, pore walls, ridges and creases.
            detailAo *= 1.0 - 0.28 * clamp(pores, 0.0, 1.2) -
                        0.14 * clamp(follicleHalo, 0.0, 1.0) -
                        0.060 * ridge - 0.26 * wrinkleMask;
            detailAo = clamp(detailAo, 0.35, 1.0);
            if (fadeMicro > 0.01) {
                vec3 grad = fineN.yzw * 1.15 + med0.yzw * 0.20 +
                            lowN.yzw * 0.04;
                grad += poreRadial * (clamp(poreMask, 0.0, 1.0) * 2.35 +
                                      clamp(follicleMask, 0.0, 1.0) * 1.55);
                grad += ridgeDir * ridgeSlope;
                if (wrinkleMask > 0.001) {
                    grad += wrinkleGrad * (0.020 * wrinkleEff *
                                           wrinkleDrive);
                }
                vec3 tangentGrad = grad - N * dot(grad, N);
                const float amp = 0.060 * clamp(microNormalEff, 0.0, 1.5) *
                                  (0.62 + 0.66 * roughEff) * fadeMicro;
                N = normalize(N - tangentGrad * amp);
            }

            // Diagnostic skin inspection outputs (returned unlit). The
            // outer guard skips all diagnostic work for normal shading; the
            // mode selection uses branchless selects so the giant shader does
            // not add another 11-way control-flow chain.
            if (skinInspection != 0) {
                const vec3 diagAlbedo = albedo;
                const vec3 diagPores = vec3(
                    clamp(poreMask, 0.0, 1.0),
                    clamp(follicleMask, 0.0, 1.0),
                    clamp(ridge, 0.0, 1.0));
                const vec3 diagNormal = N * 0.5 + 0.5;
                const vec3 diagRough = vec3(roughness);
                const vec3 diagPigmentModel = vec3(
                    clamp(eumelaninEff, 0.0, 1.0),
                    clamp(pheomelaninEff, 0.0, 1.0),
                    0.5 * clamp(oxyHbEff + deoxyHbEff, 0.0, 2.0));
                const vec3 diagPigmentLegacy =
                    vec3(melanin, freckleField, blush);
                const vec3 diagPigment = usePigmentModel
                    ? diagPigmentModel : diagPigmentLegacy;
                const vec3 diagSss = vec3(
                    clamp(subsurfaceStrength, 0.0, 1.0), thicknessN,
                    clamp(subsurfaceTransmission * 2.0, 0.0, 1.0));
                const float regionStrength = clamp(
                    0.25 * (clamp(roughEff / 1.5, 0.0, 1.0) +
                            clamp(poreParam / 1.5, 0.0, 1.0) +
                            clamp(poreIntensityEff / 1.5, 0.0, 1.0) +
                            clamp(oilEff / 1.5, 0.0, 1.0)), 0.0, 1.0);
                const float hue = fract(float(charRegion) * 0.6180339 +
                                        0.07);
                const vec3 diagRegion = rmCharSkinHsv(
                    hue, 0.72, 0.32 + 0.68 * regionStrength);
                const float eum = clamp(usePigmentModel ? eumelaninEff : melanin,
                                        0.0, 1.0);
                const float pheo = clamp(
                    usePigmentModel ? pheomelaninEff : 0.0, 0.0, 1.0);
                const float oxy = clamp(
                    usePigmentModel ? oxyHbEff : 0.0, 0.0, 1.0);
                const float deoxy = clamp(
                    usePigmentModel ? deoxyHbEff : 0.0, 0.0, 1.0);
                const float totalBlood = clamp(
                    usePigmentModel ? 0.5 * (oxyHbEff + deoxyHbEff) : 0.0,
                    0.0, 1.0);
                const float carot = clamp(
                    usePigmentModel ? carotenoidEff : 0.0, 0.0, 1.0);
                vec3 diag = vec3(0.0);
                diag = (skinInspection == 1) ? diagAlbedo : diag;
                diag = (skinInspection == 2) ? diagPores : diag;
                diag = (skinInspection == 3) ? diagNormal : diag;
                diag = (skinInspection == 4) ? diagRough : diag;
                diag = (skinInspection == 5) ? diagPigment : diag;
                diag = (skinInspection == 6) ? diagSss : diag;
                diag = (skinInspection == 7) ? diagRegion : diag;
                diag = (skinInspection == 8) ? vec3(eum) : diag;
                diag = (skinInspection == 9) ? vec3(pheo) : diag;
                diag = (skinInspection == 10)
                    ? vec3(oxy, deoxy, totalBlood) : diag;
                diag = (skinInspection == 11) ? vec3(carot) : diag;
                return clamp(diag, vec3(0.0), vec3(1.0));
            }
        } else if (style == RM_CHAR_STYLE_SHIRT || style == RM_CHAR_STYLE_PANTS) {
            const float weave = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 191.0 + local.z * 97.0)),
                int(floor(local.y * 173.0 + local.z * 89.0)),
                body.meta.x ^ 0x9e3779b9u));
            albedo *= 0.93 + 0.14 * weave;
            roughness = 0.86;
            specStrength = 0.025;
            envStrength = 0.018;
        } else if (style == RM_CHAR_STYLE_SHOES) {
            roughness = 0.68;
            specStrength = 0.08;
            envStrength = 0.05;
        } else if (style == RM_CHAR_STYLE_HAIR) {
            // Task 05 hair material: per-strand compact fibre records for
            // detailed hits, and the shared hair pigmentation/header for the
            // existing SDF scalp cap and eyebrow geometry (far LOD / brows).
            RmCharHairInfo hi = rmCharHairRead(bodyIndex);
            if (hairHit && hi.valid && hairStrandIndex < hi.strandCount) {
                uint sBase = hi.base + hi.strandOffset +
                             hairStrandIndex * RM_CHAR_HAIR_STRAND_WORDS;
                vec4 w0 = rmCharWords[sBase + 0u];
                vec4 w1 = rmCharWords[sBase + 1u];
                vec4 w2 = rmCharWords[sBase + 2u];
                vec4 w3 = rmCharWords[sBase + 3u];
                vec4 w4 = rmCharWords[sBase + 4u];
                vec4 w5 = rmCharWords[sBase + 5u];
                uint metaBits;
                uint hDomain;
                uint hStyle;
                float hClump;
                float hAsym;
                uint hRank;
                rmCharHairMetaBits(w3.w, metaBits, hDomain, hStyle, hClump,
                                   hAsym, hRank);
                float camDist = length(hitPos - ubo.viewPosition);
                float lodMedium = smoothstep(hi.lod.x, hi.lod.y, camDist);
                vec3 rootP = w0.xyz;
                vec3 tipP = w2.xyz;
                vec3 midP = mix(w1.xyz, 0.5 * (rootP + tipP),
                                0.55 * lodMedium);
                float d0 = length(hitPos - rootP);
                float d1 = length(hitPos - midP);
                float d2 = length(hitPos - tipP);
                vec3 segA;
                vec3 segB;
                float segT;
                if (d0 <= d1 && d0 <= d2) {
                    segA = rootP; segB = midP;
                    segT = clamp(d0 / max(length(midP - rootP), 1.0e-6),
                                 0.0, 1.0) * 0.5;
                } else if (d1 <= d2) {
                    segA = midP; segB = tipP;
                    segT = 0.5 + clamp(d1 / max(length(tipP - midP), 1.0e-6),
                                       0.0, 1.0) * 0.5;
                } else {
                    segA = midP; segB = tipP;
                    segT = 0.85;
                }
                hairTangent = segB - segA;
                if (length(hairTangent) < 1.0e-7)
                    hairTangent = tipP - rootP;
                if (length(hairTangent) < 1.0e-7)
                    hairTangent = vec3(0.0, 1.0, 0.0);
                hairTangent = normalize(hairTangent);
                hairRootT = clamp(segT, 0.0, 1.0);
                vec3 fibreColour = rmCharHairLinearColor(
                    w4.x, w4.y, w4.z, w4.w);
                // Root-to-tip variation: slightly denser/darker root, lighter
                // translucent tip; controlled by per-fibre tone variation.
                fibreColour *= mix(0.76, 1.05, smoothstep(0.0, 0.55,
                                                         hairRootT));
                albedo = fibreColour;
                float rough = clamp(w5.z + 0.06 * (w4.w - 0.5), 0.12, 0.95);
                roughness = mix(rough, clamp(rough + 0.06, 0.0, 0.95),
                                lodMedium);
                specStrength = clamp(w5.w, 0.0, 1.0) * 0.58;
                envStrength = 0.018 + 0.040 * w5.w;
                metallic = 0.0;
                subsurfaceWrap = 0.18;
                subsurfaceStrength = 0.20 * (1.0 - 0.35 * lodMedium);
                subsurfaceTransmission = 0.20 * (1.0 - 0.4 * lodMedium);
                subsurfaceAmbient = 0.055;
                subsurfaceColor = fibreColour * 1.15;
                microNormalStrength = 0.0;
                hairShading = true;
                hairSpecAniso = clamp(w5.w, 0.0, 1.0);
                const uint diagMode = hi.diagnosticMode;
                if (diagMode != 0u) {
                    vec3 diagCol = vec3(0.0);
                    if (diagMode == 1u) {
                        float dens = clamp(hi.lod.w, 0.0, 1.0);
                        float w = clamp(w0.w * 1.0e5, 0.0, 1.5);
                        diagCol = vec3(0.18 + 0.42 * dens + 0.28 * w,
                                       0.20 + 0.55 * dens, 0.24 + 0.30 * w);
                    } else if (diagMode == 2u) {
                        diagCol = hairTangent * 0.5 + 0.5;
                    } else if (diagMode == 3u) {
                        float rootGlow = clamp(1.0 - hairRootT * 1.6, 0.0, 1.0);
                        diagCol = vec3(rootGlow * 0.95, rootGlow * 0.22,
                                       0.08 + 0.25 * hairRootT);
                    } else if (diagMode == 4u) {
                        diagCol = vec3(clamp(w4.x / 1.5, 0.0, 1.0),
                                       clamp(w4.y / 1.5, 0.0, 1.0),
                                       clamp(w4.z, 0.0, 1.0));
                    } else if (diagMode == 5u) {
                        diagCol = vec3(0.10, 0.55 + 0.30 * w4.w,
                                       0.18 + 0.25 * lodMedium);
                    } else {
                        vec3 lodCol = mix(vec3(0.15, 0.85, 0.30),
                                          vec3(0.95, 0.72, 0.12),
                                          clamp(lodMedium, 0.0, 1.0));
                        diagCol = lodCol;
                    }
                    return clamp(diagCol, vec3(0.0), vec3(1.0));
                }
            } else {
                // Existing SDF scalp cap / brow strands use the shared hair
                // pigmentation instead of the legacy fixed brown palette.
                float baseEum = 0.42;
                float basePheo = 0.12;
                float baseGrey = 0.05;
                float baseRough = 0.58;
                float baseSpec = 0.10;
                float baseCurl = 45.0;
                float baseWave = 0.15;
                uint diagMode = 0u;
                float hairlineH = 0.5;
                float temporalR = 0.25;
                if (hi.valid) {
                    baseEum = hi.pigmentation.x;
                    basePheo = hi.pigmentation.y;
                    baseGrey = hi.pigmentation.z;
                    baseRough = hi.material.x;
                    baseSpec = hi.material.y;
                    baseCurl = hi.shape.x;
                    baseWave = hi.shape.y;
                    diagMode = hi.diagnosticMode;
                    hairlineH = hi.render.z;
                    temporalR = hi.render.w;
                }
                // Continuous strand-like breakup (no hash-cell blocks on the
                // scalp cap); fine grain fades with distance so it never
                // aliases into moire on the far cap LOD.
                const float capDist = length(hitPos - ubo.viewPosition);
                const float capFineFade =
                    1.0 - smoothstep(0.85, 2.6, capDist);
                // Smooth coherent value-noise grain stretched along the local
                // hair-flow (vertical) axis: fibre-like cap breakup without
                // hash-cell blocks or directional moire.
                const vec4 capGrain = rmCharSkinNoiseGrad(
                    local * vec3(1500.0, 150.0, 1500.0) +
                        vec3(3.7, 1.9, 8.3),
                    charSeed ^ 0x1234abcdu);
                const vec4 capClump = rmCharSkinNoiseGrad(
                    local * vec3(360.0, 70.0, 360.0) + vec3(4.1, 7.3, 1.7),
                    charSeed ^ 0x51ed270bu);
                const float fine = mix(
                    0.5, clamp(0.5 + 0.5 * capGrain.x, 0.0, 1.0),
                    capFineFade);
                const float clump =
                    clamp(0.5 + 0.5 * capClump.x, 0.0, 1.0);
                if (charRegion == 0u) {
                    vec3 capGrad = vec3(capClump.y, capClump.z,
                                        capClump.w);
                    N = normalize(N + capGrad * (0.075 * capFineFade));
                }
                const float strand = 0.5 + 0.5 * sin(local.x * 420.0 +
                                                      local.z * 160.0 +
                                                      local.y * 110.0 + seed) *
                                                      0.45;
                float tone = clamp(0.38 + 0.22 * fine + 0.16 * clump * strand,
                                   0.0, 1.0);
                vec3 capColour = rmCharHairLinearColor(baseEum, basePheo,
                                                       baseGrey, tone);
                capColour *= clamp(0.72 + 0.36 * (fine - 0.5) +
                                        0.24 * (clump - 0.5) +
                                        0.08 * (strand - 0.5),
                                    0.42, 1.05);
                albedo = capColour;
                roughness = clamp(0.48 + 0.28 * baseRough +
                                  0.08 * (1.0 - fine), 0.34, 0.90);
                specStrength = 0.04 + 0.10 * baseSpec;
                envStrength = 0.018 + 0.025 * baseSpec;
                metallic = 0.0;
                subsurfaceWrap = 0.18;
                subsurfaceStrength = 0.12;
                subsurfaceTransmission = 0.10;
                subsurfaceAmbient = 0.035;
                subsurfaceColor = capColour * 1.12;
                microNormalStrength = 0.0;
                hairShading = true;
                hairSpecAniso = baseSpec;
                vec3 flow = vec3(local.x, -0.55, local.z);
                vec3 tangentT = flow - N * dot(flow, N);
                if (length(tangentT) < 1.0e-5)
                    tangentT = cross(N, vec3(0.31, 0.77, 0.55));
                if (length(tangentT) < 1.0e-5)
                    tangentT = vec3(1.0, 0.0, 0.0);
                hairTangent = normalize(tangentT);
                hairRootT = 0.45;
                if (diagMode != 0u) {
                    vec3 diagCol = vec3(0.0);
                    if (diagMode == 1u) {
                        diagCol = vec3(0.22 + 0.65 * clump * strand,
                                       0.25 + 0.55 * clump, 0.28 + 0.35 * fine);
                    } else if (diagMode == 2u) {
                        diagCol = hairTangent * 0.5 + 0.5;
                    } else if (diagMode == 3u) {
                        diagCol = vec3(0.22, 0.18 + 0.25 * fine, 0.12);
                    } else if (diagMode == 4u) {
                        diagCol = vec3(clamp(baseEum / 1.5, 0.0, 1.0),
                                       clamp(basePheo / 1.5, 0.0, 1.0),
                                       clamp(baseGrey, 0.0, 1.0));
                    } else if (diagMode == 5u) {
                        vec3 headC = vec3(0.0, 1.671, -0.008);
                        vec3 headR = vec3(0.074, 0.079, 0.084);
                        vec3 hl = normalize((local - headC) / headR);
                        float el = asin(clamp(hl.y, -1.0, 1.0));
                        float az = atan(hl.x, hl.z);
                        float front = clamp(0.5 + 0.5 * cos(az), 0.0, 1.0);
                        float frontEl = mix(0.06, 0.46, clamp(hairlineH, 0.0, 1.0));
                        float boundary = mix(-0.72, frontEl,
                            smoothstep(0.15, 0.95, front));
                        boundary += clamp(temporalR, 0.0, 1.0) * 0.42 *
                            exp(-pow((abs(az) - 1.05) / 0.32, 2.0));
                        float cov = smoothstep(boundary - 0.07,
                                               boundary + 0.07, el);
                        diagCol = mix(vec3(0.07, 0.10, 0.16),
                                      vec3(0.16, 0.70, 0.34), cov);
                    } else {
                        float cd = length(hitPos - ubo.viewPosition);
                        vec3 lodCol = mix(vec3(0.15, 0.85, 0.30),
                                          vec3(0.95, 0.72, 0.12),
                                          smoothstep(hi.lod.x, hi.lod.y, cd));
                        diagCol = lodCol;
                    }
                    return clamp(diagCol, vec3(0.0), vec3(1.0));
                }
            }
        } else if (style == RM_CHAR_STYLE_EYELASH) {
            // Keratin fibre shading: warm dark-brown variation (never pure
            // black), soft directional highlights, subtle strand breakup. When
            // a valid Task 05 hair block exists the eyelash pigment follows
            // the shared hair pigmentation (independent from skin).
            const float strand = charNoiseMid.x * 0.5 + 0.5;
            const float fibre = charNoiseHigh.x * 0.5 + 0.5;
            const float tone = clamp(0.45 * strand + 0.55 * fibre, 0.0, 1.0);
            RmCharHairInfo lashHair = rmCharHairRead(bodyIndex);
            if (lashHair.valid) {
                vec3 lashColour = rmCharHairLinearColor(
                    lashHair.pigmentation.x * 1.05,
                    lashHair.pigmentation.y,
                    lashHair.pigmentation.z, tone);
                albedo = lashColour * (0.86 + 0.22 * strand);
            } else {
                albedo = mix(vec3(0.038, 0.025, 0.016),
                             vec3(0.105, 0.068, 0.040), tone);
                albedo *= 0.88 + 0.20 * strand;
            }
            roughness = 0.40 + 0.12 * strand;
            specStrength = 0.105 + 0.035 * fibre;
            envStrength = 0.030 + 0.012 * fibre;
            metallic = 0.0;
            subsurfaceWrap = 0.12;
            subsurfaceStrength = 0.06;
            subsurfaceColor = vec3(0.34, 0.20, 0.13);
            microNormalStrength = 0.0;
        } else if (style == RM_CHAR_STYLE_EYE) {
            roughness = 0.22;
            metallic = 0.05;
            specStrength = 0.55;
            envStrength = 0.22;
        } else if (style == RM_CHAR_STYLE_EYE_SCLERA) {
            albedo *= 0.97 + 0.03 * rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 120.0)), int(floor(local.y * 120.0)),
                body.meta.x ^ 0x2f1b3c4du));
            roughness = 0.44;
            specStrength = 0.12;
            envStrength = 0.035;
        } else if (style == RM_CHAR_STYLE_EYE_CORNEA) {
            roughness = 0.08;
            metallic = 0.0;
            specStrength = 0.55;
            envStrength = 0.18;
            albedo = vec3(0.62, 0.72, 0.78);
        } else if (style == RM_CHAR_STYLE_EYE_IRIS) {
            // Radial fibre variation around the estimated eye centre without
            // relying on world-origin polar coordinates (two separate eyes at
            // x = +/-0.0315 in rest space).
            const vec2 eyeRel = vec2(abs(local.x) - 0.0315, local.y - 1.634);
            const float ang = atan(eyeRel.y, eyeRel.x);
            const float fibre = 0.5 + 0.5 * sin(ang * 23.0 + seed * 7.0);
            const float ring = 1.0 - smoothstep(0.70, 1.0,
                                                length(eyeRel) / 0.0056);
            albedo = mix(vec3(0.075, 0.135, 0.165),
                         vec3(0.20, 0.24, 0.18),
                         0.32 + 0.24 * fibre + 0.16 * ring);
            roughness = 0.24;
            specStrength = 0.38;
            envStrength = 0.11;
        } else if (style == RM_CHAR_STYLE_EYE_PUPIL) {
            roughness = 0.20;
            specStrength = 0.30;
            envStrength = 0.08;
        } else if (style == RM_CHAR_STYLE_BONE ||
                   style == RM_CHAR_STYLE_DENTAL_DENTIN ||
                   style == RM_CHAR_STYLE_DENTAL_CEMENTUM ||
                   style == RM_CHAR_STYLE_ALVEOLAR_BONE) {
#ifndef OCTREE_CHARACTER_COMPACT_SHADE
            const float trabec = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 420.0)), int(floor(local.y * 380.0)),
                body.meta.x ^ 0x7f4a7c15u));
            albedo *= 0.88 + 0.20 * trabec;
            roughness = 0.52 + 0.16 * (1.0 - trabec);
            specStrength = 0.16;
            envStrength = 0.08;
            subsurfaceWrap = 0.25;
            subsurfaceStrength = 0.16;
            subsurfaceColor = vec3(0.86, 0.62, 0.42);
            microNormalStrength = 0.04;
        #endif
        } else if (style == RM_CHAR_STYLE_MUSCLE) {
#ifndef OCTREE_CHARACTER_COMPACT_SHADE
            const float fibre = 0.5 + 0.5 * sin(local.y * 520.0 +
                                                local.x * 120.0 + seed);
            albedo *= 0.82 + 0.30 * fibre;
            roughness = 0.40 + 0.12 * (1.0 - fibre);
            specStrength = 0.22;
            envStrength = 0.10;
            subsurfaceWrap = 0.35;
            subsurfaceStrength = 0.28;
            subsurfaceColor = vec3(0.72, 0.12, 0.08);
            microNormalStrength = 0.06;
        #endif
        } else if (style == RM_CHAR_STYLE_TENDON) {
#ifndef OCTREE_CHARACTER_COMPACT_SHADE
            const float fibre = 0.5 + 0.5 * sin(local.y * 640.0 +
                                                local.x * 70.0 + seed);
            albedo *= 0.82 + 0.26 * fibre;
            roughness = 0.34 + 0.10 * fibre;
            specStrength = 0.30;
            envStrength = 0.14;
            microNormalStrength = 0.0;
        #endif
        } else if (style == RM_CHAR_STYLE_FASCIA ||
                   style == RM_CHAR_STYLE_LIGAMENT ||
                   style == RM_CHAR_STYLE_PERIODONTAL_LIGAMENT) {
#ifndef OCTREE_CHARACTER_COMPACT_SHADE
            const float fibre = 0.5 + 0.5 * sin(local.y * 560.0 +
                                                local.x * 60.0 + seed);
            albedo *= 0.86 + 0.20 * fibre;
            roughness = 0.50 + 0.10 * fibre;
            specStrength = 0.20;
            envStrength = 0.10;
            subsurfaceWrap = 0.20;
            subsurfaceStrength = 0.14;
            subsurfaceColor = vec3(0.80, 0.74, 0.60);
        #endif
        } else if (style == RM_CHAR_STYLE_FAT ||
                   style == RM_CHAR_STYLE_VISCERAL_FAT) {
#ifndef OCTREE_CHARACTER_COMPACT_SHADE
            const float lobule = rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 170.0 + local.z * 110.0)),
                int(floor(local.y * 160.0 + local.z * 100.0)),
                body.meta.x ^ 0x27d4eb2fu));
            albedo *= 0.86 + 0.24 * lobule;
            roughness = 0.46;
            specStrength = 0.22;
            envStrength = 0.10;
            subsurfaceWrap = 0.50;
            subsurfaceStrength = 0.32;
            subsurfaceColor = vec3(0.92, 0.66, 0.30);
            if (style == RM_CHAR_STYLE_VISCERAL_FAT) {
                albedo = mix(albedo, vec3(0.72, 0.42, 0.26), 0.40);
                roughness = 0.58;
            }
        #endif
        } else if (style == RM_CHAR_STYLE_TEETH ||
                   style == RM_CHAR_STYLE_DENTAL_ENAMEL) {
#ifndef OCTREE_CHARACTER_COMPACT_SHADE
            albedo *= 0.94 + 0.08 * rmDynUnitHash(rmDynHashCell(
                int(floor(local.y * 300.0)), 7, body.meta.x ^ 0x11u));
            roughness = 0.22;
            specStrength = 0.55;
            envStrength = 0.20;
        #endif
        } else if (style == RM_CHAR_STYLE_MUCOSA) {
            const float mucosaTone = charNoiseHigh.x * 0.5 + 0.5;
            if (charRegion == 18u || charRegion == 19u) {
                // Eyelid waterline / tear meniscus / caruncle: restrained
                // moist rose mucosa, soft specular and low-roughness film
                // without a bright white stripe.
                albedo = mix(vec3(0.47, 0.24, 0.21),
                             vec3(0.58, 0.31, 0.27), mucosaTone * 0.75 + 0.15);
                albedo *= 0.94 + 0.10 * mucosaTone;
                roughness = 0.16 + 0.035 * mucosaTone;
                metallic = 0.0;
                specStrength = 0.19 + 0.03 * mucosaTone;
                envStrength = 0.065 + 0.015 * mucosaTone;
                subsurfaceWrap = 0.48;
                subsurfaceStrength = 0.32;
                subsurfaceColor = vec3(0.50, 0.22, 0.18);
                microNormalStrength = 0.0;
            } else {
                // Vermilion lip surface: smooth muted rose with filtered
                // coherent micro-variation instead of periodic stripe noise.
                albedo *= 0.968 + 0.032 * mucosaTone;
                roughness = 0.34 + 0.055 * mucosaTone;
                specStrength = 0.26;
                envStrength = 0.085;
                subsurfaceWrap = 0.42;
                subsurfaceStrength = 0.24;
                subsurfaceColor = vec3(0.54, 0.15, 0.14);
            }
        } else if (style == RM_CHAR_STYLE_GUMS ||
                   style == RM_CHAR_STYLE_TONGUE ||
                   style == RM_CHAR_STYLE_DENTAL_PULP) {
#ifndef OCTREE_CHARACTER_COMPACT_SHADE
            const float bumps = 0.5 + 0.5 * sin(local.x * 700.0 + local.y * 620.0 +
                                                seed);
            albedo *= 0.90 + 0.14 * bumps;
            roughness = 0.28;
            specStrength = 0.38;
            envStrength = 0.14;
            subsurfaceWrap = 0.45;
            subsurfaceStrength = 0.28;
            subsurfaceColor = vec3(0.70, 0.18, 0.18);
            if (style == RM_CHAR_STYLE_TONGUE) {
                albedo *= 0.92;
                microNormalStrength = 0.0;
            }
        #endif
        } else if (style == RM_CHAR_STYLE_NAIL) {
            vec3 nailCenter = vec3(0.0);
            vec3 nailAlong = vec3(0.0, 0.0, 1.0);
            vec3 nailDorsal = vec3(0.0, 1.0, 0.0);
            float nailHalfLen = 0.004;
            float nailHalfWidth = 0.003;
            float nailHalfThick = 0.0005;
            bool haveFrame = false;
            if (charNailFrame < 20u) {
                vec4 nailN0, nailN1, nailN2;
                if (rmCharSkinNailFrame(bodyIndex, charNailFrame, nailN0,
                                        nailN1, nailN2)) {
                    haveFrame = true;
                    nailCenter = nailN0.xyz;
                    nailHalfLen = nailN0.w;
                    nailAlong = normalize(nailN1.xyz);
                    nailHalfWidth = nailN1.w;
                    nailDorsal = normalize(nailN2.xyz);
                    nailHalfThick = nailN2.w;
                }
            }
            float sCoord = 0.25;
            float uCoord = 0.0;
            if (haveFrame) {
                const vec3 nailSide =
                    normalize(cross(nailAlong, nailDorsal));
                sCoord = clamp(dot(hitPos - nailCenter, nailAlong) /
                               max(nailHalfLen, 1.0e-5), -1.25, 1.25);
                uCoord = clamp(dot(hitPos - nailCenter, nailSide) /
                               max(nailHalfWidth, 1.0e-5), -1.5, 1.5);
            }
            RmCharSkinData nailSkin;
            rmCharSkinRead(bodyIndex, charRegion, nailSkin);
            const bool nailModel = nailSkin.pigGlobalA.x > 0.5;
            const float melanin = nailModel
                ? clamp(nailSkin.regPigA.x + 0.5 * nailSkin.regPigA.y,
                        0.0, 1.0)
                : clamp(nailSkin.regB.y, 0.0, 1.0);
            const bool nailToe =
                (charNailFrame >= 5u && charNailFrame < 10u) ||
                charNailFrame >= 15u;
            const bool nailRight = charNailFrame >= 10u;
            const float nailRoughness = clamp(
                nailToe ? (nailRight ? nailSkin.nailRoughness.w
                                     : nailSkin.nailRoughness.z)
                        : (nailRight ? nailSkin.nailRoughness.y
                                     : nailSkin.nailRoughness.x),
                0.0, 1.0);
            const float lunulaVisibility = clamp(
                nailToe ? (nailRight ? nailSkin.nailLunula.w
                                     : nailSkin.nailLunula.z)
                        : (nailRight ? nailSkin.nailLunula.y
                                     : nailSkin.nailLunula.x),
                0.0, 1.0);
            // Underlying vascular bed colour influenced by skin melanin and
            // local capillary warmth; the translucent plate sits over it.
            const vec3 bedColor = mix(vec3(0.78, 0.40, 0.36),
                                      vec3(0.48, 0.25, 0.22),
                                      smoothstep(0.0, 1.0, melanin));
            const vec3 plateBase = mix(vec3(0.65, 0.50, 0.42),
                                       vec3(0.80, 0.65, 0.56),
                                       0.30 + 0.38 * (charNoiseLow.x * 0.5 + 0.5));
            // The nail bed covers the proximal ~77% of the plate by default;
            // the distal quarter is the free edge and remains unsupported.
            const float freeEdge = smoothstep(0.54, 0.88, sCoord);
            const float digitHash = fract(
                sin(float(charNailFrame) * 12.9898 + 4.1414) * 43758.5453);
            const float lunulaWidth = 0.22 + 0.26 * digitHash;
            const float lunulaSpan = 0.28 + 0.22 * digitHash;
            const float lunula = (1.0 - smoothstep(-0.90, -0.34, sCoord)) *
                (1.0 - smoothstep(lunulaWidth * 0.62,
                                  lunulaWidth + 0.26, abs(uCoord))) *
                (0.45 + 0.55 * lunulaVisibility) *
                (0.55 + 0.45 * digitHash) *
                (0.80 + 0.20 * lunulaSpan);
            const float lateral = smoothstep(0.62, 1.0, abs(uCoord));
            const float proximal = 1.0 - smoothstep(-0.98, -0.78, sCoord);
            const float longitudinal =
                charNoiseMid.x * 0.5 + 0.5;
            const float microStriation =
                charNoiseHigh.x * 0.5 + 0.5;
            vec3 nailColor = mix(bedColor, plateBase,
                                 0.34 + 0.28 * smoothstep(-0.25, 0.50, sCoord));
            // Subtle free-edge whitening and translucent ivory rim.
            nailColor = mix(nailColor, vec3(0.86, 0.79, 0.72),
                            freeEdge * (0.44 + 0.12 * nailRoughness));
            // Lunula emerges from the bed/plate relationship, with natural
            // digit-to-digit size/visibility variation rather than a painted
            // uniform white ellipse.
            nailColor = mix(nailColor, vec3(0.89, 0.78, 0.71),
                            lunula * (0.44 + 0.22 * lunulaVisibility));
            nailColor *= 1.0 - 0.17 * lateral * (1.0 - freeEdge) -
                         0.06 * proximal;
            nailColor *= 0.955 + 0.075 * longitudinal;
            nailColor *= 0.975 + 0.045 * microStriation;
            albedo = nailColor;
            roughness = clamp(
                mix(0.20, 0.46, nailRoughness) +
                    0.06 * longitudinal + 0.035 * freeEdge +
                    0.025 * lunula + 0.035 * lateral,
                0.16, 0.62);
            metallic = 0.0;
            specStrength = clamp(0.32 + 0.08 * (1.0 - nailRoughness) -
                                 0.05 * freeEdge, 0.16, 0.46);
            envStrength = 0.095 + 0.055 * (1.0 - nailRoughness);
            subsurfaceWrap = 0.32;
            subsurfaceStrength = 0.17 + 0.09 * (1.0 - nailRoughness);
            subsurfaceColor = mix(vec3(0.62, 0.31, 0.25),
                                  vec3(0.46, 0.24, 0.20),
                                  smoothstep(0.0, 1.0, melanin));
            detailAo *= 1.0 - 0.14 * lateral * (1.0 - freeEdge) -
                        0.08 * proximal;
            microNormalStrength = 0.0;
            if (haveFrame) {
                const vec3 nailSide = normalize(cross(nailAlong, nailDorsal));
                // Subtle longitudinal surface striation following the nail
                // frame instead of hash-cell speckle.
                N = normalize(N + nailSide * (charNoiseMid.y * 0.016 +
                                              charNoiseHigh.y * 0.012) +
                              nailDorsal * (charNoiseHigh.w * 0.008));
            }
        } else if (style == RM_CHAR_STYLE_CARTILAGE ||
                   style == RM_CHAR_STYLE_NUCLEUS_PULPOSUS ||
                   style == RM_CHAR_STYLE_BRAIN) {
#ifndef OCTREE_CHARACTER_COMPACT_SHADE
            albedo *= 0.92 + 0.12 * rmDynUnitHash(rmDynHashCell(
                int(floor(local.x * 260.0)), int(floor(local.y * 240.0)),
                body.meta.x ^ 0x55u));
            roughness = 0.26;
            specStrength = 0.42;
            envStrength = 0.18;
            subsurfaceWrap = 0.30;
            subsurfaceStrength = 0.20;
            subsurfaceColor = vec3(0.70, 0.82, 0.84);
        #endif
        }
#ifdef OCTREE_CHARACTER_COMPACT_SHADE
    }
#else
    } else if (type == RM_DYN_MORTAR_BLOCK || type == RM_DYN_MORTAR_LATTICE) {
        // Damp lime mortar with coarse per-cell grain and recessed-joint
        // cavity occlusion so joints read as masonry rather than flat grey.
        float grain = rmDynUnitHash(rmDynHashCell(
            int(floor(hitPos.x * 61.0 + hitPos.z * 47.0)),
            int(floor(hitPos.y * 59.0 + hitPos.z * 43.0)),
            body.meta.x ^ 0x2f1b3c4du));
        albedo *= 0.86 + 0.26 * grain;
        albedo *= 1.0 - 0.10 * wearMask;
        roughness = 0.94;
        specStrength = 0.025 + 0.025 * wearMask;
        envStrength = 0.018;
        detailAo *= 0.82;
    } else if (type == RM_DYN_BRICK_BLOCK) {
        // Fired clay brick: deterministic per-brick tone variation plus fine
        // speckle/pore breakup, semi-matte with a subtle grazing sheen and
        // pale exposed fracture-edge highlights on detached bricks.
        const int col = int(body.meta.y & 0xFFFFu);
        const int row = int((body.meta.y >> 16u) & 0xFFFFu);
        const uint brickSeed = body.meta.x ^ (body.meta.y * 0x9e3779b1u);
        float tone = rmDynUnitHash(rmDynHashCell(col, row, body.meta.x));
        float speckle = rmDynUnitHash(rmDynHashCell(
            int(floor(hitPos.x * 263.0 + hitPos.z * 149.0)),
            int(floor(hitPos.y * 257.0 + hitPos.z * 139.0)),
            body.meta.x ^ 0x7f4a7c15u));
        albedo *= 0.90 + 0.20 * tone;
        albedo *= 0.86 + 0.28 * speckle;
        albedo = mix(albedo, albedo * 1.20 + vec3(0.035, 0.024, 0.016),
                     wearMask * 0.65);
        roughness = clamp(0.64 + 0.19 * (0.5 + 0.5 * speckle) + 0.10 * wearMask,
                          0.48, 0.96);
        specStrength = 0.075 + 0.055 * wearMask;
        envStrength = 0.040 + 0.025 * wearMask;
        detailAo *= 1.0 - 0.06 * wearMask;
    } else {
        // Brick/mortar: procedural colour variation and a subtle grain
        // normal/colour perturbation. The mortar classification comes from the
        // same shared wall SDF sample the trace used.
        if (material == 2) {
            albedo = vec3(0.54, 0.50, 0.44);
            albedo *= 0.90 + 0.18 * rmDynUnitHash(
                rmDynHashCell(int(floor(hitPos.x * 127.0 + hitPos.z * 71.0)),
                              int(floor(hitPos.y * 113.0 + hitPos.z * 59.0)),
                              body.meta.x ^ 0x2f1b3c4du));
            roughness = 0.92;
            specStrength = 0.025 + 0.02 * wearMask;
            envStrength = 0.016;
            detailAo *= 0.84;
        } else {
            albedo *= 0.92 + 0.16 * rmDynUnitHash(
                rmDynHashCell(int(floor(hitPos.x * 73.0)),
                              int(floor(hitPos.y * 71.0)),
                              body.meta.x ^ 0x2f1b3c4du));
            // Fine deterministic grain breaks up the flat per-brick tint.
            float grain = rmDynUnitHash(rmDynHashCell(
                int(floor(hitPos.x * 311.0 + hitPos.z * 173.0)),
                int(floor(hitPos.y * 307.0 + hitPos.z * 149.0)),
                body.meta.x ^ 0x7f4a7c15u));
            albedo *= 0.90 + 0.20 * grain;
            albedo = mix(albedo, albedo * 1.18 + vec3(0.03, 0.022, 0.015),
                         wearMask * 0.55);
            roughness = 0.72 + 0.12 * (1.0 - grain) + 0.08 * wearMask;
            specStrength = 0.065 + 0.05 * wearMask;
            envStrength = 0.036 + 0.02 * wearMask;
        }
    }
#endif

    if (microNormalStrength > 0.0) {
        const vec3 localM = rmDynRotateInv(body.rot, hitPos - body.posType.xyz);
        const vec3 micro = vec3(sin(localM.y * 900.0 + localM.z * 300.0),
                                sin(localM.z * 820.0 + localM.x * 260.0),
                                sin(localM.x * 860.0 + localM.y * 280.0));
        N = normalize(N + micro * microNormalStrength);
    }
    vec3 toSun = normalize(-ubo.lightDirection);
    vec3 sunAtmo = atmosphereSunAttenuation(toSun, hitPos.y);
    vec3 ambientAtmo = atmosphereAmbientTint(toSun, hitPos.y);
    float dynamicCloudShadow = (sky.cloudsEnabled != 0u)
        ? cloudShadowAt(hitPos) : 0.0;
    const bool dynamicMoonOn = ubo.moonLight.directionEnabled.w > 0.5;
    const vec3 dynamicToMoon = dynamicMoonOn
        ? -normalize(ubo.moonLight.directionEnabled.xyz) : vec3(0.0, 1.0, 0.0);
    float dynamicMoonCloud = 0.0;
    if (dynamicMoonOn && ubo.moonLight.colorShadow.w > 0.5 &&
        sky.cloudsEnabled != 0u) {
        dynamicMoonCloud = 1.0 - cloudSunTransmittance(hitPos, dynamicToMoon);
    }
    // Ground contact darkening (bricks/fragments resting on the floor) and
    // analytic cavity/edge occlusion give ambient contact shading without an
    // extra ray-march pass; directional shadows remain ray-marched SDF casts.
    const float floorContact = smoothstep(0.0, 0.28, hitPos.y);
    if (!dustLike) detailAo *= mix(0.56, 1.0, floorContact);
    detailAo = clamp(detailAo, 0.30, 1.0);
    const float upFacing = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 skyAmbient = (sky.atmosphereEnabled != 0u && sky.atmosphereModel.x >= 0.5)
        ? atmosphereSkyEnvironment(normalize(vec3(N.x, 0.35 + 0.65 * upFacing, N.z) +
                                             vec3(0.0, 1.0e-3, 0.0)),
                                   toSun, hitPos.y)
        : mix(sky.horizonColor, sky.zenithColor, mix(0.35, 0.75, upFacing));
    skyAmbient = skyAmbient * (dustLike ? 0.72 : 0.55) +
                 vec3(0.11, 0.088, 0.064) * ambientAtmo;
    // Warm floor bounce fills the underside of falling bricks and mortar.
    skyAmbient += vec3(0.12, 0.082, 0.050) * clamp(-N.y, 0.0, 1.0) * (1.0 - floorContact);
    vec3 color = albedo * skyAmbient * detailAo;
    // Subtle ambient subsurface term keeps thin/translucent tissues alive in
    // shade without lifting dark skin toward saturated red.
    color += subsurfaceColor * skyAmbient * subsurfaceAmbient * detailAo;
    vec3 direct = vec3(0.0);
    vec3 specular = vec3(0.0);
    const uint directionalCount = ubo.lightCounts.x;
    const uint pointCount = ubo.lightCounts.y;
    const bool moonOn = ubo.moonLight.directionEnabled.w > 0.5;
    const uint lightCount = directionalCount + pointCount + (moonOn ? 1u : 0u);
    const bool shadowsOn = ubo.shadowsEnabled != 0u && castShadow;
    const uint prevSkip = rmDynamicShadowSkipBody;
    rmDynamicShadowSkipBody = bodyIndex;
    rmInheritedLodSize = 0.12;
    for (uint i = 0u; i < lightCount; ++i) {
        vec3 L;
        vec3 radiance;
        float shadowMaxT = 0.0;
        bool lightCasts = false;
        float softness = ubo.shadowSoftness;
        if (i < directionalCount) {
            DirectionalLightData light = ubo.directionalLights[i];
#ifndef OCTREE_NO_PROCEDURAL_SDF
            const float spotFactor =
                sceneDirectionalSpotFactor(light, hitPos, L) *
                sceneDirectionalSpotLiveGain(light);
            radiance = light.colorShadow.rgb * spotFactor;
            lightCasts = light.colorShadow.w > 0.5 && spotFactor > 0.001;
#else
            L = -normalize(light.directionEnabled.xyz);
            radiance = light.colorShadow.rgb;
            lightCasts = light.colorShadow.w > 0.5;
#endif
            shadowMaxT = (ubo.shadowMaxDistance > 0.0)
                ? min(ubo.shadowMaxDistance, max(ubo.farPlane, 1.0))
                : max(ubo.farPlane, 1.0);
        } else if (i == directionalCount && moonOn) {
            DirectionalLightData light = ubo.moonLight;
            L = -normalize(light.directionEnabled.xyz);
            radiance = light.colorShadow.rgb;
            lightCasts = light.colorShadow.w > 0.5;
            softness = light.params.y;
            shadowMaxT = (ubo.shadowMaxDistance > 0.0)
                ? min(ubo.shadowMaxDistance, max(ubo.farPlane, 1.0))
                : max(ubo.farPlane, 1.0);
        } else {
            uint pointIndex = i - directionalCount - (moonOn ? 1u : 0u);
            if (pointIndex >= pointCount) continue;
            PointLightData light = ubo.pointLights[pointIndex];
            vec3 delta = light.positionRange.xyz - hitPos;
            float d2 = dot(delta, delta);
            if (d2 < 1.0e-8) continue;
            float dist = sqrt(d2);
            float range = light.positionRange.w;
            if (range > 0.0 && dist > range) continue;
            L = delta / dist;
            radiance = light.colorShadow.rgb *
                       sceneLightAttenuation(light.attenuation.xyz, dist);
            shadowMaxT = max(dist - 1.0e-3, 0.0);
            lightCasts = false; // point shadows stay with the static octree path
        }
        const float ndlRaw = dot(N, L);
        float ndl = max(ndlRaw, 0.0);
        const bool sssLight = subsurfaceStrength > 0.0 ||
                              subsurfaceTransmission > 0.0;
        if (ndl <= 0.0 && !sssLight) continue;
        float visibility = 0.0;
        const vec3 shadowOrigin = hairHit
            ? hitPos + N * 0.0012 + L * 0.0004 : hitPos;
        if (shadowsOn && lightCasts && shadowMaxT > 0.0 && i < directionalCount + 1u) {
            int hint = 0;
            visibility = solidShadowTraceRange(shadowOrigin, N, L, shadowMaxT,
                                               RV_CLASS_SHADOW, 1.0, softness,
                                               hint);
        } else if (shadowsOn && lightCasts &&
                   type != RM_DYN_CHIP && type != RM_DYN_DUST) {
            visibility = rmDynamicOccluded(
                shadowOrigin + N * 0.004 + L * 0.002, L, shadowMaxT, bodyIndex)
                ? 1.0 : 0.0;
        }
        float lit = 1.0 - visibility;
        if (i == 0u && directionalCount > 0u) {
            radiance *= sunAtmo;
            lit *= (1.0 - dynamicCloudShadow);
        } else if (moonOn && i == directionalCount) {
            lit *= (1.0 - dynamicMoonCloud);
        }
        if (dustLike) {
            // Airborne dust scatters light forward through the cloud; the
            // Henyey-Greenstein lobe makes backlit puffs glow near the rim.
            const float phase = rmDynDustPhase(clamp(dot(-L, V), -1.0, 1.0), 0.62);
            const float scatter = 0.72 * phase + 0.16;
            direct += albedo * radiance * scatter * lit;
            specular += radiance * phase * 0.12 * lit;
            continue;
        }
        direct += albedo * radiance * ndl * lit;
        if (sssLight) {
            const float wrapNdl = max((ndlRaw + subsurfaceWrap) /
                                      (1.0 + subsurfaceWrap), 0.0);
            const float wrapped = max(wrapNdl - ndl, 0.0);
            // Thin-region forward transmission lobe (ears, eyelids, digits)
            // responds to backlighting while thick torso skin stays wrapped.
            const float backPhase = pow(clamp(dot(V, -L), 0.0, 1.0), 2.5);
            const float backScatter = backPhase * subsurfaceTransmission;
            // Tissue transmission traverses the thin local surface, so the
            // standard opaque SDF self-shadow must not completely extinguish
            // it; external lit visibility still modulates it slightly.
            const float transVisibility = mix(lit, 1.0, 0.80);
            direct += subsurfaceColor * radiance *
                      wrapped * subsurfaceStrength * lit;
            direct += subsurfaceColor * radiance * backScatter *
                      transVisibility;
        }
        if (ndl <= 0.0) continue;
        vec3 H = normalize(L + V);
        float ndh = max(dot(N, H), 0.0);
        float vdh = max(dot(V, H), 0.0);
        float shininess = mix(260.0, 7.0, clamp(roughness, 0.0, 1.0));
        float specNorm = (shininess + 2.0) / (8.0 * 3.14159265);
        float fresnelSpec = 0.04 + 0.96 * pow(1.0 - vdh, 5.0);
        float spec = pow(ndh, shininess) * specNorm * specStrength * fresnelSpec *
                     ndl * lit;
        // Exposed fracture/edge surfaces carry a subtle broad highlight.
        const float fractureSpec = pow(ndh, 22.0) * wearMask * 0.12 * ndl * lit;
        specular += radiance * (spec + fractureSpec);
        if (hairShading) {
            // Dual-lobe directional fibre response along the fibre tangent
            // (Kajiya-Kay-style sin(T,H) highlight) + root-shielded variation;
            // avoids isotropic plastic-cylinder highlights.
            vec3 Hh = normalize(L + V);
            float tdh = clamp(dot(hairTangent, Hh), -1.0, 1.0);
            float sinTH = sqrt(max(1.0 - tdh * tdh, 0.0));
            float roughC = clamp(roughness, 0.0, 1.0);
            float lobe1 = pow(sinTH, mix(210.0, 16.0, roughC));
            float lobe2 = pow(sinTH, mix(64.0, 6.0, roughC));
            float rootShade = mix(0.62, 1.0, smoothstep(0.0, 0.42, hairRootT));
            vec3 fibreSpec = (vec3(lobe1) +
                              vec3(1.0, 0.87, 0.72) * lobe2 * 0.34) *
                             (hairSpecAniso * 0.12 * ndl * lit * rootShade);
            specular += radiance * fibreSpec;
        }
    }
    rmDynamicShadowSkipBody = prevSkip;

    // Environment reflection (procedural sky), plus a real secondary dynamic
    // SDF reflection on the metallic projectile so fragments visibly mirror in
    // the sphere when one is nearby.
    vec3 reflDir = reflect(-V, N);
    vec3 env = atmosphereSkyEnvironment(reflDir, toSun, hitPos.y);
    if (type == RM_DYN_SPHERE && ubo.reflectionsEnabled != 0u) {
        vec3 rOrigin = hitPos + N * 0.006;
        RmDynHit refl = rmDynamicIntersect(rOrigin, reflDir, 0.0, 18.0, 72, false);
        if (refl.hit && refl.body != bodyIndex) {
            vec3 rh = rOrigin + reflDir * refl.t;
            vec3 rn = normalize(refl.normal);
            if (dot(rn, reflDir) > 0.0) rn = -rn;
            vec3 rAlb = rmDynamicAlbedoAt(refl.body, rh);
            float rSun = max(dot(rn, toSun), 0.0);
            vec3 rCol = rAlb * (ubo.lightColor * sunAtmo * rSun * 0.85 *
                                (1.0 - dynamicCloudShadow) + skyAmbient);
            env = mix(env, rCol, 0.82);
        }
    }
    float cosTheta = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = 0.04 + 0.96 * pow(1.0 - cosTheta, 5.0);
    float envFresnel = mix(fresnel, 1.0, metallic) * envStrength * detailAo;
    // Grazing rim response separates silhouettes from the background even
    // where the back rim light is partially occluded.
    vec3 rimAmbient = mix(sky.horizonColor, sky.zenithColor, 0.4) *
                      pow(1.0 - cosTheta, 3.5) * (dustLike ? 0.0 : 0.16);
    color += direct * mix(0.88, 1.0, detailAo) + specular + env * envFresnel +
             rimAmbient * albedo;
    if (dustLike) {
        // Soft dusty lift so the puffs read as airborne dust rather than
        // polished stone; deterministic noise avoids flat spheres.
        float h = rmDynUnitHash(body.meta.x);
        color = mix(color, color * 1.05 + vec3(0.025, 0.020, 0.014),
                    0.25 + 0.25 * h);
    }
    return max(color, vec3(0.0));
}

#endif // OCTREE_RAYMARCH_DYNAMIC_SHADE_GLSL
