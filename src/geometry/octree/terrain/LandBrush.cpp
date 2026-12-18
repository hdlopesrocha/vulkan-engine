#include "src/geometry/octree/terrain/LandBrush.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/math/Perlin2D.hpp"
#include "src/core/types/BrushMode.hpp"
#include "src/core/types/BrushIndex.hpp"

namespace landbrush {
namespace {

// Palette / mixer indices (mirror SceneMaterialTable.cpp and LandBrush.glsl).
// New material packs are appended after the original 26, so the generated
// mixer layers start at the current source-pack count (78 after the bark,
// roof-tile, stone, pavement, wood and ground-cover imports).
constexpr int kSourceCount = 113;
constexpr int kMixerFirst = kSourceCount;

// The grass/snow and rock/snow transition mixers stay in the material table
// (their layer slots are positional) but no longer classify anything: terrain
// has no snow climate band, the ground palette covers every height above sand.
constexpr int kGrassMixSand = kMixerFirst + 0;
constexpr int kRockMixGrass = kMixerFirst + 2;
constexpr int kRockMixSand = kMixerFirst + 4;

// Dry highland ground palette, ordered from lush to bare. Mud, wet ground,
// mud rocks, wet pebbles and the stone paths are deliberately absent: the wet
// family only exists in the shore palette below and stone paths are painted by
// scene content. Palette order:
//   Grass_001 .. Ground_Dirt_008, Pebbles_005, Pebbles_006, Canyon_Rock_001.
constexpr int kGroundPalette[] = {
    3, 63, 64, 65, 22, 69, 68, 67, 2, 1, 66, 21, 49, 50, 15};
// Ground seams start right after the five transition mixers. The highland and
// shore palettes reuse the existing positional slots (see sceneMixerDescs).
constexpr int kGroundSeamFirst = kMixerFirst + 5;
constexpr int kGroundCount =
    static_cast<int>(sizeof(kGroundPalette) / sizeof(kGroundPalette[0]));

// Shore palette: only selected at or below kWetMaxLevel (close to water).
constexpr int kShorePalette[] = {70, 71, 73, 48, 72, 49, 8, 10};
constexpr int kShoreCount =
    static_cast<int>(sizeof(kShorePalette) / sizeof(kShorePalette[0]));
constexpr float kWetMaxLevel = 6.0f; // metres above the water line

// Rock palette, ordered soft to hard: Rough_rock_021, Rough_rock_006,
// Rough_rock_018, Rough_rock_001, Rock_Moss_001, Ground_Wet_Rocks_001,
// Canyon_Rock_001.
constexpr int kRockPalette[] = {7, 17, 24, 25, 74, 47, 15};
// Rock seams keep the legacy positional start (mixer + 27), independent of the
// highland palette size.
constexpr int kRockSeamFirst = kMixerFirst + 27;
constexpr int kRockCount =
    static_cast<int>(sizeof(kRockPalette) / sizeof(kRockPalette[0]));

// Shared biome-field shape: two Perlin octaves give the broad patches and a
// higher-frequency third octave warps the band edges so the seams are organic
// instead of clean contour lines around the world origin. The tanh transfer
// flattens Perlin's bell-shaped value distribution so every palette band
// covers a similar share of the map instead of only the middle bands
// appearing.
float landBiomeShape(const glm::vec2& p, const glm::vec2& warpP) {
    const float base = Perlin2D::sample(p)
        + 0.5f * Perlin2D::sample(p * 2.07f + glm::vec2(19.3f, -7.1f));
    const float warp = Perlin2D::sample(warpP);
    const float n = std::clamp((base * 0.6667f + warp * 0.12f) * 1.9f,
                               -1.0f, 1.0f);
    return 0.5f + 0.5f * std::tanh(2.5f * n);
}

// Biome fields. The palettes hold 15 dry highland, 8 shore and 7 rock entries, so the
// fields run at a correspondingly longer wavelength (~600 m ground, ~830 m
// rock) to keep each band a multi-hill patch instead of a thin stripe. The
// higher-frequency warp still makes the seams organic.
float landBiomeField(const glm::vec2& xz) {
    return landBiomeShape(xz * 0.0016f, xz * 0.018f + glm::vec2(4.7f, 23.9f));
}

float landRockField(const glm::vec2& xz) {
    return landBiomeShape(xz * 0.0012f + glm::vec2(11.7f, -3.9f),
                          xz * 0.012f + glm::vec2(31.2f, -17.6f));
}

int landBiomeMaterial(const glm::vec2& xz) {
    constexpr float kBlend = 0.15f;

    const float t = landBiomeField(xz) * static_cast<float>(kGroundCount);
    const int band = std::clamp(static_cast<int>(std::floor(t)), 0, kGroundCount - 1);
    const float f = t - static_cast<float>(band);

    auto seam = [](int paletteBand) {
        if (paletteBand <= 10) return kGroundSeamFirst + paletteBand;
        if (paletteBand == 11) return kGroundSeamFirst + 11; // Soil + Gravel
        if (paletteBand == 12) return kGroundSeamFirst + 17; // Gravel 005/006
        return kGroundSeamFirst + 18;                        // Gravel + Rock
    };
    if (band + 1 < kGroundCount && f > 1.0f - kBlend)
        return seam(band);
    if (band > 0 && f < kBlend) return seam(band - 1);
    return kGroundPalette[band];
}

int landRockMaterial(const glm::vec2& xz, float height) {
    constexpr float kBlend = 0.18f;

    const float t = landRockField(xz) * static_cast<float>(kRockCount);
    const int band = std::clamp(static_cast<int>(std::floor(t)), 0, kRockCount - 1);
    const float f = t - static_cast<float>(band);

    // Wet rocks only at the water line; above it the wet band and its seams
    // resolve to dry rock.
    if (height > kWetMaxLevel) {
        const int seamBand =
            (band + 1 < kRockCount && f > 1.0f - kBlend)
                ? band
                : ((band > 0 && f < kBlend) ? band - 1 : -1);
        if (band == 5 && seamBand < 0) return kRockPalette[3]; // Rough_rock_001
        if (seamBand == 4) return kRockPalette[4];             // Rock_Moss_001
        if (seamBand == 5) return kRockPalette[6];             // Canyon_Rock_001
    }

    if (band + 1 < kRockCount && f > 1.0f - kBlend)
        return kRockSeamFirst + band;
    if (band > 0 && f < kBlend) return kRockSeamFirst + (band - 1);
    return kRockPalette[band];
}

int landShoreBase(int band) {
    if (band <= 0) return kShorePalette[0];
    if (band == 1) return kShorePalette[1];
    if (band == 2) return kShorePalette[2];
    if (band == 3) return kShorePalette[3];
    if (band == 4) return kShorePalette[4];
    if (band == 5) return kShorePalette[5];
    if (band == 6) return kShorePalette[6];
    return kShorePalette[7];
}

int landShoreSeam(int band) {
    if (band <= 4) return kGroundSeamFirst + 12 + band;
    if (band == 5) return kGroundSeamFirst + 19;
    if (band == 6) return kGroundSeamFirst + 20;
    return landShoreBase(band);
}

float landShoreField(const glm::vec2& xz) {
    return landBiomeShape(xz * 0.0045f + glm::vec2(-27.3f, 13.8f),
                          xz * 0.025f + glm::vec2(8.1f, -31.7f));
}

int landShoreMaterial(const glm::vec2& xz) {
    constexpr float kBlend = 0.18f;
    const float t = landShoreField(xz) * static_cast<float>(kShoreCount);
    const int band = std::clamp(static_cast<int>(std::floor(t)), 0, kShoreCount - 1);
    const float f = t - static_cast<float>(band);
    if (band + 1 < kShoreCount && f > 1.0f - kBlend)
        return landShoreSeam(band);
    if (band > 0 && f < kBlend) return landShoreSeam(band - 1);
    return landShoreBase(band);
}

} // namespace

int materialIndex(const glm::vec3& pos, const glm::vec3& normal) {
    const glm::vec3 n = glm::normalize(normal);
    const glm::vec2 xz(pos.x, pos.z);
    const float steepness = n.y;
    constexpr float kSandLevel = 16.0f;
    constexpr float kSoftSandLevel = 2.0f;

    if (steepness <= 0.01f) return kUnderground;
    if (steepness < 0.980f) return landRockMaterial(xz, pos.y);
    if (steepness < 0.985f) {
        if (pos.y < kSoftSandLevel) return landRockMaterial(xz, pos.y);
        if (pos.y < kSandLevel) return kRockMixSand;
        return kRockMixGrass;
    }
    // Mud/wet family: only at the water line.
    if (pos.y < kWetMaxLevel) return landShoreMaterial(xz);
    if (pos.y < kSandLevel) return (pos.y < kSoftSandLevel) ? kSoftSand : kSand;
    if (pos.y < kSandLevel + 4.0f) return kGrassMixSand;
    // Dry highland palette: mud/wet and stone paths are excluded.
    return landBiomeMaterial(xz);
}

float treeDensity(int material) {
    // One entry per consecutive ground-palette seam, in palette order. The
    // values average the two neighbours' densities.
    // Slots 0..20: highland seams, shore wet seams and the repurposed
    // gravel/sand slots. 21..26 (stone-path slots) are unused by the palette.
    static constexpr float kGroundSeamDensity[] = {
        0.55f, 0.55f, 0.55f, 0.55f, 0.64f, 0.72f, 0.81f, 0.95f, 0.75f,
        0.50f, 0.48f, 0.45f, 0.40f, 0.40f, 0.40f, 0.40f, 0.40f, 0.45f,
        0.225f, 0.325f, 0.20f};
    static constexpr float kRockSeamDensity[] = {
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    constexpr int groundSeamCount =
        static_cast<int>(sizeof(kGroundSeamDensity) / sizeof(kGroundSeamDensity[0]));
    constexpr int rockSeamCount =
        static_cast<int>(sizeof(kRockSeamDensity) / sizeof(kRockSeamDensity[0]));

    if (material >= kGroundSeamFirst && material < kGroundSeamFirst + groundSeamCount)
        return kGroundSeamDensity[material - kGroundSeamFirst];
    if (material >= kRockSeamFirst && material < kRockSeamFirst + rockSeamCount)
        return kRockSeamDensity[material - kRockSeamFirst];
    // Slope/height transition seams.
    if (material == kMixerFirst + 0) return 0.375f;  // grass / sand
    if (material == kMixerFirst + 2) return 0.275f;  // rock / grass
    if (material == kMixerFirst + 4) return 0.1f;    // rock / sand

    switch (material) {
    case 2:  // Dead_leaves_001: the dense-forest biome
        return 1.0f;
    case 67:  // Forest_Floor_004
        return 0.9f;
    case 68:  // Ground_Forest_002
    case 69:  // Ground_Forest_003
        return 0.72f;
    case 3:   // Grass_001
    case 22:  // Ground_Grass_001
    case 63:  // Grass_003
    case 64:  // Grass_004
    case 65:  // Grass_005
        return 0.55f;
    case 1:   // Ground_Dirt_007
    case 66:  // Dirt_006
        return 0.5f;
    case 21:  // Ground_Dirt_008
    case 48:  // Mud_Rocks_001
    case 49:  // Pebbles_005
    case 50:  // Pebbles_006
        return 0.45f;
    case 70:  // Mud_001
    case 71:  // Ground_Wet_002
    case 73:  // Ground_Wet_003
        return 0.4f;
    case 72:  // Ground_Wet_Pebbles_001
        return 0.35f;
    case 8:   // Sand_007
    case 10:  // Sand_002
        return 0.2f;
    case 75:  // Stone_Path_001
    case 76:  // Stone_Path_002
    case 77:  // Stone_Path_003
        return 0.12f;
    default:
        // Rock (including Rock_Moss_001), the rock seams and every
        // man-made/non-terrain layer.
        return 0.0f;
    }
}

int resolveVertexMaterial(int brush, const glm::vec3& pos,
                          const glm::vec3& normal) {
    const int base = brushBaseIndex(brush);
    if (base == kLandBrushIndex) {
        const int classified = materialIndex(pos, normal);
        // The GPU writes LAND_ROCK for underground samples so triangles that
        // straddle the contour still carry a real material.
        const int resolved = (classified == kUnderground) ? kRock : classified;
        return isProceduralBrush(brush) ? makeProceduralBrush(resolved) : resolved;
    }
    if (base == kNormalBrushIndex) {
        const glm::vec3 n = glm::normalize(normal);
        const int resolved = (glm::dot(n, glm::vec3(0.0f, 1.0f, 0.0f)) > 0.0f)
            ? 0 : DISCARD_BRUSH_INDEX;
        if (!isProceduralBrush(brush) || resolved <= DISCARD_BRUSH_INDEX)
            return resolved;
        return makeProceduralBrush(resolved);
    }
    return brush;
}

} // namespace landbrush
