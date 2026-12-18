// CPU-only regression checks for the visual-realism iteration:
//   * deterministic world-space vegetation clumping field
//   * float32 cell-lattice metadata agreement on borderline tile counts
//   * positive conservative bounds for every procedural profile
//   * appended debug-mode identifiers and names
//   * the registered realism scene type id
//
// Build/run: scripts/test_visual_realism.sh

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "src/geometry/procedural/ProceduralSdfBounds.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/world/vegetation/VegetationClump.hpp"
#include "src/render/gpu/includes/debug/DebugMode.hpp"
#include "src/world/scenes/SceneType.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

void testVegetationClump() {
    check(vegetation::clumpAt(glm::vec3(0.0f)) ==
              vegetation::clumpAt(glm::vec3(0.0f)),
          "vegetation clump field is deterministic");
    float minV = 2.0f, maxV = -1.0f, sum = 0.0f;
    int samples = 0;
    for (int z = -512; z <= 512; z += 37)
        for (int x = -512; x <= 512; x += 41) {
            const float v = vegetation::clumpAt(
                static_cast<float>(x), 12.0f, static_cast<float>(z));
            check(v >= 0.55f - 1.0e-6f && v <= 1.0f + 1.0e-6f,
                  "vegetation clump value in [0.55,1]");
            minV = std::min(minV, v);
            maxV = std::max(maxV, v);
            sum += v;
            ++samples;
        }
    check(samples > 500, "clump test covered a wide world sample");
    check(maxV - minV > 0.25f, "clump field has clearings and dense clumps");
    check(sum / static_cast<float>(samples) > 0.62f &&
              sum / static_cast<float>(samples) < 0.92f,
          "clump field average density is bounded");
    // Same world coordinate in a different bucket/evaluation order is stable.
    const glm::vec3 p(123.4f, 5.0f, -456.7f);
    check(vegetation::clumpAt(p) == vegetation::clumpAt(p.x, p.y, p.z),
          "clump field xz/vec3 overloads agree");
}

void testProceduralBoundsAndLattice() {
    float prevBound = 0.0f;
    for (uint32_t i = 0; i < kProceduralTextureBaseCount; ++i) {
        ProceduralTextureSettings s;
        resetProceduralTextureSettings(i, s);
        const ProceduralTextureParamsGpu p =
            packProceduralTextureParameters(i, s, 1024, nullptr);
        const float L = ProceduralSdfBounds::lipschitzBoundQ(p);
        check(std::isfinite(L) && L > 0.5f, "profile has finite positive L_q");
        check(std::fabs(p.lipParams.x - L) < 1.0e-5f,
              "packed lipParams.x matches bound");
        (void)prevBound;
        prevBound = L;
    }
    // Roof_Tiles_Terracotta_007 (index 78) is the float32-vs-double borderline
    // lattice case: shader cellX must be 11, not the old double-rounded 10.
    ProceduralTextureSettings s78;
    resetProceduralTextureSettings(78, s78);
    const ProceduralTextureParamsGpu p78 =
        packProceduralTextureParameters(78, s78, 1024, nullptr);
    glm::vec3 counts(0.0f);
    int bond = 0;
    glm::vec3 offset(0.0f);
    bool useWarp = false;
    check(ProceduralSdfBounds::cellLattice(p78, counts, bond, offset, useWarp),
          "tile profile lattice exists");
    check(std::round(counts.x) == 11.0f && std::round(counts.y) == 16.0f &&
              std::round(counts.z) == 8.0f,
          "float32-matched tile lattice counts (11,16,8)");
    check(bond == 1, "tile running-bond lattice mode");
    check(std::round(p78.cellParams.x) == 11.0f &&
              std::round(p78.cellParams.y) == 16.0f,
          "packed cellParams matches shader float32 counts");
}

void testDebugAndSceneIds() {
    check(static_cast<int>(DebugMode::SnowWetness) == 113,
          "SnowWetness debug id appended at 113");
    check(static_cast<int>(DebugMode::SurfaceWetness) == 114,
          "SurfaceWetness debug id appended at 114");
    check(static_cast<int>(DebugMode::VegetationClump) == 115,
          "VegetationClump debug id appended at 115");
    constexpr size_t nameCount =
        sizeof(kDebugModeNames) / sizeof(kDebugModeNames[0]);
    check(nameCount == static_cast<size_t>(DebugMode::Count),
          "debug mode names cover every enum value");
    check(std::string(kDebugModeNames[static_cast<size_t>(
              DebugMode::SnowWetness)]).find("Snow") != std::string::npos,
          "SnowWetness has a descriptive display name");
    check(std::string(scene::kRealismTestType) == "realism",
          "realism scene type id registered as 'realism'");
}

} // namespace

int main() {
    testVegetationClump();
    testProceduralBoundsAndLattice();
    testDebugAndSceneIds();
    if (g_failures != 0) {
        std::fprintf(stderr, "FAILED: %d of %d checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("ok: visual realism CPU test (%d checks, 0 failures)\n",
                g_checks);
    return 0;
}
