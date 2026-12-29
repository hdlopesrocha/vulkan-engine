// Shared sparse surface-water GPU record layout + lookup helpers.
//
// Included by shaders/computation/weather/SurfaceWater*.comp (define
// SURFACE_WATER_COMPUTE before including) and by the fragment-side
// shaders/includes/weather/SurfaceWater.glsl. Word layout matches
// src/render/gpu/ssbo/SurfaceWaterGpu.hpp exactly:
//   words 0..51    params (13 x vec4)
//   words 40..     tile headers (4 words each)
//   words offsets.x.. cells (12 words each)
#ifndef SURFACE_WATER_COMMON_GLSL
#define SURFACE_WATER_COMMON_GLSL

const uint SW_HEADER_WORDS = 52u;
const uint SW_TILE_WORDS = 4u;
const uint SW_CELL_WORDS = 12u;
const uint SW_MAX_RAIN_PARTICLES = 32768u;

#ifdef SURFACE_WATER_COMPUTE
layout(std430, set = 0, binding = 0) buffer SurfaceWaterBlock { uint swWords[]; };
layout(std430, set = 0, binding = 1) buffer SurfaceWaterScratch { uint swScratch[]; };
layout(std430, set = 0, binding = 2) buffer SurfaceWaterRain { vec4 swRain[]; };
layout(std430, set = 0, binding = 3) buffer SurfaceWaterImpacts { uvec2 swImpacts[]; };
layout(std430, set = 0, binding = 10) buffer SurfaceWaterStats { uvec4 swStats[]; };
#else
layout(std430, set = 2, binding = 6) readonly buffer SurfaceWaterBlock { uint swWords[]; };
#endif

float swF(uint word) { return uintBitsToFloat(swWords[word]); }
int swI(uint word) { return floatBitsToInt(uintBitsToFloat(swWords[word])); }
vec4 swVec4(uint base) {
    return vec4(swF(base), swF(base + 1u), swF(base + 2u), swF(base + 3u));
}

#ifdef SURFACE_WATER_COMPUTE
void swSetF(uint word, float v) { swWords[word] = floatBitsToUint(v); }
void swSetScratchF(uint word, float v) { swScratch[word] = floatBitsToUint(v); }
float swScratchF(uint word) { return uintBitsToFloat(swScratch[word]); }
#endif

vec4 swParamGrid()    { return swVec4(0u); }
vec4 swParamDims()    { return swVec4(4u); }
vec4 swParamWeather() { return swVec4(8u); }
vec4 swParamPhysics() { return swVec4(12u); }
vec4 swParamWetness() { return swVec4(16u); }
vec4 swParamVisual()  { return swVec4(20u); }
vec4 swParamSimTime() { return swVec4(24u); }
vec4 swParamWind()    { return swVec4(32u); }
vec4 swParamRates()   { return swVec4(36u); }
vec4 swParamPrecipA() { return swVec4(40u); }
vec4 swParamPrecipB() { return swVec4(44u); }
vec4 swParamPrecipC() { return swVec4(48u); }

// Phase 6 shared spatial precipitation distribution. Uses the same global
// weather snapshot (humidity/cloud water/front/storm) as the cloud shader
// field, evaluated analytically at the cell world position (no textures).
// Returns 1.0 when weather evolution is disabled (legacy uniform rain).
float swSpatialPrecipAt(vec2 xz) {
    vec4 A = swParamPrecipA();
    if (A.w < 0.5) return 1.0;
    vec2 wkm = xz * 0.001;
    vec4 B = swParamPrecipB();
    vec2 fdir = vec2(B.x, B.y);
    float fl = max(length(fdir), 1.0e-4);
    fdir /= fl;
    float fDist = dot(wkm, fdir) - B.z;
    float frontBand = clamp(B.w, 0.0, 1.0) *
                      exp(-(fDist / 90.0) * (fDist / 90.0));
    vec4 C = swParamPrecipC();
    vec2 sDelta = wkm - vec2(C.y, C.z);
    float sRadius = max(C.w, 20.0);
    float storm = clamp(C.x, 0.0, 1.0) *
                  exp(-dot(sDelta, sDelta) / (sRadius * sRadius));
    float humidity = clamp(A.y, 0.0, 1.0);
    float water = clamp(A.z, 0.0, 1.0);
    float time = A.x;
    float wave = 0.5 + 0.5 * sin(wkm.x * 0.09 + time * 0.02 +
                                 sin(wkm.y * 0.11)) *
                             cos(wkm.y * 0.08 - time * 0.015);
    float local = (0.30 + 0.70 * humidity) * (0.35 + 0.65 * water) +
                  0.75 * frontBand + 0.95 * storm + (wave - 0.5) * 0.15;
    return clamp(local, 0.15, 1.6);
}

uint swCellsWordOffset() { return swWords[28]; }
uint swCellCount() { return swWords[29]; }
float swRegionMinY() { return swF(30u); }
float swRegionMaxY() { return swF(31u); }
float swEnabledGate() { return swF(39u); }

int swMod(int a, int m) {
    if (m <= 0) return 0;
    int r = a % m;
    return r < 0 ? r + m : r;
}

int swFloorDiv(int a, int b) {
    int q = a / b;
    int r = a % b;
    if (r < 0) --q;
    return q;
}

int swTileCells() { return max(int(swParamDims().z + 0.5), 1); }
int swPoolTilesX() { return max(int(swParamDims().x + 0.5), 1); }
int swPoolTilesZ() { return max(int(swParamDims().y + 0.5), 1); }

uint swTileSlot(ivec2 tc) {
    int px = swPoolTilesX();
    int pz = swPoolTilesZ();
    return uint(swMod(tc.x, px) + swMod(tc.y, pz) * px);
}

uint swTileHeaderBase(uint slot) {
    return SW_HEADER_WORDS + slot * SW_TILE_WORDS;
}

bool swTileFromWorldCell(ivec2 wc, out ivec2 tc, out ivec2 lc, out uint slot) {
    int tileCells = swTileCells();
    tc = ivec2(swFloorDiv(wc.x, tileCells), swFloorDiv(wc.y, tileCells));
    lc = ivec2(wc.x - tc.x * tileCells, wc.y - tc.y * tileCells);
    slot = swTileSlot(tc);
    uint hb = swTileHeaderBase(slot);
    if (swI(hb) != tc.x || swI(hb + 1u) != tc.y) return false;
    if (swWords[hb + 2u] == 0u) return false;
    return true;
}

uint swCellIndex(uint slot, ivec2 lc) {
    int tc = swTileCells();
    return slot * uint(tc * tc) + uint(lc.y * tc + lc.x);
}

uint swCellBaseWord(uint cellIndex) {
    return swCellsWordOffset() + cellIndex * SW_CELL_WORDS;
}

// Reads a baked cell from a uint word buffer (swWords or swScratch).
bool swReadCellFrom(bool scratch, ivec2 wc, out vec4 ground, out vec4 dyn,
                    out vec4 extra) {
    ivec2 tc, lc;
    uint slot;
    ground = vec4(0.0);
    dyn = vec4(0.0);
    extra = vec4(0.0);
    if (!swTileFromWorldCell(wc, tc, lc, slot)) return false;
    uint base = swCellBaseWord(swCellIndex(slot, lc));
    uint hb = swTileHeaderBase(slot);
    float gen = float(swWords[hb + 2u]);
#ifdef SURFACE_WATER_COMPUTE
    if (scratch) {
        if (base + 11u >= uint(swScratch.length())) return false;
        if (swScratchF(base + 11u) != gen) return false;
        ground = vec4(swScratchF(base), swScratchF(base + 1u),
                      swScratchF(base + 2u), swScratchF(base + 3u));
        dyn = vec4(swScratchF(base + 4u), swScratchF(base + 5u),
                   swScratchF(base + 6u), swScratchF(base + 7u));
        extra = vec4(swScratchF(base + 8u), swScratchF(base + 9u),
                     swScratchF(base + 10u), swScratchF(base + 11u));
        return true;
    }
#else
    if (scratch) { /* fragment path always reads the main buffer */ }
#endif
    if (base + 11u >= uint(swWords.length())) return false;
    if (swF(base + 11u) != gen) return false;
    ground = swVec4(base);
    dyn = swVec4(base + 4u);
    extra = swVec4(base + 8u);
    return true;
}

#ifdef SURFACE_WATER_COMPUTE
bool swReadCellScratch(ivec2 wc, out vec4 ground, out vec4 dyn, out vec4 extra) {
    return swReadCellFrom(true, wc, ground, dyn, extra);
}

uint swActiveRainCount() {
    vec4 w = swParamWeather();
    float intensity = clamp(w.x, 0.0, 4.0);
    float density = clamp(w.y, 0.0, 1.5);
    float amount = clamp(intensity * 0.75, 0.0, 1.5) * density * 0.85;
    uint count = uint(SW_MAX_RAIN_PARTICLES * clamp(amount, 0.0, 1.0));
    return min(count, SW_MAX_RAIN_PARTICLES);
}

uint swHash(uint x) {
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}
float swRand(inout uint state) {
    state = swHash(state + 0x9e3779b9u);
    return float(state & 0x00ffffffu) / 16777216.0;
}
#endif

#endif // SURFACE_WATER_COMMON_GLSL
