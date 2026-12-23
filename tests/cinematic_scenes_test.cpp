// CPU contract test for the two cinematic scene runtimes:
//   * BrickTextRuntime: deterministic "v0.5.1" block-glyph brick/mortar body
//     emission, bottom-to-top row stacking, mortar-before-brick ordering and
//     the 512-body dynamic SDF budget.
//   * ProceduralBiomeTextRuntime: 8 natural Lab biomes spanning [0,1] across
//     the word, continuous overlapping coverage at every sampled time, moving
//     bands, flow-time packing into biome.z and zero-relief shading-only mode.
// Build/run: scripts/test_cinematic_scenes.sh

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "src/app/controllers/BrickTextRuntime.hpp"
#include "src/app/controllers/ProceduralBiomeTextRuntime.hpp"
#include "src/geometry/procedural/lab/LabCompositionMath.hpp"
#include "src/geometry/procedural/lab/LabGpuPack.hpp"
#include "src/world/scenes/ProceduralBiomeTextLayout.hpp"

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

bool finiteVec(const glm::vec4& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           std::isfinite(v.w);
}

}  // namespace

int main() {
    // ── BrickTextRuntime ─────────────────────────────────────────────────
    {
        BrickTextRuntime runtime;
        check(runtime.brickCount() == 64,
              "v0.5.1 layout yields 64 brick cells (" +
                  std::to_string(runtime.brickCount()) + ")");
        check(runtime.mortarCount() == 64, "one mortar backing per brick cell");
        check(runtime.error().empty(), "default runtime layout has no error");
        check(runtime.bodies().empty() && runtime.visibleBricks() == 0 &&
                  runtime.visibleMortar() == 0,
              "no dynamic bodies before the first placement");
        check(runtime.finishTime() > 2.0 && runtime.finishTime() < 3.5,
              "brick sign finishes inside the 4 s shot");
        check(runtime.brickCount() * 2u <= kDynamicSdfMaxBodies,
              "full sign fits the 512-body dynamic SDF budget");

        auto maxBrickY = [](const BrickTextRuntime& r) {
            float best = -1.0e9f;
            for (const DynamicSdfBodyGpu& b : r.bodies()) {
                if (b.meta.w == DynamicSdfBodyGpu::kBrickBlock)
                    best = std::max(best, b.posType.y);
            }
            return best;
        };

        runtime.update(0.0);
        check(runtime.bodies().empty(), "t=0 emits no bodies");
        runtime.update(0.105);
        check(runtime.visibleMortar() >= 1u && runtime.visibleBricks() == 0u,
              "mortar begins filling before the first brick lands");
        runtime.update(0.60);
        const uint32_t earlyMortar = runtime.visibleMortar();
        const uint32_t earlyBricks = runtime.visibleBricks();
        const float earlyMaxY = maxBrickY(runtime);
        check(earlyMortar > 0u && earlyBricks > 0u,
              "bricks appear after the first mortar row");
        check(runtime.bodies().size() ==
                  static_cast<size_t>(earlyMortar + earlyBricks),
              "visible body list matches visible counters");
        runtime.update(1.4);
        const uint32_t midBricks = runtime.visibleBricks();
        const float midMaxY = maxBrickY(runtime);
        check(midBricks > earlyBricks && midMaxY > earlyMaxY + 0.5f,
              "brick placement proceeds bottom-to-top over time");
        runtime.update(runtime.finishTime() + 0.05);
        check(runtime.visibleBricks() == runtime.brickCount() &&
                  runtime.visibleMortar() == runtime.mortarCount(),
              "all bricks and mortar are present after finishTime");
        check(runtime.bodies().size() == runtime.brickCount() * 2u,
              "final body count is bricks + mortar");
        check(runtime.planes().empty(), "brick sign uses no dynamic planes");

        bool valid = true;
        for (const DynamicSdfBodyGpu& b : runtime.bodies()) {
            const uint32_t type = b.meta.w;
            if (type != DynamicSdfBodyGpu::kBrickBlock &&
                type != DynamicSdfBodyGpu::kMortarBlock)
                valid = false;
            if (!finiteVec(b.posType) || !finiteVec(b.rot) ||
                !finiteVec(b.boundsMin) || !finiteVec(b.boundsMax) ||
                !finiteVec(b.shape))
                valid = false;
            if (b.boundsMin.x > b.posType.x || b.boundsMin.y > b.posType.y ||
                b.boundsMin.z > b.posType.z || b.boundsMax.x < b.posType.x ||
                b.boundsMax.y < b.posType.y || b.boundsMax.z < b.posType.z)
                valid = false;
        }
        check(valid, "all emitted brick/mortar records have valid types/bounds");

        // Determinism: re-seeking yields the same body stream.
        runtime.update(1.25);
        std::vector<DynamicSdfBodyGpu> first = runtime.bodies();
        runtime.update(1.25);
        check(first.size() == runtime.bodies().size() &&
                  std::memcmp(first.data(), runtime.bodies().data(),
                              first.size() * sizeof(DynamicSdfBodyGpu)) == 0,
              "BrickTextRuntime update is deterministic at a fixed time");
        runtime.configure(runtime.config());
        runtime.update(1.25);
        check(first.size() == runtime.bodies().size(),
              "reconfigure keeps identical layout");
    }

    // ── ProceduralBiomeTextRuntime ───────────────────────────────────────
    {
        ProceduralBiomeTextRuntime runtime;
        ProceduralTextureLabState state;
        runtime.initialize(state);
        check(runtime.biomeCount() == 8u, "eight natural biomes");
        check(state.entries.size() == 8u, "lab state contains 8 entries");
        check(state.distribution.maxActiveMaterials == 8u,
              "maxActiveMaterials covers all 8 biomes");
        const auto active = labActiveEntryIndices(state);
        check(active.size() == 8u, "all 8 biome entries are active");
        check(std::fabs(state.viewer.objectScale -
                        biome_text_layout::kWordWidth / 256.0f) < 1.0e-5f,
              "viewer objectScale maps word width onto plane half span");
        check(state.viewer.mappingSpace == LabMappingSpace::Object,
              "biome mapping uses rotated object coordinates");
        check(std::fabs(state.viewer.objectRotationDeg.x -
                        biome_text_layout::kLabObjectRotationDeg.x) < 1.0e-5f &&
                  std::fabs(state.viewer.objectRotationDeg.y -
                            biome_text_layout::kLabObjectRotationDeg.y) < 1.0e-5f,
              "biome mapping applies the layout rotation tilt");
        check(state.viewer.mappingScale == biome_text_layout::kLabMappingScale &&
                  state.viewer.mappingScale <= 16.0f,
              "biome mapping scale fits the sanitizer bound");
        check(std::fabs(biome_text_layout::kLabMappingScale - 0.14f) < 1.0e-6f,
              "biome mapping scale is inverse to the real-world 1.0 painter scale");
        check(std::fabs(state.viewer.mappingScale -
                        biome_text_layout::kLabMappingScale) < 1.0e-5f,
              "biome mapping scale matches layout constant");
        const auto& bases = ProceduralBiomeTextRuntime::biomeBaseMaterials();
        bool entriesOk = true;
        for (size_t i = 0; i < state.entries.size(); ++i) {
            const LabCompositionEntry& e = state.entries[i];
            if (e.baseMaterial != bases[i] || !e.settings.sdfEnabled ||
                !(e.settings.sdfRelief == 0.0f) ||
                !(e.settings.relief == 0.0f) ||
                std::fabs(e.scale - biome_text_layout::kLabEntryScale) > 1.0e-5f ||
                e.baseMaterial >= 113u ||
                !e.graphEnabled || e.graph.nodes.empty() || !e.enabled)
                entriesOk = false;
            if (std::string(runtime.biomeName(static_cast<uint32_t>(i))) ==
                "Unknown")
                entriesOk = false;
        }
        check(entriesOk, "biome entries reference valid natural catalogue graphs");
        check(std::string(runtime.biomeName(8u)) == "Unknown",
              "out-of-range biome name safe");

        // Band coverage/overlap and time evolution.
        auto bandsSorted = [&](float t) {
            std::vector<ProceduralBiomeTextRuntime::Band> bands;
            for (uint32_t i = 0; i < runtime.biomeCount(); ++i)
                bands.push_back(runtime.bandAt(i, t));
            std::sort(bands.begin(), bands.end(),
                      [](const auto& a, const auto& b) {
                          return a.start < b.start;
                      });
            return bands;
        };
        bool coverageOk = true;
        for (float t : {0.0f, 0.5f, 1.0f, 1.5f, 2.0f, 2.5f, 3.0f, 4.0f}) {
            auto bands = bandsSorted(t);
            if (bands.front().start > 1.0e-6f || bands.back().end < 1.0f - 1.0e-6f)
                coverageOk = false;
            for (size_t i = 0; i + 1 < bands.size(); ++i) {
                if (bands[i].end < bands[i].start + 0.019f) coverageOk = false;
                if (bands[i + 1].start > bands[i].end + 1.0e-5f)
                    coverageOk = false;
            }
        }
        check(coverageOk, "biome bands cover the whole word without gaps at all times");

        float maxDrift = 0.0f;
        for (uint32_t i = 0; i < runtime.biomeCount(); ++i) {
            const auto b0 = runtime.bandAt(i, 0.0f);
            const auto b2 = runtime.bandAt(i, 2.0f);
            maxDrift = std::max(maxDrift, std::fabs(b2.start - b0.start));
            maxDrift = std::max(maxDrift, std::fabs(b2.end - b0.end));
            check(b0.intensity >= 0.0f && b0.intensity <= 1.0f &&
                      b0.amount > 0.0f,
                  "biome 0..7 band values stay in valid ranges");
        }
        check(maxDrift > 0.02f, "biome bands move over time");
        const auto bFirst = runtime.bandAt(0, 1.3f);
        check(bFirst.start == 0.0f, "first biome starts at the word start");
        const auto bLast = runtime.bandAt(7, 1.3f);
        check(bLast.end == 1.0f, "last biome reaches the word end");

        // Apply/flow/table packing.
        const uint64_t revBefore = state.revision;
        runtime.apply(2.0f, state);
        check(state.revision > revBefore, "apply touches the GPU upload revision");
        check(std::fabs(state.distribution.flowTimeSeconds -
                        2.0f * biome_text_layout::kLabFlowTimeScale) < 1.0e-5f,
              "apply stores the scaled flow phase time");
        const auto packed0 = packProceduralLabGpuTable(state);
        check(packed0.header.x == 8u, "packed lab table has 8 active entries");
        check(std::fabs(packed0.biome.z -
                        2.0f * biome_text_layout::kLabFlowTimeScale) < 1.0e-5f,
              "packed biome.z carries the scaled flow time");
        check(packed0.mapping.x == 1.0f,
              "packed mapping selects object space for the tilted slice");
        check(packed0.mapping.w == 0.0f,
              "shading-only biome text keeps zero SDF relief");
        const auto band = runtime.bandAt(0, 2.0f);
        // Packed entry order follows descending relative amount; locate the
        // first biome by its stable instance id.
        int packedSlot = -1;
        for (size_t i = 0; i < packed0.entries.size(); ++i) {
            if (std::fabs(packed0.entries[i].identity.x - 1.0f) < 1.0e-5f)
                packedSlot = static_cast<int>(i);
        }
        check(packedSlot >= 0 &&
                  std::fabs(packed0.entries[packedSlot].region.x - band.start) < 1.0e-5f &&
                  std::fabs(packed0.entries[packedSlot].region.y - band.end) < 1.0e-5f,
              "packed entry region matches the animated band");
        bool graphsPacked = true;
        for (size_t i = 0; i < 8; ++i) {
            if (packed0.entryGraphs[i].header.x == 0u) graphsPacked = false;
        }
        check(graphsPacked, "all 8 biome entry graphs pack into the GPU table");
        runtime.apply(2.0f, state);
        const auto packedSame = packProceduralLabGpuTable(state);
        check(std::memcmp(&packed0, &packedSame, sizeof(packed0)) == 0,
              "biome table packing deterministic at fixed time");
        runtime.apply(3.25f, state);
        const auto packedLater = packProceduralLabGpuTable(state);
        check(std::fabs(packedLater.biome.z -
                        3.25f * biome_text_layout::kLabFlowTimeScale) < 1.0e-5f &&
                  (std::memcmp(&packed0, &packedLater, sizeof(packed0)) != 0),
              "time evolution changes the packed biome table");
    }

    std::printf("cinematic_scenes_test: %d checks, %d failures\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
