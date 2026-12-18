#ifndef LAND_BRUSH_GLSL
#define LAND_BRUSH_GLSL

// GPU port of src/geometry/octree/terrain/LandBrush.cpp: classify a terrain surface point into a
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
// Layer layout: the indices below mirror src/world/scenes/SceneMaterialTable.cpp. Source
// triples occupy [0, LAND_SOURCE_COUNT); generated mixer layers follow in
// sceneMixerDescs() order. Keep both files in sync when adding textures or
// mixers.
#include "../noise/Perlin2D.glsl"
#include "../BrushIndex.glsl"

const int LAND_BRUSH_INDEX = 255;
// NormalBrush sentinel (src/core/math/BrushMode.hpp NORMAL_BRUSH_INDEX). Resolved per
// node: keep only nodes facing +Y, the rest are discarded.
const int NORMAL_BRUSH = 254;

const int LAND_SOURCE_COUNT   = 113;
const int LAND_MIXER_FIRST    = LAND_SOURCE_COUNT;

const int LAND_UNDERGROUND    = -1;
const int LAND_ROCK           = 7;   // assets/textures/Rough_rock_021
const int LAND_SAND           = 8;   // assets/textures/Sand_007
const int LAND_SOFT_SAND      = 10;  // assets/textures/Sand_002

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
// The flat highland band is a linear Perlin palette over the dry natural
// ground textures. Mud, wet ground, wet pebbles and stone paths are NOT in
// this palette: the wet family is restricted to the shore palette below and
// the stone paths are painted by scene content, not by the Land Brush.
// Palette order (lush -> bare):
// Grass_001, Grass_003, Grass_004, Grass_005, Ground_Grass_001,
// Ground_Forest_003, Ground_Forest_002, Forest_Floor_004, Dead_leaves_001,
// Ground_Dirt_007, Dirt_006, Ground_Dirt_008, Pebbles_005, Pebbles_006,
// Canyon_Rock_001.
const int LAND_GROUND_GRASS        = 3;   // assets/textures/Grass_001
const int LAND_GROUND_GRASS_003    = 63;  // assets/textures/Grass_003
const int LAND_GROUND_GRASS_004    = 64;  // assets/textures/Grass_004
const int LAND_GROUND_GRASS_005    = 65;  // assets/textures/Grass_005
const int LAND_GROUND_GROUND_GRASS = 22;  // assets/textures/Ground_Grass_001
const int LAND_GROUND_FOREST_003   = 69;  // assets/textures/Ground_Forest_003
const int LAND_GROUND_FOREST_002   = 68;  // assets/textures/Ground_Forest_002
const int LAND_GROUND_FOREST_FLOOR = 67;  // assets/textures/Forest_Floor_004
const int LAND_GROUND_LEAVES       = 2;   // assets/textures/Dead_leaves_001
const int LAND_GROUND_DIRT         = 1;   // assets/textures/Ground_Dirt_007
const int LAND_GROUND_DIRT_006     = 66;  // assets/textures/Dirt_006
const int LAND_GROUND_BARE_DIRT    = 21;  // assets/textures/Ground_Dirt_008
const int LAND_GROUND_PEBBLES_005  = 49;  // assets/textures/Pebbles_005
const int LAND_GROUND_PEBBLES_006  = 50;  // assets/textures/Pebbles_006
const int LAND_GROUND_CANYON       = 15;  // assets/textures/Canyon_Rock_001
const int LAND_GROUND_COUNT        = 15;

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
    if (band == 12) return LAND_GROUND_PEBBLES_005;
    if (band == 13) return LAND_GROUND_PEBBLES_006;
    return LAND_GROUND_CANYON;
}

// Seam layer between highland palette entries `band` and `band + 1`. The
// first eleven seams are consecutive; the gravel/canyon tail reuses the
// repurposed slots (see sceneMixerDescs).
int landGroundSeam(int band) {
    if (band <= 10) return LAND_MIXER_FIRST + 5 + band;
    if (band == 11) return LAND_MIXER_FIRST + 5 + 11; // Soil + Gravel
    if (band == 12) return LAND_MIXER_FIRST + 5 + 17; // Gravel (Pebbles 005/006)
    if (band == 13) return LAND_MIXER_FIRST + 5 + 18; // Gravel + Rock
    return LAND_MIXER_FIRST + 5 + 10;
}

// ── Shore biomes ────────────────────────────────────────────────────────────
// Mud, wet ground, mud rocks and wet pebbles only exist close to the water
// line (<= LAND_WET_MAX_LEVEL). The palette runs wet -> dry so a shoreline
// transitions from mud into pebbles and beach sand before the dry highland
// palette takes over above the sand band.
const int LAND_SHORE_MUD        = 70;  // assets/textures/Mud_001
const int LAND_SHORE_WET_002    = 71;  // assets/textures/Ground_Wet_002
const int LAND_SHORE_WET_003    = 73;  // assets/textures/Ground_Wet_003
const int LAND_SHORE_MUD_ROCKS  = 48;  // assets/textures/Mud_Rocks_001
const int LAND_SHORE_WET_PEBBLES = 72; // assets/textures/Ground_Wet_Pebbles_001
const int LAND_SHORE_PEBBLES    = 49;  // assets/textures/Pebbles_005
const int LAND_SHORE_SAND       = 8;   // assets/textures/Sand_007
const int LAND_SHORE_SOFT_SAND  = 10;  // assets/textures/Sand_002
const int LAND_SHORE_COUNT      = 8;

const float LAND_WET_MAX_LEVEL = 6.0; // metres above the water line

int landShoreBase(int band) {
    if (band <= 0) return LAND_SHORE_MUD;
    if (band == 1) return LAND_SHORE_WET_002;
    if (band == 2) return LAND_SHORE_WET_003;
    if (band == 3) return LAND_SHORE_MUD_ROCKS;
    if (band == 4) return LAND_SHORE_WET_PEBBLES;
    if (band == 5) return LAND_SHORE_PEBBLES;
    if (band == 6) return LAND_SHORE_SAND;
    return LAND_SHORE_SOFT_SAND;
}

// Shore seam mapping: wet/wet slots 12..16, then the repurposed gravel/sand
// slots 19/20. The final sand->soft-sand boundary has no seam.
int landShoreSeam(int band) {
    if (band <= 4) return LAND_MIXER_FIRST + 5 + 12 + band;
    if (band == 5) return LAND_MIXER_FIRST + 5 + 19;
    if (band == 6) return LAND_MIXER_FIRST + 5 + 20;
    return landShoreBase(band);
}

float landShoreField(vec2 xz) {
    // Independent offset/scale from the highland field so shore patches do not
    // follow the inland biome contours.
    return landBiomeShape(xz * 0.0045 + vec2(-27.3, 13.8),
                          xz * 0.025 + vec2(8.1, -31.7));
}

int landShoreMaterial(vec2 xz) {
    const float kBlend = 0.18;
    float t = landShoreField(xz) * float(LAND_SHORE_COUNT);
    int band = clamp(int(floor(t)), 0, LAND_SHORE_COUNT - 1);
    float f = t - float(band);
    if (band + 1 < LAND_SHORE_COUNT && f > 1.0 - kBlend)
        return landShoreSeam(band);
    if (band > 0 && f < kBlend) return landShoreSeam(band - 1);
    return landShoreBase(band);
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
const int LAND_ROCK_BIOME_006 = 17;  // assets/textures/Rough_rock_006
const int LAND_ROCK_BIOME_018 = 24;  // assets/textures/Rough_rock_018
const int LAND_ROCK_BIOME_001 = 25;  // assets/textures/Rough_rock_001
const int LAND_ROCK_MOSS      = 74;  // assets/textures/Rock_Moss_001
const int LAND_ROCK_WET       = 47;  // assets/textures/Ground_Wet_Rocks_001
const int LAND_ROCK_CANYON    = 15;  // assets/textures/Canyon_Rock_001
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

// Rock seams follow the ground seam range (the legacy positional slot 27).
int landRockSeam(int band) {
    return LAND_MIXER_FIRST + 27 + band;
}

float landRockField(vec2 xz) {
    return landBiomeShape(xz * 0.0012 + vec2(11.7, -3.9),
                          xz * 0.012 + vec2(31.2, -17.6));
}

int landRockMaterial(vec2 xz, float height) {
    const float kBlend = 0.18; // fraction of a band that uses the mix layer

    float t = landRockField(xz) * float(LAND_ROCK_COUNT);
    int band = clamp(int(floor(t)), 0, LAND_ROCK_COUNT - 1);
    float f = t - float(band);

    // Wet rocks exist only at the water line. Above it the wet band and its
    // seams resolve to dry rock.
    if (height > LAND_WET_MAX_LEVEL) {
        int seamBand = (f > 1.0 - kBlend && band + 1 < LAND_ROCK_COUNT)
                           ? band
                           : ((band > 0 && f < kBlend) ? band - 1 : -1);
        if (band == 5 && seamBand < 0) return LAND_ROCK_BIOME_001;
        if (seamBand == 4) return LAND_ROCK_MOSS;
        if (seamBand == 5) return LAND_ROCK_CANYON;
    }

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
        brushIndex = landRockMaterial(pos.xz, pos.y);
    } else if (steepness < 0.985) {
        if (pos.y < softSandLevel) {
            brushIndex = landRockMaterial(pos.xz, pos.y);
        } else if (pos.y < sandLevel) {
            brushIndex = LAND_ROCK_MIX_SAND;
        } else {
            brushIndex = LAND_ROCK_MIX_GRASS;
        }
    } else if (pos.y < LAND_WET_MAX_LEVEL) {
        // Mud/wet family: only at the water line.
        brushIndex = landShoreMaterial(pos.xz);
    } else if (pos.y < sandLevel) {
        brushIndex = (pos.y < softSandLevel) ? LAND_SOFT_SAND : LAND_SAND;
    } else if (pos.y < sandLevel + 4.0) {
        brushIndex = LAND_GRASS_MIX_SAND;
    } else {
        // Dry highland palette: mud/wet and stone paths are excluded.
        brushIndex = landBiomeMaterial(pos.xz);
    }
    return brushIndex;
}

// Replace the LandBrush sentinel with the classified terrain material. The
// sentinel's MSB (procedural terrain) is preserved on the classified material.
int resolveLandBrush(in int brush, in vec3 pos, in vec3 normal) {
    if (brushBaseIndex(brush) != LAND_BRUSH_INDEX) return brush;
    const int m = landMaterialIndex(pos, normal);
    if (m <= LAND_UNDERGROUND) return m;
    return brushIsProcedural(brush) ? brushMakeProcedural(m) : m;
}

#endif // LAND_BRUSH_GLSL
