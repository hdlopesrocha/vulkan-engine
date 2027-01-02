#ifndef PROC3_STADIUM_COMPACT_GLSL
#define PROC3_STADIUM_COMPACT_GLSL

#if !defined(OCTREE_PROCEDURAL_GEOMETRY_ONLY) && !defined(OCTREE_NO_PROCEDURAL_SDF)

// Dedicated Football Stadium profile behaviour. The canonical authored
// profiles occupy slots 113..166, while scene material/brush bases 199..252
// map one-to-one onto those profile IDs (see Proc3Math.glsl). This file is
// pure GLSL (no bindings) so the same evaluator feeds the live scene shading
// path and the procedural preview/bake compute shaders. The 288-byte
// ProceduralTextureParamsGpu layout and coordinate semantics are unchanged:
// stadium identity is carried by header.x (material base) and mapped to the
// canonical profile ID for the material-specific helpers below.
//
// Material-specific microgeometry is intentionally analytic and periodic:
// features are band-limited by the shared qPixel Nyquist budget, use the same
// continuous 3D coordinate as the base recipe, and only perturb shading
// height/roughness/albedo (the geometric SDF field stays geometry-authored).

// Appended slot ids (mirrors assets/materials/stadium.vkprocedural order).
const int PROC3_ST_CONCRETE_CAST = 113;
const int PROC3_ST_CONCRETE_EXPOSED = 114;
const int PROC3_ST_CONCRETE_ROOF = 115;
const int PROC3_ST_CONCRETE_KERB = 116;
const int PROC3_ST_CONCRETE_PAVING = 117;
const int PROC3_ST_ASPHALT = 118;
const int PROC3_ST_METAL_PAINTED = 119;
const int PROC3_ST_METAL_DARK = 120;
const int PROC3_ST_METAL_GALVANISED = 121;
const int PROC3_ST_METAL_WEATHERED = 122;
const int PROC3_ST_METAL_POLISHED = 123;
const int PROC3_ST_METAL_CHROME = 124;
const int PROC3_ST_GLASS_ARCH = 125;
const int PROC3_ST_GLASS_CLEAR = 126;
const int PROC3_ST_ACRYLIC_ROOF = 127;
const int PROC3_ST_POLYMER_SEAT = 128;
const int PROC3_ST_PAINT_WHITE = 129;
const int PROC3_ST_PAINT_YELLOW = 130;
const int PROC3_ST_PAINT_BLUE = 131;
const int PROC3_ST_PAINT_RED = 132;
const int PROC3_ST_LED_DISPLAY = 133;
const int PROC3_ST_LED_LAMP = 134;
const int PROC3_ST_WOOD_FINISH = 135;
const int PROC3_ST_WOOD_DARK = 136;
const int PROC3_ST_WOOD_WEATHERED = 137;
const int PROC3_ST_BARK_BROADLEAF = 138;
const int PROC3_ST_BARK_CONIFER = 139;
const int PROC3_ST_FOLIAGE_BROADLEAF = 140;
const int PROC3_ST_FOLIAGE_CONIFER = 141;
const int PROC3_ST_FOLIAGE_SHRUB = 142;
const int PROC3_ST_GRASS_GROUND = 143;
const int PROC3_ST_GRASS_DRY = 144;
const int PROC3_ST_FLOWER = 145;
const int PROC3_ST_SOIL = 146;
const int PROC3_ST_ROCK = 147;
const int PROC3_ST_FABRIC = 148;
const int PROC3_ST_CERAMIC_GLAZED = 149;
const int PROC3_ST_CERAMIC_FLOOR = 150;
const int PROC3_ST_INTERIOR_FLOOR = 151;
const int PROC3_ST_INTERIOR_WALL = 152;
const int PROC3_ST_INTERIOR_CEILING = 153;
const int PROC3_ST_GOAL_FRAME = 154;
const int PROC3_ST_GOAL_NET = 155;
const int PROC3_ST_MIRROR = 156;
const int PROC3_ST_LAMP_HOUSING = 157;
const int PROC3_ST_FABRIC_BLUE = 158;
const int PROC3_ST_FABRIC_TEAL = 159;
const int PROC3_ST_FABRIC_RED = 160;
const int PROC3_ST_FABRIC_GREY = 161;
const int PROC3_ST_LED_GREEN = 162;
const int PROC3_ST_LED_BLUE = 163;
const int PROC3_ST_LED_CYAN = 164;
const int PROC3_ST_LED_AMBER = 165;
const int PROC3_ST_LED_RED = 166;

// Compact-live strict Nyquist detail filter. The shared log2 octave budget
// keeps full amplitude up to 0.707 cycles/pixel and reaches zero only at
// 1.414 cycles/pixel, which allows above-Nyquist stadium micro waves to alias
// into screen-space bump normals and albedo/roughness. Full detail is kept
// through 0.20 cycles/pixel and smoothly fades to zero at Nyquist (0.50).
float proc3StadiumDetailFade(float frequency, float qPixel) {
    if (!(qPixel > 1.0e-7)) return 1.0;
    const float cyclesPerPixel = max(abs(frequency), 1.0e-5) * qPixel;
    return 1.0 - smoothstep(0.20, 0.50, cyclesPerPixel);
}

// Compact-live acrylic roof optical response (profile 127): translucent
// polycarbonate lowers opaque diffuse reflectance/opacity as the profile glaze
// rises while preserving tint and panel detail, and lifts Fresnel/sky
// reflection so day readability/transparency survives without a global
// exposure or lighting change.
void proc3StadiumCompactAcrylicOptical(const ProceduralTextureParamsGpu p,
                                       inout vec3 albedo,
                                       inout float opacity,
                                       inout float reflectionStrength) {
    const float glaze = clamp(p.surfaceB.w, 0.0, 1.0);
    albedo *= mix(1.0, 0.18, glaze);
    opacity *= mix(1.0, 0.34, glaze);
    reflectionStrength = max(reflectionStrength,
                             mix(0.52, 0.84, glaze));
}

// Compact-live live-profile metalness (mirrors Proc3Appearance.glsl formula)
// because the flat cache has no metallic texture channel.
float proc3StadiumCompactMetallic(const ProceduralTextureParamsGpu p) {
    return clamp(p.surfaceA.z, 0.0, 1.0) *
           (1.0 - 0.35 * clamp(p.surfaceA.w, 0.0, 1.0));
}

#define PROC3_STADIUM_DETAIL_FADE(f, q) proc3StadiumDetailFade((f), (q))

// Geometry-aware weathering controls. Defaults are deliberately subtle so a
// clean, operational venue remains the baseline. The scene packs artistic
// controls into the three unused words of UniformObject.surfaceRuntime (no
// GPU layout change): y=dust|dirt<<8|moisture<<16|rain<<24,
// z=sun|oxidation<<8|scratches<<16|wear<<24,
// w=intensity|variation<<8|enabled<<16.
struct Proc3WeatherControls {
    float intensity;
    float dust;
    float dirt;
    float moisture;
    float rain;
    float sun;
    float oxidation;
    float scratches;
    float wear;
    float variation;
    float enabled;
};

Proc3WeatherControls proc3StadiumWeatherDisabled() {
    Proc3WeatherControls c;
    c.intensity = 0.0;
    c.dust = 0.0; c.dirt = 0.0; c.moisture = 0.0; c.rain = 0.0;
    c.sun = 0.0; c.oxidation = 0.0; c.scratches = 0.0; c.wear = 0.0;
    c.variation = 0.0; c.enabled = 0.0;
    return c;
}

Proc3WeatherControls proc3StadiumWeatherDefaults() {
    Proc3WeatherControls c;
    c.intensity = 0.55;
    c.dust = 0.38; c.dirt = 0.35; c.moisture = 0.32; c.rain = 0.28;
    c.sun = 0.42; c.oxidation = 0.35; c.scratches = 0.30; c.wear = 0.38;
    c.variation = 0.50; c.enabled = 1.0;
    return c;
}

Proc3WeatherControls proc3StadiumDecodeWeather(uvec4 runtime) {
    // Bit 1 of x is an internal preview/Lab opt-out; scene UBOs only use bit 0
    // for the geometric Surface Effects gate, so authored scenes with zero
    // y/z/w get the subtle default weathering controls.
    if ((runtime.x & 2u) != 0u) return proc3StadiumWeatherDisabled();
    const uint y = runtime.y;
    const uint z = runtime.z;
    const uint w = runtime.w;
    if ((w & (1u << 17u)) != 0u) return proc3StadiumWeatherDisabled();
    if ((y | z | w) == 0u) return proc3StadiumWeatherDefaults();
    Proc3WeatherControls c;
    c.dust = float(y & 255u) / 255.0;
    c.dirt = float((y >> 8u) & 255u) / 255.0;
    c.moisture = float((y >> 16u) & 255u) / 255.0;
    c.rain = float((y >> 24u) & 255u) / 255.0;
    c.sun = float(z & 255u) / 255.0;
    c.oxidation = float((z >> 8u) & 255u) / 255.0;
    c.scratches = float((z >> 16u) & 255u) / 255.0;
    c.wear = float((z >> 24u) & 255u) / 255.0;
    c.intensity = float(w & 255u) / 255.0;
    c.variation = float((w >> 8u) & 255u) / 255.0;
    c.enabled = ((w >> 16u) & 1u) != 0u ? 1.0 : 0.0;
    return c;
}

bool proc3StadiumSlot(const ProceduralTextureParamsGpu p) {
    return proc3StadiumMaterialSlot(p);
}

int proc3StadiumId(const ProceduralTextureParamsGpu p) {
    return proc3StadiumProfileId(p);
}

bool proc3StadiumIsConcrete(int id) { return id >= 113 && id <= 117; }
bool proc3StadiumIsAsphalt(int id) { return id == 118; }
bool proc3StadiumIsMetal(int id) {
    return (id >= 119 && id <= 124) || id == 154 || id == 156 || id == 157;
}
bool proc3StadiumIsPaintedMetal(int id) {
    return id == 119 || id == 120 || id == 154 || id == 157;
}
bool proc3StadiumIsBareMetal(int id) {
    return id == 121 || id == 122 || id == 123 || id == 124 || id == 156;
}
bool proc3StadiumIsOptical(int id) { return id >= 125 && id <= 127; }
bool proc3StadiumIsPolymer(int id) { return id == 128; }
bool proc3StadiumIsPaint(int id) { return id >= 129 && id <= 132; }
bool proc3StadiumIsLed(int id) { return id == 133 || id == 134 || (id >= 162 && id <= 166); }
bool proc3StadiumIsWood(int id) { return id >= 135 && id <= 137; }
bool proc3StadiumIsBark(int id) { return id == 138 || id == 139; }
bool proc3StadiumIsVegetation(int id) {
    return (id >= 140 && id <= 145) || id == 155;
}
bool proc3StadiumIsInterior(int id) {
    return (id >= 148 && id <= 153) || (id >= 158 && id <= 161) ||
           id == 146 || id == 147;
}

// Material-specific microgeometry: one deterministic scalar height field in
// [-1,1]. Every frequency is an integer cycle rate over the shared continuous
// q coordinate; each term fades continuously through the Nyquist budget so no
// additional coordinate frame, texture fetch or abrupt LOD switch is added.
float proc3StadiumMicroHeight(const ProceduralTextureParamsGpu p, int id,
                              vec3 q, float qPixel) {
    const float seed = float(p.header.w % 100000u);
    const float detail = clamp(p.surfaceB.y, 0.0, 1.0);
    const float poro = clamp(p.shapeC.y, 0.0, 1.0);
    const float crack = clamp(p.shapeC.z, 0.0, 1.0);
    const float bump = clamp(p.shapeB.w, 0.0, 2.0);
    float h = 0.0;
    if (proc3StadiumIsConcrete(id)) {
        const float fPore = 92.0;
        const float fAgg = 46.0;
        const float fMicro = 170.0;
        const float wPore = PROC3_STADIUM_DETAIL_FADE(fPore, qPixel);
        const float wAgg = PROC3_STADIUM_DETAIL_FADE(fAgg, qPixel);
        const float wMicro = PROC3_STADIUM_DETAIL_FADE(fMicro, qPixel);
        const float pore = proc3Wave(q, vec3(fPore), seed + 101.0);
        const float agg = proc3Wave(q, vec3(fAgg), seed + 103.0);
        const float micro = proc3Wave1(q, fMicro, seed + 107.0);
        const float crackField = proc3Wave(q, vec3(19.0, 13.0, 17.0), seed + 109.0);
        const float hairline = smoothstep(0.07, 0.0, abs(crackField)) * crack;
        // Pores recess (negative), aggregate grains protrude slightly; low
        // contrast so cached normals stay restrained and away from chevrons.
        h = -max(pore, 0.0) * (0.22 + 0.26 * poro) * wPore +
            agg * (0.15 + 0.10 * detail) * wAgg +
            micro * detail * 0.07 * wMicro -
            hairline * 0.10;
        if (id == PROC3_ST_CONCRETE_ROOF) h *= 0.78;
        if (id == PROC3_ST_CONCRETE_PAVING) h *= 0.72;
    } else if (proc3StadiumIsAsphalt(id)) {
        const float f1 = 118.0;
        const float f2 = 210.0;
        const float f3 = 58.0;
        const float w1 = PROC3_STADIUM_DETAIL_FADE(f1, qPixel);
        const float w2 = PROC3_STADIUM_DETAIL_FADE(f2, qPixel);
        const float w3 = PROC3_STADIUM_DETAIL_FADE(f3, qPixel);
        const float agg = proc3Wave(q, vec3(f1), seed + 111.0);
        const float fine = proc3Wave(q, vec3(f2), seed + 113.0);
        const float repair = proc3Wave(q, vec3(f3), seed + 127.0);
        h = agg * 0.42 * w1 + fine * 0.22 * w2 + repair * 0.10 * w3;
    } else if (proc3StadiumIsMetal(id)) {
        // Anisotropic brushed streaks + sparse fine scratches (not isotropic).
        const float fBrush = 96.0;
        const float fFine = 230.0;
        const float wB = PROC3_STADIUM_DETAIL_FADE(fBrush, qPixel);
        const float wF = PROC3_STADIUM_DETAIL_FADE(fFine, qPixel);
        const float brush = proc3Wave(q, vec3(fBrush, 3.0, 19.0), seed + 131.0);
        const float fine = proc3Wave(q, vec3(5.0, 14.0, fFine), seed + 137.0);
        const float scratches = proc3Wave(q, vec3(12.0, 170.0, 7.0), seed + 139.0);
        const float scratchMask = smoothstep(0.72, 0.95, abs(scratches)) *
                                  (0.16 + 0.40 * clamp(p.shapeD.z, 0.0, 1.0)) *
                                  PROC3_STADIUM_DETAIL_FADE(170.0, qPixel);
        h = brush * 0.16 * wB + fine * 0.06 * wF - scratchMask * 0.10;
        if (proc3StadiumIsPaintedMetal(id)) h *= 0.62;
        if (id == PROC3_ST_METAL_CHROME || id == PROC3_ST_MIRROR) h *= 0.28;
        if (id == PROC3_ST_METAL_POLISHED) h *= 0.40;
    } else if (proc3StadiumIsOptical(id)) {
        const float fScratch = 190.0;
        const float fIrr = 74.0;
        const float wS = PROC3_STADIUM_DETAIL_FADE(fScratch, qPixel);
        const float wI = PROC3_STADIUM_DETAIL_FADE(fIrr, qPixel);
        const float scr = proc3Wave(q, vec3(13.0, fScratch, 9.0), seed + 149.0);
        const float irr = proc3Wave(q, vec3(fIrr), seed + 151.0);
        const float scratchMask = smoothstep(0.80, 0.98, abs(scr) +
                                             clamp(p.shapeD.z, 0.0, 1.0) * 0.12);
        h = irr * 0.06 * wI - scratchMask * (id == PROC3_ST_ACRYLIC_ROOF ? 0.13 : 0.09) * wS;
    } else if (proc3StadiumIsPolymer(id)) {
        const float fMould = 150.0;
        const float fFlow = 38.0;
        const float wM = PROC3_STADIUM_DETAIL_FADE(fMould, qPixel);
        const float wF = PROC3_STADIUM_DETAIL_FADE(fFlow, qPixel);
        const float mould = proc3Wave(q, vec3(fMould), seed + 157.0);
        const float flow = proc3Wave(q, vec3(fFlow, 8.0, 8.0), seed + 163.0);
        const float sc = proc3Wave(q, vec3(21.0, 132.0, 11.0), seed + 167.0);
        const float scMask = smoothstep(0.82, 0.98, abs(sc)) *
                             clamp(p.shapeD.z, 0.0, 1.0) *
                             PROC3_STADIUM_DETAIL_FADE(132.0, qPixel);
        h = mould * 0.12 * wM + flow * 0.10 * wF - scMask * 0.10;
    } else if (proc3StadiumIsPaint(id) || id == PROC3_ST_FLOWER) {
        const float fOrange = 64.0;
        const float fFine = 140.0;
        const float wO = PROC3_STADIUM_DETAIL_FADE(fOrange, qPixel);
        const float wF = PROC3_STADIUM_DETAIL_FADE(fFine, qPixel);
        h = proc3Wave(q, vec3(fOrange), seed + 173.0) * 0.055 * wO +
            proc3Wave(q, vec3(fFine), seed + 179.0) * 0.025 * wF;
    } else if (proc3StadiumIsLed(id)) {
        // Faint panel micro-relief; pixel structure is handled in emission.
        h = proc3Wave(q, vec3(64.0), seed + 181.0) * 0.05 *
            PROC3_STADIUM_DETAIL_FADE(64.0, qPixel);
    } else if (proc3StadiumIsWood(id)) {
        const float fFiber = 64.0;
        const float fFine = 160.0;
        const float wF = PROC3_STADIUM_DETAIL_FADE(fFiber, qPixel);
        const float wFine = PROC3_STADIUM_DETAIL_FADE(fFine, qPixel);
        const float grain = proc3Wave(q, vec3(fFiber, 3.0, 5.0), seed + 191.0);
        const float fine = proc3Wave(q, vec3(5.0, fFine, 7.0), seed + 193.0);
        h = grain * 0.12 * wF + fine * 0.04 * wFine;
    } else if (proc3StadiumIsBark(id)) {
        const float fRidge = 46.0;
        const float fFine = 140.0;
        const float wR = PROC3_STADIUM_DETAIL_FADE(fRidge, qPixel);
        const float wF = PROC3_STADIUM_DETAIL_FADE(fFine, qPixel);
        const float ridge = proc3Wave(q, vec3(fRidge, 4.0, fRidge), seed + 197.0);
        const float fine = proc3Wave(q, vec3(9.0, fFine, 9.0), seed + 199.0);
        h = ridge * 0.34 * wR + fine * 0.12 * wF;
    } else if (proc3StadiumIsVegetation(id)) {
        const float fLeaf = 54.0;
        const float fFine = 150.0;
        const float wL = PROC3_STADIUM_DETAIL_FADE(fLeaf, qPixel);
        const float wF = PROC3_STADIUM_DETAIL_FADE(fFine, qPixel);
        const float leaf = proc3Wave(q, vec3(fLeaf, 9.0, fLeaf), seed + 211.0);
        const float fine = proc3Wave(q, vec3(fFine, 18.0, fFine), seed + 223.0);
        h = leaf * (id == PROC3_ST_GOAL_NET ? 0.08 : 0.22) * wL +
            fine * 0.08 * wF;
    } else if (id == PROC3_ST_SOIL) {
        const float wS = PROC3_STADIUM_DETAIL_FADE(70.0, qPixel);
        const float wF = PROC3_STADIUM_DETAIL_FADE(150.0, qPixel);
        h = proc3Wave(q, vec3(70.0), seed + 227.0) * 0.28 * wS +
            proc3Wave(q, vec3(150.0), seed + 229.0) * 0.12 * wF;
    } else if (id == PROC3_ST_ROCK) {
        const float wStrat = PROC3_STADIUM_DETAIL_FADE(26.0, qPixel);
        const float wGrain = PROC3_STADIUM_DETAIL_FADE(86.0, qPixel);
        const float wCrack = PROC3_STADIUM_DETAIL_FADE(23.0, qPixel);
        const float strata = proc3Wave(q, vec3(12.0, 26.0, 15.0), seed + 233.0);
        const float grain = proc3Wave(q, vec3(86.0), seed + 239.0);
        const float crackF = proc3Wave(q, vec3(20.0, 17.0, 23.0), seed + 241.0);
        h = strata * 0.26 * wStrat + grain * 0.20 * wGrain -
            smoothstep(0.10, 0.0, abs(crackF)) * 0.18 * wCrack;
    } else if (id == PROC3_ST_FABRIC || (id >= 158 && id <= 161)) {
        const float fX = 132.0;
        const float fY = 146.0;
        const float wX = PROC3_STADIUM_DETAIL_FADE(fX, qPixel);
        const float wY = PROC3_STADIUM_DETAIL_FADE(fY, qPixel);
        h = proc3Wave(q, vec3(fX, 6.0, 6.0), seed + 251.0) * 0.10 * wX +
            proc3Wave(q, vec3(6.0, fY, 6.0), seed + 257.0) * 0.10 * wY;
    } else if (id == PROC3_ST_INTERIOR_WALL) {
        // Painted plaster/render wall: fine roller stipple only.
        const float wF = PROC3_STADIUM_DETAIL_FADE(110.0, qPixel);
        const float wL = PROC3_STADIUM_DETAIL_FADE(24.0, qPixel);
        h = proc3Wave(q, vec3(110.0, 104.0, 112.0), seed + 263.0) * 0.07 * wF +
            proc3Wave(q, vec3(22.0, 18.0, 24.0), seed + 269.0) * 0.05 * wL;
    } else if (id == PROC3_ST_INTERIOR_CEILING) {
        // Acoustic ceiling panels: fine perforation micro, no wavy relief.
        const float wF = PROC3_STADIUM_DETAIL_FADE(96.0, qPixel);
        const float wL = PROC3_STADIUM_DETAIL_FADE(24.0, qPixel);
        h = proc3Wave(q, vec3(96.0, 92.0, 100.0), seed + 263.0) * 0.05 * wF +
            proc3Wave(q, vec3(24.0, 20.0, 22.0), seed + 269.0) * 0.04 * wL;
    } else if (id == PROC3_ST_CERAMIC_GLAZED || id == PROC3_ST_CERAMIC_FLOOR ||
               id == PROC3_ST_INTERIOR_FLOOR || id == PROC3_ST_GOAL_NET) {
        // Ceramic tiles / floor / net cord: tiny glaze pinholes only.
        const float fPin = 124.0;
        const float wP = PROC3_STADIUM_DETAIL_FADE(fPin, qPixel);
        const float w58 = PROC3_STADIUM_DETAIL_FADE(58.0, qPixel);
        h = proc3Wave(q, vec3(fPin), seed + 263.0) * 0.05 * wP +
            proc3Wave(q, vec3(58.0), seed + 269.0) * 0.04 * w58;
    } else {
        const float fPin = 124.0;
        const float wP = PROC3_STADIUM_DETAIL_FADE(fPin, qPixel);
        const float w58 = PROC3_STADIUM_DETAIL_FADE(58.0, qPixel);
        h = proc3Wave(q, vec3(fPin), seed + 263.0) * 0.08 * wP +
            proc3Wave(q, vec3(58.0), seed + 269.0) * 0.06 * w58;
    }
    return clamp(h * (0.45 + 0.55 * bump) * (0.55 + 0.45 * detail), -1.0, 1.0);
}

// Geometry-aware weathering mask applied on top of the authored profile.
// worldNormal/worldPos are real scene values; hasWorld=0 disables geometry
// dependent terms (offline baking/preview only receives q).
void proc3StadiumApplyWeathering(const ProceduralTextureParamsGpu p,
                                 int id, vec3 q, vec3 worldPos,
                                 vec3 worldNormal, bool hasWorld,
                                 Proc3WeatherControls wc, float qPixel,
                                 inout Proc3Sample s) {
    if (!(wc.enabled > 0.5) || !(wc.intensity > 0.001)) return;
    const float seed = float(p.header.w % 100000u);
    const float I = clamp(wc.intensity, 0.0, 1.0);
    const vec3 N = normalize(worldNormal + vec3(1.0e-5));
    const float up = clamp(N.y, 0.0, 1.0);
    const float down = clamp(-N.y, 0.0, 1.0);
    const float vertical = clamp(1.0 - abs(N.y), 0.0, 1.0);
    // Continuous world-space macro variation (large 3-25 m patches), phase
    // anchored to world coordinates so adjacent octree chunks agree.
    vec3 wp = hasWorld ? worldPos : q;
    const float macroA = proc3Wave1(wp, 0.13, seed + 401.0) * 0.6 +
                         proc3Wave(wp, vec3(0.07, 0.11, 0.09), seed + 409.0) * 0.4;
    const float macroB = proc3Wave1(wp, 0.31, seed + 419.0) * 0.55 +
                         proc3Wave(wp, vec3(0.17, 0.23, 0.19), seed + 421.0) * 0.45;
    const float patchFactor = clamp(0.5 + 0.5 * macroB, 0.0, 1.0);
    const float variation = 0.65 + 0.70 * clamp(wc.variation, 0.0, 1.0) * patchFactor;
    const float streakFade = PROC3_STADIUM_DETAIL_FADE(23.0, qPixel);
    const float fineFade = PROC3_STADIUM_DETAIL_FADE(140.0, qPixel);

    // Material classification (drives how each environmental agent maps to
    // albedo/roughness/metallic/height).
    const bool porous = proc3StadiumIsConcrete(id) || proc3StadiumIsAsphalt(id) ||
                        id == PROC3_ST_SOIL || id == PROC3_ST_ROCK ||
                        proc3StadiumIsWood(id) || proc3StadiumIsBark(id);
    const bool metal = proc3StadiumIsMetal(id);
    const bool painted = proc3StadiumIsPaintedMetal(id) || proc3StadiumIsPaint(id);
    const bool optical = proc3StadiumIsOptical(id);
    const bool polymer = proc3StadiumIsPolymer(id);
    const bool veg = proc3StadiumIsVegetation(id) && id != PROC3_ST_GOAL_NET;
    const bool fabric = (id >= 148 && id <= 148) || (id >= 158 && id <= 161);

    // 1. Dust: upward faces and sheltered upward offsets; fine mineral film.
    if (hasWorld && wc.dust > 0.001) {
        const float dustWave = proc3Wave(wp, vec3(0.9, 0.45, 0.8), seed + 431.0) *
                               streakFade;
        const float dustMask = clamp((up * 0.85 + down * 0.15) *
                                     clamp(0.46 + 0.54 * dustWave +
                                           0.22 * macroA, 0.0, 1.0),
                                     0.0, 1.0) *
                               (0.35 + 0.65 * (1.0 - s.wet)) *
                               (polymer ? 0.42 : (optical ? 0.18 : 1.0)) *
                               I * wc.dust * variation;
        const float dustAmt = clamp(dustMask * 0.34, 0.0, 0.32);
        const vec3 dustColor = mix(vec3(0.42, 0.39, 0.33), vec3(0.55, 0.52, 0.45),
                                   patchFactor);
        s.albedo = mix(s.albedo, dustColor, dustAmt * (porous ? 0.62 : 0.48));
        s.roughness = clamp(mix(s.roughness, 0.92, dustAmt * 0.75), 0.02, 1.0);
        s.metallic *= 1.0 - dustAmt * (metal ? 0.55 : 0.18);
        s.ao *= 1.0 - dustAmt * 0.10;
        s.height = clamp(s.height + dustAmt * 0.035, 0.0, 1.0);
    }

    // 2. Dirt / crevice grime: crevices, joints, ground-contact and splash
    //    zones (independent from world-height-only masks).
    if (hasWorld && wc.dirt > 0.001) {
        const float crevice = clamp(s.jointWeight * 1.8 + s.accentWeight * 0.5 +
                                    smoothstep(0.62, 0.98, 1.0 - s.ao), 0.0, 1.0);
        const float ground = hasWorld ? exp(-max(worldPos.y, 0.0) * 0.35) : 0.0;
        const float splash = clamp(down * 0.45 + ground * 0.55, 0.0, 1.0);
        const float n = proc3Wave(wp, vec3(0.37, 0.71, 0.43), seed + 439.0) *
                        streakFade;
        const float dirtMask = clamp((crevice * 0.55 + splash * 0.45) *
                                     clamp(0.45 + 0.55 * n + 0.25 * macroA,
                                           0.0, 1.0),
                                     0.0, 1.0) *
                               (optical ? 0.16 : (polymer ? 0.55 : 1.0)) *
                               I * wc.dirt * variation;
        const float dirtAmt = clamp(dirtMask * 0.36, 0.0, 0.34);
        const vec3 dirtColor = vec3(0.105, 0.085, 0.060);
        s.albedo = mix(s.albedo, s.albedo * 0.42 + dirtColor * 0.58,
                       dirtAmt * (porous ? 0.82 : 0.62));
        s.roughness = clamp(mix(s.roughness, 0.90, dirtAmt * 0.85), 0.02, 1.0);
        s.metallic *= 1.0 - dirtAmt * 0.62;
        s.ao *= 1.0 - dirtAmt * 0.25;
    }

    // 3. Rain / moisture: exposed vertical faces + edges get gentle streaks,
    //    lower run-off darkening and evaporative mineral deposits; retained
    //    moisture lowers roughness (wet film) without flooding walls.
    if (hasWorld && (wc.rain > 0.001 || wc.moisture > 0.001)) {
        const float streak = (proc3Wave(wp,
            vec3(9.0, 0.34, 13.0), seed + 443.0) * 0.55 +
            proc3Wave(wp, vec3(4.0, 0.17, 7.0), seed + 449.0) * 0.45) *
            streakFade;
        const float verticalMask = vertical * clamp(0.55 + 0.45 * streak +
                                                    0.22 * macroA, 0.0, 1.0);
        const float runnel = smoothstep(0.30, 0.86, streak) * vertical;
        const float rainAmt = clamp(verticalMask * I * wc.rain * variation *
                                    (porous ? 0.80 : (optical ? 0.35 : 0.70)),
                                    0.0, 1.0);
        const float dampAmt = clamp((0.35 + 0.65 * clamp(macroB, 0.0, 1.0)) *
                                    I * wc.moisture * variation *
                                    (porous ? 1.0 : 0.55), 0.0, 1.0);
        const vec3 rainTint = vec3(0.075, 0.070, 0.062);
        s.albedo = mix(s.albedo, s.albedo * 0.66 + rainTint * 0.34,
                       rainAmt * 0.42);
        s.albedo *= 1.0 - dampAmt * 0.13;
        // Mineral evaporation lines (chalky, subtle) below exposed streaks.
        const float mineral = smoothstep(0.55, 0.95, runnel) *
                              clamp(I * wc.rain * 0.75, 0.0, 1.0) *
                              (optical ? 0.25 : 1.0);
        s.albedo = mix(s.albedo, vec3(0.66, 0.64, 0.59),
                       mineral * (porous ? 0.15 : 0.08));
        const float wetness = clamp((rainAmt * 0.55 + dampAmt * 0.55) *
                                    (porous ? 0.90 : 0.65), 0.0, 0.72);
        s.roughness = clamp(mix(s.roughness, 0.20, wetness * 0.55), 0.02, 1.0);
        s.wet = max(s.wet, wetness * 0.62);
        s.ao *= 1.0 - dampAmt * 0.08;
    }

    // 4. Sun exposure: gradual fading and warm/cool drift on exposed paints,
    //    polymers, sealed concrete and metals; sheltered crevices stay truer.
    if (wc.sun > 0.001) {
        const float exposure = clamp((0.55 + 0.45 * up) *
                                     (0.55 + 0.45 * macroA) *
                                     (1.0 - 0.35 * clamp(s.jointWeight, 0.0, 1.0)),
                                     0.0, 1.0);
        const float fade = clamp(I * wc.sun * variation * exposure *
                                 (painted ? 1.0 : (polymer ? 0.78 :
                                  (porous ? 0.42 : 0.32))),
                                 0.0, 1.0);
        const float luma = dot(s.albedo, vec3(0.2126, 0.7152, 0.0722));
        vec3 faded = mix(s.albedo, vec3(luma), 0.16 + 0.14 * fade) *
                     vec3(1.035, 1.015, 0.975);
        s.albedo = clamp(mix(s.albedo, faded, fade * 0.55), 0.0, 1.0);
        s.roughness = clamp(s.roughness + fade * (painted ? 0.07 : 0.035),
                            0.02, 1.0);
    }

    // 5. Metal aging: oxidation/rust patches in crevices/edges for bare and
    //    weathered metal; paint wear exposes underlying bare metal at edges.
    if (metal && hasWorld && (wc.oxidation > 0.001 || wc.wear > 0.001)) {
        const float edge = clamp(s.jointWeight * 1.4 + s.accentWeight * 0.5 +
                                 smoothstep(0.55, 0.95, 1.0 - s.ao), 0.0, 1.0);
        const float n = proc3Wave(wp, vec3(0.61, 0.83, 0.47), seed + 457.0) *
                        streakFade;
        const float oxMask = clamp((smoothstep(0.30, 0.88, 0.5 + 0.5 * n) *
                                    (0.35 + 0.65 * edge) + 0.22 * macroA),
                                   0.0, 1.0) *
                             I * wc.oxidation * variation *
                             (proc3StadiumIsBareMetal(id) ? 1.0 : 0.52);
        const float ox = clamp(oxMask * 0.52, 0.0, 0.55);
        const vec3 rust = mix(vec3(0.24, 0.095, 0.035), vec3(0.38, 0.17, 0.06),
                              patchFactor);
        s.albedo = mix(s.albedo, s.albedo * 0.30 + rust * 0.70, ox);
        s.roughness = clamp(mix(s.roughness, 0.82, ox), 0.02, 1.0);
        s.metallic *= 1.0 - ox * 0.92;
        s.ao *= 1.0 - ox * 0.10;
        if (painted) {
            const float wearN = proc3Wave(wp, vec3(1.7, 2.3, 1.9), seed + 461.0) *
                                fineFade;
            const float chip = smoothstep(0.52, 0.90, 0.5 + 0.5 * wearN +
                                          edge * 0.35) *
                               clamp(I * wc.wear * 0.95, 0.0, 1.0);
            const float paintLoss = clamp(chip * 0.40, 0.0, 0.40);
            s.albedo = mix(s.albedo, vec3(0.40, 0.42, 0.44), paintLoss);
            s.metallic = clamp(s.metallic + paintLoss * 1.1, 0.0, 0.94);
            s.roughness = clamp(mix(s.roughness, 0.35, paintLoss), 0.02, 1.0);
        }
    }

    // 6. Scratches / regular-use wear: fine directional scuffs on polymer
    //    seats, painted surfaces and glass; subtle edge lightening.
    if (hasWorld && wc.scratches > 0.001) {
        const float scN = proc3Wave(wp, vec3(18.0, 120.0, 9.0), seed + 463.0) *
                          fineFade;
        const float scMask = smoothstep(0.74, 0.97, abs(scN)) *
                             clamp(I * wc.scratches, 0.0, 1.0) *
                             (polymer ? 0.85 : (optical ? 0.45 :
                              (painted ? 0.70 : 0.32)));
        const float sc = scMask * 0.22;
        s.albedo = mix(s.albedo, min(s.albedo * 1.10 + vec3(0.035), vec3(1.0)), sc);
        s.roughness = clamp(s.roughness + sc * 0.22, 0.02, 1.0);
        s.height = clamp(s.height - sc * 0.02, 0.0, 1.0);
    }

    // 7. Surface wear: deposit light dust/use marks on seats and painted
    //    markings, subtle erosion on concrete edges, never uniform damage.
    if (hasWorld && wc.wear > 0.001) {
        const float useN = proc3Wave(wp, vec3(0.93, 1.31, 0.77), seed + 467.0) *
                           streakFade;
        const float wearMask = clamp((0.35 + 0.65 * clamp(0.5 + 0.5 * useN, 0.0, 1.0)) *
                                     (polymer ? 0.55 : (painted ? 0.62 :
                                      (porous ? 0.38 : 0.25))),
                                     0.0, 1.0) *
                               I * wc.wear * variation;
        const float wear = clamp(wearMask * 0.18, 0.0, 0.20);
        s.albedo = mix(s.albedo, mix(s.albedo, vec3(0.34, 0.32, 0.29), 0.35), wear);
        s.roughness = clamp(mix(s.roughness, 0.76, wear * 0.45), 0.02, 1.0);
        s.ao *= 1.0 - wear * 0.10;
        if (veg && !proc3StadiumIsBark(id)) {
            // Slight dirt at foliage/grass base, stronger near world ground.
            const float base = hasWorld ? exp(-max(worldPos.y, 0.0) * 0.8) : 0.0;
            s.albedo = mix(s.albedo, s.albedo * 0.72 + vec3(0.075, 0.06, 0.04),
                           clamp(base * wear * 1.2, 0.0, 0.25));
        }
    }

    // Small AO/contrast response to accumulated micro weathering.
    s.ao = clamp(s.ao, 0.10, 1.0);
    s.albedo = clamp(s.albedo, 0.0, 1.0);
    s.roughness = clamp(s.roughness, 0.02, 1.0);
    s.metallic = clamp(s.metallic, 0.0, 1.0);
    s.emissive = max(s.emissive, vec3(0.0));
}

// Emissive pixel structure for LED displays/lamps. Returns linear emission
// colour. LED display uses a regular pixel/subpixel grid with dark borders;
// lamp uses a smooth warm emitter with a subtle hotspot. The pattern fades to
// its average with distance so pixels never alias into noise.
vec3 proc3StadiumLedEmission(const ProceduralTextureParamsGpu p, int id,
                             vec3 q, float qPixel) {
    const float seed = float(p.header.w % 100000u);
    const vec3 emissionColor = max(p.colorD.rgb, vec3(0.0));
    if (id == PROC3_ST_LED_LAMP) {
        const float w = PROC3_STADIUM_DETAIL_FADE(14.0, qPixel);
        const float hot = 0.82 + 0.18 * proc3Wave(q, vec3(6.0), seed + 307.0) * w;
        return emissionColor * 1.4 * hot;
    }
    // 8 mm pixel pitch at patternScale ~10 cells/q-unit (q=meters).
    const float cells = max(8.0, floor(p.shapeA.x * 4.0 + 0.5));
    const vec3 cell = q * cells;
    const vec3 local = fract(cell) - vec3(0.5);
    const float px = max(abs(local.x), abs(local.y));
    const float pixelMask = 1.0 - smoothstep(0.28, 0.44, px);
    const float border = 1.0 - smoothstep(0.44, 0.49, px);
    const float lod = PROC3_STADIUM_DETAIL_FADE(cells, qPixel);
    const float mask = mix(0.36, pixelMask * (0.72 + 0.28 * border), lod);
    const float panelFade = 0.86 + 0.14 *
        proc3Wave(q, vec3(cells * 0.125), seed + 311.0) *
        PROC3_STADIUM_DETAIL_FADE(cells * 0.125, qPixel);
    return emissionColor * (1.6 * mask * panelFade + 0.05);
}

#endif // !OCTREE_PROCEDURAL_GEOMETRY_ONLY && !OCTREE_NO_PROCEDURAL_SDF
#endif // PROC3_STADIUM_COMPACT_GLSL
