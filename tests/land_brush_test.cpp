// Land Brush material-placement rules for the wet/shore family.
//
// Verifies the invariants the terrain and vegetation paths rely on:
//   * mud, mud rocks and every "wet" ground material only appear at or near
//     the water line (<= LAND_WET_MAX_LEVEL),
//   * wet rock (slope palette) is water-line only,
//   * stone-path materials are never classified by the Land Brush.
//
// The test drives the Vulkan-free CPU twin (src/geometry/octree/terrain/LandBrush.cpp) that also
// feeds grass/tree placement, so it guards both the raster LandBrush shader's
// palette contract and the CPU consumers.
//
// Build/run: scripts/test_material_mix.sh (runs after the mix test).

#include <cmath>
#include <cstdio>
#include <set>
#include <vector>

#include "src/geometry/octree/terrain/LandBrush.hpp"

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const char* what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

bool isWetGround(int material) {
    switch (material) {
        case 70:  // Mud_001
        case 71:  // Ground_Wet_002
        case 73:  // Ground_Wet_003
        case 48:  // Mud_Rocks_001
        case 72:  // Ground_Wet_Pebbles_001
            return true;
        default:
            return false;
    }
}

bool isWetRock(int material) {
    return material == 47; // Ground_Wet_Rocks_001
}

bool isStonePath(int material) {
    return material == 75 || material == 76 || material == 77;
}

// Shore seam slots start after the five transition mixers: wet/wet seams are
// ground slots 12..16 and the gravel/sand tail is 19..20.
bool isShoreSeam(int material) {
    constexpr int kMixerFirst = 113;
    const int seam = material - (kMixerFirst + 5);
    // 12..16 = wet/wet seams; 19/20 = the gravel/sand shore tail. Slots 17/18
    // belong to the dry highland palette.
    return (seam >= 12 && seam <= 16) || seam == 19 || seam == 20;
}

} // namespace

int main() {
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 slope = glm::normalize(glm::vec3(0.8f, 0.35f, 0.0f));

    bool wetLowSeen = false;
    bool wetRockLowSeen = false;
    int pathHits = 0;

    for (int i = 0; i < 4000; ++i) {
        const float x = -4000.0f + static_cast<float>(i % 100) * 80.0f;
        const float z = -4000.0f + static_cast<float>(i / 100) * 210.0f;

        const int flatLow = landbrush::materialIndex(glm::vec3(x, 1.0f, z), up);
        const int flatMid = landbrush::materialIndex(glm::vec3(x, 8.0f, z), up);
        const int flatHigh = landbrush::materialIndex(glm::vec3(x, 120.0f, z), up);
        const int rockLow = landbrush::materialIndex(glm::vec3(x, 1.0f, z), slope);
        const int rockHigh = landbrush::materialIndex(glm::vec3(x, 120.0f, z), slope);

        // Low flat ground: only the shore palette (plus its seams) is allowed.
        check(!isStonePath(flatLow), "stone path not classified on low ground");
        check(!isWetRock(flatLow), "wet rock not classified on flat ground");
        wetLowSeen = wetLowSeen || isWetGround(flatLow) || isShoreSeam(flatLow);

        // Above the waterline: no wet/mud material and no path, ever.
        for (int material : {flatMid, flatHigh, rockHigh}) {
            check(!isWetGround(material), "wet ground stays below the water line");
            check(!isWetRock(material), "wet rock stays below the water line");
            check(!isStonePath(material), "stone path absent from the Land Brush");
            check(!isShoreSeam(material), "shore seam stays below the water line");
        }

        // Slopes at the waterline may use wet rock (or its seams).
        const bool rockLowUsesWet =
            isWetRock(rockLow) ||
            (rockLow >= 113 + 27 + 4 && rockLow <= 113 + 27 + 5);
        wetRockLowSeen = wetRockLowSeen || rockLowUsesWet;

        if (isStonePath(flatLow) || isStonePath(flatMid) || isStonePath(flatHigh) ||
            isStonePath(rockLow) || isStonePath(rockHigh))
            ++pathHits;
    }

    check(wetLowSeen, "mud/wet shore materials are reachable at the water line");
    check(wetRockLowSeen, "wet rock is reachable on waterline slopes");
    check(pathHits == 0, "stone paths never appear anywhere in the Land Brush");

    // Tree/vegetation density sees the wet palette as low-density ground.
    check(landbrush::treeDensity(70) > 0.0f,
          "mud still reports a tree-density value for the placement filter");

    std::printf("land brush test: %d checks, %d failure(s)\n", g_checks, g_failures);
    if (g_failures > 0) {
        std::fprintf(stderr, "FAILED\n");
        return 1;
    }
    std::printf("OK\n");
    return 0;
}
