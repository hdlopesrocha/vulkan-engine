#ifndef LAND_BRUSH_GLSL
#define LAND_BRUSH_GLSL

// GPU port of utils/LandBrush.cpp: classify a terrain surface point into a
// material index from its world height, slope and — above the sand band — a
// Perlin biome field. Runs per vertex in OctreeTriangles.comp (where the
// surface position and normal are already computed) so the octree build never
// has to call SDF::getPosition for terrain.
//
// There is no snow climate band: the ground palette runs from the shoreline to
// the summit, and visible snow comes only from the dynamic weather layer
// (shaders/includes/weather/Snow.glsl), which samples the authored Snow_001
// material directly.
//
// Layer layout: the indices below mirror scenes/SceneMaterialTable.cpp. Source
// triples occupy [0, LAND_SOURCE_COUNT); generated mixer layers follow in
// sceneMixerDescs() order. Keep both files in sync when adding textures or
// mixers.
#include "../noise/Perlin2D.glsl"

const int LAND_BRUSH_INDEX = 255;
// NormalBrush sentinel (math/BrushMode.hpp NORMAL_BRUSH_INDEX). Resolved per
// node: keep only nodes facing +Y, the rest are discarded.
const int NORMAL_BRUSH = 254;

const int LAND_SOURCE_COUNT   = 113;
const int LAND_MIXER_FIRST    = LAND_SOURCE_COUNT;

const int LAND_UNDERGROUND    = -1;
const int LAND_ROCK           = 7;   // textures/Rough_rock_021
const int LAND_SAND           = 8;   // textures/Sand_007
const int LAND_SOFT_SAND      = 10;  // textures/Sand_002

// Generated land-transition layers (sceneMixerDescs order). Mixers 1
// (grass/snow) and 3 (rock/snow) stay in the table because the layer slots are
// positional, but LandBrush never selects them.
const int LAND_GRASS_MIX_SAND = LAND_MIXER_FIRST + 0;
const int LAND_ROCK_MIX_GRASS = LAND_MIXER_FIRST + 2;
const int LAND_ROCK_MIX_SAND  = LAND_MIXER_FIRST + 4;

// ── Terrain biomes ──────────────────────────────────────────────────────────
// Shared biome-field shape: two Perlin octaves give the broad patches and a
// higher-frequency third octave warps the band edges so the seams are organic
// instead of clean contour lines around the world origin. The tanh transfer
// flattens Perlin's bell-shaped value distribution so every palette band
// covers a similar share of the map instead of only the middle bands
// appearing.
float landBiomeShape(vec2 p, vec2 warpP) {
    float base = perlin2(p) + 0.5 * perlin2(p * 2.07 + vec2(19.3, -7.1));
    float warp = perlin2(warpP);
    float n = clamp((base * 0.6667 + warp * 0.12) * 1.9, -1.0, 1.0);
    return 0.5 + 0.5 * tanh(2.5 * n);
}

// ── Ground biomes ───────────────────────────────────────────────────────────
// The flat band is a linear Perlin palette over every natural ground texture
// in the material table (man-made structural packs, bark/wood, the weather-only
// snow layer and the authored lava pack are not terrain). Each band boundary
// uses a pre-generated TextureMixer seam. Palette order (lush -> bare):
// Grass_001, Grass_003, Grass_004, Grass_005, Ground_Grass_001,
// Ground_Forest_003, Ground_Forest_002, Forest_Floor_004, Dead_leaves_001,
// Ground_Dirt_007, Dirt_006, Ground_Dirt_008, Mud_001, Ground_Wet_002,
// Ground_Wet_003, Mud_Rocks_001, Ground_Wet_Pebbles_001, Pebbles_005,
// Pebbles_006, Stone_Path_001, Stone_Path_002, Stone_Path_003,
// Canyon_Rock_001.
const int LAND_GROUND_GRASS        = 3;   // textures/Grass_001
const int LAND_GROUND_GRASS_003    = 63;  // textures/Grass_003
const int LAND_GROUND_GRASS_004    = 64;  // textures/Grass_004
const int LAND_GROUND_GRASS_005    = 65;  // textures/Grass_005
const int LAND_GROUND_GROUND_GRASS = 22;  // textures/Ground_Grass_001
const int LAND_GROUND_FOREST_003   = 69;  // textures/Ground_Forest_003
const int LAND_GROUND_FOREST_002   = 68;  // textures/Ground_Forest_002
const int LAND_GROUND_FOREST_FLOOR = 67;  // textures/Forest_Floor_004
const int LAND_GROUND_LEAVES       = 2;   // textures/Dead_leaves_001
const int LAND_GROUND_DIRT         = 1;   // textures/Ground_Dirt_007
const int LAND_GROUND_DIRT_006     = 66;  // textures/Dirt_006
const int LAND_GROUND_BARE_DIRT    = 21;  // textures/Ground_Dirt_008
const int LAND_GROUND_MUD_001      = 70;  // textures/Mud_001
const int LAND_GROUND_WET_002      = 71;  // textures/Ground_Wet_002
const int LAND_GROUND_WET_003      = 73;  // textures/Ground_Wet_003
const int LAND_GROUND_MUD          = 48;  // textures/Mud_Rocks_001
const int LAND_GROUND_WET_PEBBLES  = 72;  // textures/Ground_Wet_Pebbles_001
const int LAND_GROUND_PEBBLES_005  = 49;  // textures/Pebbles_005
const int LAND_GROUND_PEBBLES_006  = 50;  // textures/Pebbles_006
const int LAND_GROUND_PATH_001     = 75;  // textures/Stone_Path_001
const int LAND_GROUND_PATH_002     = 76;  // textures/Stone_Path_002
const int LAND_GROUND_PATH_003     = 77;  // textures/Stone_Path_003
const int LAND_GROUND_CANYON       = 15;  // textures/Canyon_Rock_001
const int LAND_GROUND_COUNT        = 23;

int landGroundBase(int band) {
    if (band <= 0) return LAND_GROUND_GRASS;
    if (band == 1) return LAND_GROUND_GRASS_003;
    if (band == 2) return LAND_GROUND_GRASS_004;
    if (band == 3) return LAND_GROUND_GRASS_005;
    if (band == 4) return LAND_GROUND_GROUND_GRASS;
    if (band == 5) return LAND_GROUND_FOREST_003;
    if (band == 6) return LAND_GROUND_FOREST_002;
    if (band == 7) return LAND_GROUND_FOREST_FLOOR;
    if (band == 8) return LAND_GROUND_LEAVES;
    if (band == 9) return LAND_GROUND_DIRT;
    if (band == 10) return LAND_GROUND_DIRT_006;
    if (band == 11) return LAND_GROUND_BARE_DIRT;
    if (band == 12) return LAND_GROUND_MUD_001;
    if (band == 13) return LAND_GROUND_WET_002;
    if (band == 14) return LAND_GROUND_WET_003;
    if (band == 15) return LAND_GROUND_MUD;
    if (band == 16) return LAND_GROUND_WET_PEBBLES;
    if (band == 17) return LAND_GROUND_PEBBLES_005;
    if (band == 18) return LAND_GROUND_PEBBLES_006;
    if (band == 19) return LAND_GROUND_PATH_001;
    if (band == 20) return LAND_GROUND_PATH_002;
    if (band == 21) return LAND_GROUND_PATH_003;
    return LAND_GROUND_CANYON;
}

// Seam layer between ground palette entries `band` and `band + 1`: the 22
// ground seams start right after the five transition mixers.
int landGroundSeam(int band) {
    return LAND_MIXER_FIRST + 5 + band;
}

// Biome fields: ~600 m ground wavelength and ~830 m rock wavelength. With the
// expanded palettes this keeps every band a multi-hill patch instead of a thin
// stripe.
float landBiomeField(vec2 xz) {
    return landBiomeShape(xz * 0.0016, xz * 0.018 + vec2(4.7, 23.9));
}

int landBiomeMaterial(vec2 xz) {
    const float kBlend = 0.15; // fraction of a band that uses the mix layer

    float t = landBiomeField(xz) * float(LAND_GROUND_COUNT);
    int band = clamp(int(floor(t)), 0, LAND_GROUND_COUNT - 1);
    float f = t - float(band);

    if (band + 1 < LAND_GROUND_COUNT && f > 1.0 - kBlend)
        return landGroundSeam(band);
    if (band > 0 && f < kBlend) return landGroundSeam(band - 1);
    return landGroundBase(band);
}

// ── Rock biomes ─────────────────────────────────────────────────────────────
// Steep faces use a second, coarser Perlin field (different frequency and
// offsets, so the patterns are independent) over every rock texture in the
// material table. Palette order (soft -> hard): Rough_rock_021,
// Rough_rock_006, Rough_rock_018, Rough_rock_001, Rock_Moss_001,
// Ground_Wet_Rocks_001, Canyon_Rock_001.
const int LAND_ROCK_BIOME_006 = 17;  // textures/Rough_rock_006
const int LAND_ROCK_BIOME_018 = 24;  // textures/Rough_rock_018
const int LAND_ROCK_BIOME_001 = 25;  // textures/Rough_rock_001
const int LAND_ROCK_MOSS      = 74;  // textures/Rock_Moss_001
const int LAND_ROCK_WET       = 47;  // textures/Ground_Wet_Rocks_001
const int LAND_ROCK_CANYON    = 15;  // textures/Canyon_Rock_001
const int LAND_ROCK_COUNT     = 7;

int landRockBase(int band) {
    if (band <= 0) return LAND_ROCK;  // Rough_rock_021
    if (band == 1) return LAND_ROCK_BIOME_006;
    if (band == 2) return LAND_ROCK_BIOME_018;
    if (band == 3) return LAND_ROCK_BIOME_001;
    if (band == 4) return LAND_ROCK_MOSS;
    if (band == 5) return LAND_ROCK_WET;
    return LAND_ROCK_CANYON;
}

// Rock seams follow the 22 ground seams.
int landRockSeam(int band) {
    return LAND_MIXER_FIRST + 27 + band;
}

float landRockField(vec2 xz) {
    return landBiomeShape(xz * 0.0012 + vec2(11.7, -3.9),
                          xz * 0.012 + vec2(31.2, -17.6));
}

int landRockMaterial(vec2 xz) {
    const float kBlend = 0.18; // fraction of a band that uses the mix layer

    float t = landRockField(xz) * float(LAND_ROCK_COUNT);
    int band = clamp(int(floor(t)), 0, LAND_ROCK_COUNT - 1);
    float f = t - float(band);

    if (band + 1 < LAND_ROCK_COUNT && f > 1.0 - kBlend)
        return landRockSeam(band);
    if (band > 0 && f < kBlend) return landRockSeam(band - 1);
    return landRockBase(band);
}

int landMaterialIndex(in vec3 pos, in vec3 normal) {
    vec3 n = normalize(normal);
    float steepness = dot(vec3(0.0, 1.0, 0.0), n);
    const float sandLevel = 16.0;
    const float softSandLevel = 2.0;
    int brushIndex;

    if (steepness <= 0.01) {
        brushIndex = LAND_UNDERGROUND;
    } else if (steepness < 0.980) {
        brushIndex = landRockMaterial(pos.xz);
    } else if (steepness < 0.985) {
        if (pos.y < softSandLevel) {
            brushIndex = landRockMaterial(pos.xz);
        } else if (pos.y < sandLevel) {
            brushIndex = LAND_ROCK_MIX_SAND;
        } else {
            brushIndex = LAND_ROCK_MIX_GRASS;
        }
    } else if (pos.y < softSandLevel) {
        brushIndex = LAND_SOFT_SAND;
    } else if (pos.y < sandLevel) {
        brushIndex = LAND_SAND;
    } else if (pos.y < sandLevel + 4.0) {
        brushIndex = LAND_GRASS_MIX_SAND;
    } else {
        // Ground covers every height above the sand band: no snow climate
        // band, so the Perlin biome palette runs to the summit.
        brushIndex = landBiomeMaterial(pos.xz);
    }
    return brushIndex;
}

// Replace the LandBrush sentinel with the classified terrain material.
int resolveLandBrush(in int brush, in vec3 pos, in vec3 normal) {
    return (brush == LAND_BRUSH_INDEX) ? landMaterialIndex(pos, normal) : brush;
}

#endif // LAND_BRUSH_GLSL
