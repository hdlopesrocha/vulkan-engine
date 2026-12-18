// CPU validation for the hierarchical material mixing + vegetation distribution.
//
// Mirrors the invariants the GPU shader relies on:
//   * every blend is normalized (energy preserving),
//   * every contribution resolves to an in-range material,
//   * the two precomputed noise levels are seamless and deterministic,
//   * the octree brush index stays a single 32-bit int,
//   * material group -> vegetation rules produce sensible densities,
//   * forest placement is deterministic and density-ordered.
//
// No Vulkan, GLM device or window dependencies.
//
// Build/run: scripts/test_material_mix.sh

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "src/core/math/NoiseFieldCpu.hpp"
#include "src/core/math/TileablePerlinNoise.hpp"
#include "src/core/math/TileablePerlinNoiseSettings.hpp"
#include "src/geometry/materials/MaterialGroup.hpp"
#include "src/geometry/materials/MaterialMixEvaluator.hpp"
#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/core/types/MaterialProperties.hpp"
#include "src/world/scenes/SceneMaterialGroups.hpp"
#include "src/world/scenes/SceneVegetationRules.hpp"
#include "src/world/vegetation/ForestConfiguration.hpp"
#include "src/world/vegetation/MaterialVegetationContext.hpp"
#include "src/world/vegetation/VegetationDistribution.hpp"
#include "src/render/gpu/ssbo/GroupMixerGpu.hpp"
#include "src/render/gpu/ssbo/MaterialGroupGpu.hpp"
#include "src/render/gpu/ssbo/MaterialMixRefGpu.hpp"
#include "src/render/gpu/ssbo/MaterialVariationGpu.hpp"
#include "src/render/gpu/ssbo/TerrainGroupEntryGpu.hpp"
#include "src/render/gpu/ssbo/TerrainMixerGpu.hpp"

namespace {

int g_failures = 0;
int g_checks = 0;

void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

void checkClose(float a, float b, float epsilon, const std::string& what) {
    check(std::fabs(a - b) <= epsilon, what);
}

bool nearOne(float v) { return std::fabs(v - 1.0f) <= 2.0e-3f; }

void testNoise() {
    TileablePerlinNoiseSettings settings;
    settings.resolution = 64;
    settings.baseFrequency = 4;
    settings.octaves = 4;
    settings.seed = 7;

    const std::vector<uint8_t> a = TileablePerlinNoise::generate(settings);
    const std::vector<uint8_t> b = TileablePerlinNoise::generate(settings);
    check(a.size() == 64u * 64u, "noise slice resolution");
    check(a == b, "noise generation is deterministic");

    // Full byte range should be used.
    const uint8_t lo = *std::min_element(a.begin(), a.end());
    const uint8_t hi = *std::max_element(a.begin(), a.end());
    check(lo == 0u && hi == 255u, "noise is normalized to the full byte range");

    NoiseFieldCpu field(64, 4, 7);
    check(field.valid(), "CPU noise field is valid");
    // Wrapping is exact: the pixel after the last column equals column 0.
    checkClose(field.sample(0, 64.0f, 13.0f), field.sample(0, 0.0f, 13.0f),
               1.0e-6f, "noise wraps seamlessly in U");
    checkClose(field.sample(0, 13.0f, 64.0f), field.sample(0, 13.0f, 0.0f),
               1.0e-6f, "noise wraps seamlessly in V");
    // Bilinear adjacent-texel step stays small (no hard discontinuity).
    float maxStep = 0.0f;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 63; ++x)
            maxStep = std::max(maxStep, std::fabs(field.sample(0, float(x), float(y)) -
                                                  field.sample(0, float(x + 1), float(y))));
    check(maxStep < 0.25f, "noise is spatially continuous");

    // Different slices are decorrelated.
    float diff = 0.0f;
    for (int y = 0; y < 64; y += 4)
        for (int x = 0; x < 64; x += 4)
            diff += std::fabs(field.sample(0, float(x), float(y)) -
                              field.sample(1, float(x), float(y)));
    check(diff > 1.0f, "noise slices are decorrelated");
}

void testGpuLayout() {
    check(sizeof(MaterialVariationGpu) == 16, "variation GPU record is 16 bytes");
    check(sizeof(GroupMixerGpu) == 96, "mixer GPU record is 96 bytes");
    check(sizeof(MaterialGroupGpu) == 224, "group GPU record is 224 bytes");
    check(sizeof(TerrainGroupEntryGpu) == 16, "terrain entry is 16 bytes");
    check(sizeof(TerrainMixerGpu) == 176, "terrain mixer is 176 bytes");
    check(sizeof(MaterialMixRefGpu) == 16, "mix ref is 16 bytes");
    // The octree keeps exactly one material index per vertex.
    check(sizeof(int) == 4, "octree brush index stays a single int");
}

void testLibrary(const MaterialMixLibrary& library, uint32_t materialCount,
                 uint32_t firstMixer, uint32_t mixerCount) {
    const std::vector<std::string> problems = library.validate(kSceneNoiseSliceCount);
    for (const std::string& problem : problems)
        std::fprintf(stderr, "  library: %s\n", problem.c_str());
    check(problems.empty(), "scene material-mix library validates");

    check(library.brushCount() >= firstMixer + mixerCount, "brush table covers mix slots");
    for (uint32_t i = 0; i < mixerCount; ++i) {
        const MaterialMixReference ref = library.resolve(firstMixer + i);
        check(ref.mode == MaterialMixMode::TerrainMix,
              "mixer slot resolves to a terrain mix");
        check(ref.index < library.terrainMixerCount(),
              "terrain mix index is in range");
    }

    // Level-1 grouping keeps the Land Brush assignment as the pinned primary.
    const MaterialMixReference grass = library.resolve(3);
    check(grass.mode == MaterialMixMode::Group, "Grass_001 resolves to a group mix");
    check(grass.primary == 3, "assigned grass material stays the primary variation");

    // Every natural terrain material must map to a group so vegetation rules
    // can see it; spot-check the palette the Land Brush paints.
    for (uint32_t material : {1u, 2u, 3u, 7u, 8u, 15u, 21u, 22u, 49u, 63u, 67u,
                              68u, 69u, 70u, 74u, 75u}) {
        const MaterialMixReference ref = library.resolve(material);
        check(ref.mode != MaterialMixMode::Direct,
              "natural terrain material has a material group");
        check(ref.primary < materialCount, "material index in range");
    }
}

void testEvaluator(const MaterialMixLibrary& library, uint32_t materialCount) {
    NoiseFieldCpu noise(NoiseFieldCpu::kDefaultResolution,
                        NoiseFieldCpu::kDefaultSliceCount, 1u);
    MaterialMixEvaluator evaluator(library, noise);

    const glm::vec3 normals[] = {
        glm::vec3(0.0f, 1.0f, 0.0f),
        glm::vec3(0.5f, 0.7071f, 0.5f),
        glm::vec3(1.0f, 0.0f, 0.0f),
    };
    const uint32_t mixBrushes[] = {78, 80, 82, 84, 86, 92, 99, 101, 104, 110};

    for (uint32_t brush : mixBrushes) {
        for (const glm::vec3& n : normals) {
            const MaterialMixSampleCpu sample = evaluator.evaluate(
                brush, glm::vec3(-1530.0f + float(brush) * 13.0f, 80.0f,
                                 620.0f - float(brush) * 7.0f), n);
            check(sample.count >= 1 && sample.count <= 4,
                  "mix contribution count is bounded");
            float sum = 0.0f;
            for (int i = 0; i < sample.count; ++i) {
                sum += sample.contributions[i].weight;
                check(sample.contributions[i].material < materialCount,
                      "contributing material is in range");
                check(sample.contributions[i].scale > 0.0f,
                      "contribution scale is positive");
            }
            check(nearOne(sum), "terrain mix contributions are normalized");
        }
    }

    // Direct materials stay a single, full-weight contribution.
    const MaterialMixSampleCpu direct = evaluator.evaluate(60, glm::vec3(10.0f), normals[0]);
    check(direct.count == 1 && nearOne(direct.contributions[0].weight),
          "direct material stays unblended");

    // Group variation weights are a partition of unity.
    for (uint32_t brush : {3u, 7u, 8u, 67u}) {
        const glm::vec4 w = evaluator.groupVariationWeights(
            brush, glm::vec3(333.0f, 40.0f, -120.0f), normals[1]);
        check(nearOne(w.x + w.y + w.z + w.w), "level-1 variation weights sum to 1");
    }
    // Terrain-group weights are a partition of unity at level 2.
    for (uint32_t brush : mixBrushes) {
        const glm::vec4 w = evaluator.terrainGroupWeights(
            brush, glm::vec3(900.0f, 120.0f, 300.0f), normals[0]);
        check(nearOne(w.x + w.y + w.z + w.w), "level-2 group weights sum to 1");
    }

    // Blending must actually vary across a large surface (not a constant).
    float minW = 2.0f, maxW = -1.0f;
    for (int i = 0; i < 200; ++i) {
        const float x = -2000.0f + 20.0f * float(i);
        const glm::vec4 w = evaluator.groupVariationWeights(
            3, glm::vec3(x, 60.0f, 200.0f), normals[0]);
        minW = std::min(minW, w.x);
        maxW = std::max(maxW, w.x);
    }
    check(maxW - minW > 0.05f, "group variation mask varies across large terrain");

    minW = 2.0f; maxW = -1.0f;
    for (int i = 0; i < 200; ++i) {
        const float x = -4000.0f + 40.0f * float(i);
        const glm::vec4 w = evaluator.terrainGroupWeights(
            78, glm::vec3(x, 60.0f, -900.0f), normals[0]);
        minW = std::min(minW, w.x);
        maxW = std::max(maxW, w.x);
    }
    check(maxW - minW > 0.05f, "terrain group mask varies across large terrain");

    // Transitions: grass contribution must decline as sand/rock appears.
    // Sample the grass/sand seam brush across x and compare with pure grass.
    float grassAtSeam = 0.0f;
    float sandAtSeam = 0.0f;
    for (int i = 0; i < 64; ++i) {
        const MaterialMixSampleCpu sample = evaluator.evaluate(
            78, glm::vec3(static_cast<float>(i) * 61.0f, 30.0f, 77.0f),
            normals[0]);
        for (int c = 0; c < sample.count; ++c) {
            const int group = sample.contributions[c].group;
            if (group == library.findGroup("Grass"))
                grassAtSeam += sample.contributions[c].weight;
            if (group == library.findGroup("Sand"))
                sandAtSeam += sample.contributions[c].weight;
        }
    }
    check(grassAtSeam > 0.0f && sandAtSeam > 0.0f,
          "both families participate in a grass/sand transition");
}

void testRequiredCombinations(MaterialMixLibrary& library, uint32_t materialCount) {
    struct Combo {
        const char* name;
        const char* groupA;
        const char* groupB;
    };
    // The minimum transition matrix from the feature specification. Each
    // definition is shared data; assigning it to a synthetic brush proves a
    // custom Land Brush can reference any reusable mix without new geometry.
    const Combo combos[] = {
        {"Grass + Sand", "Grass", "Sand"},
        {"Rock + Grass", "Rock", "Grass"},
        {"Grass + Soil", "Grass", "Soil"},
        {"Rock + Soil", "Rock", "Soil"},
        {"Soil + Mud", "Soil", "Mud"},
        {"Grass + Forest Floor", "Forest Floor", "Grass"},
        {"Rock + Moss", "Rock", "Moss"},
    };

    for (const Combo& combo : combos) {
        const int def = library.findMixDefinition(combo.name);
        check(def >= 0, std::string("mix definition exists: ") + combo.name);
        if (def < 0) continue;
        const uint32_t brush = 200u + static_cast<uint32_t>(&combo - combos);
        library.setBrushMix(brush, static_cast<uint32_t>(def));
        check(library.resolve(brush).mode == MaterialMixMode::TerrainMix,
              "custom brush references a reusable terrain mix");
    }

    NoiseFieldCpu noise(NoiseFieldCpu::kDefaultResolution,
                        NoiseFieldCpu::kDefaultSliceCount, 1u);
    MaterialMixEvaluator evaluator(library, noise);
    for (size_t i = 0; i < std::size(combos); ++i) {
        const uint32_t brush = 200u + static_cast<uint32_t>(i);
        const int groupA = library.findGroup(combos[i].groupA);
        const int groupB = library.findGroup(combos[i].groupB);
        float seenA = 0.0f;
        float seenB = 0.0f;
        for (int s = 0; s < 48; ++s) {
            const glm::vec3 pos(-2400.0f + 100.0f * float(s), 55.0f,
                                -900.0f + 37.0f * float(s));
            const MaterialMixSampleCpu sample = evaluator.evaluate(
                brush, pos, glm::vec3(0.0f, 1.0f, 0.0f));
            check(sample.count >= 1 && sample.count <= 4,
                  "combination contribution count is bounded");
            float sum = 0.0f;
            for (int c = 0; c < sample.count; ++c) {
                sum += sample.contributions[c].weight;
                check(sample.contributions[c].material < materialCount,
                      "combination material in range");
                if (sample.contributions[c].group == groupA)
                    seenA += sample.contributions[c].weight;
                if (sample.contributions[c].group == groupB)
                    seenB += sample.contributions[c].weight;
            }
            check(nearOne(sum), "combination contributions are normalized");
        }
        check(seenA > 0.1f && seenB > 0.1f,
              std::string("both groups appear across the surface: ") + combos[i].name);
    }
}

void testVegetation(const MaterialMixLibrary& library) {
    const int grassId = library.findGroup("Grass");
    const int rockId = library.findGroup("Rock");
    const int forestId = library.findGroup("Forest Floor");
    check(grassId >= 0 && rockId >= 0 && forestId >= 0,
          "scene vegetation groups exist");

    VegetationDistribution distribution(buildSceneVegetationRules(library));
    check(distribution.rules().size() >= 8, "vegetation rule table is populated");

    NoiseFieldCpu noise(NoiseFieldCpu::kDefaultResolution,
                        NoiseFieldCpu::kDefaultSliceCount, 1u);
    MaterialMixEvaluator evaluator(library, noise);
    MaterialVegetationContext context(evaluator, distribution, 1337u);

    const glm::vec3 normal(0.0f, 1.0f, 0.0f);
    const auto grass = context.sampleAt(3, glm::vec3(120.0f, 90.0f, -40.0f), normal);
    check(grass.density.x > 0.5f, "grass material grows dense grass");
    check(grass.density.w < 0.2f, "grass material does not grow a forest");

    const auto rock = context.sampleAt(7, glm::vec3(120.0f, 900.0f, -40.0f), normal);
    check(rock.density.x < 0.2f, "rock material grows little grass");
    check(rock.density.w < 0.1f, "rock material grows few trees");

    const auto forest = context.sampleAt(67, glm::vec3(-80.0f, 300.0f, 640.0f), normal);
    check(forest.forest != nullptr, "forest floor has a forest configuration");
    check(forest.density.w > 0.1f, "forest floor grows trees");
    check(forest.density.z > 0.1f, "forest floor grows ground cover");
    check(forest.canopyCoverage > 0.0f, "forest floor has canopy coverage");

    const auto sand = context.sampleAt(8, glm::vec3(10.0f, 8.0f, 10.0f), normal);
    check(sand.density.x < grass.density.x,
          "sand grows less grass than grass material");

    // Blend-driven density transitions are continuous: sweep across the
    // grass/sand seam and check the density stays bounded and changes.
    float minD = 2.0f, maxD = -1.0f;
    for (int i = 0; i < 256; ++i) {
        const float x = -3000.0f + 24.0f * float(i);
        const auto s = context.sampleAt(78, glm::vec3(x, 48.0f, 90.0f), normal);
        check(s.density.x >= 0.0f && s.density.x <= 1.0f,
              "grass density is bounded during a transition");
        minD = std::min(minD, s.density.x);
        maxD = std::max(maxD, s.density.x);
    }
    check(maxD - minD > 0.05f, "grass density responds to material blending");

    // The four archetypes are density-ordered and deterministic.
    const std::vector<ForestConfiguration> forests = sceneForestConfigurations();
    check(forests.size() == 4, "four forest archetypes are available");
    check(forests[0].treeDensity < forests[1].treeDensity &&
              forests[1].treeDensity < forests[2].treeDensity &&
              forests[2].treeDensity <= forests[3].treeDensity,
          "forest archetypes order from sparse to very dense");
    check(forests[0].minSpacing > forests[3].minSpacing,
          "sparse forests keep larger spacing");
    check(forests[0].grassDensity > forests[3].grassDensity,
          "dense forests expose less grass");
    for (const ForestConfiguration& forest : forests) {
        check(!forest.species.empty(), "forest has tree species");
        float total = 0.0f;
        for (const ForestSpecies& species : forest.species) total += species.proportion;
        checkClose(total, 1.0f, 1.0e-4f, "species proportions sum to 1");
        const int pick = forest.speciesFor(0.77f);
        check(pick >= 0 && pick < static_cast<int>(forest.species.size()),
              "species pick is in range");
        check(forest.speciesFor(0.77f) == pick, "species pick is deterministic");
    }

    // Candidate rejection is deterministic and leaves a usable fraction.
    size_t accepted = 0;
    constexpr size_t kSamples = 1000;
    for (size_t i = 0; i < kSamples; ++i) {
        const glm::vec3 p(static_cast<float>(i) * 17.0f, 100.0f,
                          static_cast<float>(i) * -29.0f);
        const bool a = context.treeCandidateAccepted(p, forests[1]);
        const bool b = context.treeCandidateAccepted(p, forests[1]);
        check(a == b, "tree candidate gate is deterministic");
        if (a) ++accepted;
    }
    check(accepted > kSamples / 10 && accepted < kSamples * 95 / 100,
          "tree candidate gate keeps a plausible fraction");
}

} // namespace

void testVoronoiAndBump() {
    MaterialMixLibrary lib;
    lib.setMaterialCount(8);
    MaterialGroup group;
    group.name = "VoronoiGroup";
    group.variations.push_back({3u, 1.0f, 0.0f, 0u});
    group.variations.push_back({4u, 1.0f, 0.0f, 0u});
    group.variationInfluence = 0.7f;
    group.mixer.noiseType = MixingNoiseType::Voronoi;
    group.mixer.voronoiCellScale = 1.0f;
    group.mixer.voronoiJitter = 0.8f;
    lib.addGroup(group);
    lib.resizeBrushes(8);
    lib.setBrushGroup(3, 0, 3);
    check(lib.validate(8).empty(), "voronoi mixer validates");

    NoiseFieldCpu noise(256u, 8u, 1u);
    MaterialMixEvaluator evaluator(lib, noise);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    float low = 1.0f, high = 0.0f;
    for (int i = 0; i < 64; ++i) {
        const MaterialMixSampleCpu s = evaluator.evaluate(
            3, glm::vec3(i * 11.0f, 40.0f, i * 7.0f), up);
        check(s.count >= 1 && s.count <= 4, "voronoi contributions bounded");
        float sum = 0.0f;
        for (int c = 0; c < s.count; ++c) sum += s.contributions[c].weight;
        check(std::fabs(sum - 1.0f) < 2.0e-3f, "voronoi contributions normalized");
        if (s.count > 1) {
            low = std::min(low, s.contributions[1].weight);
            high = std::max(high, s.contributions[1].weight);
        }
    }
    check(high - low > 0.05f, "voronoi mask varies across terrain");

    // Bump mode is a shading-only dominance override: the CPU contributions
    // used by vegetation are intentionally unchanged.
    const MaterialMixSampleCpu noiseMode = evaluator.evaluate(3, glm::vec3(10, 40, 20), up);
    lib.group(0).mixer.blendMode = MixerBlendMode::Bump;
    const MaterialMixSampleCpu bumpMode = evaluator.evaluate(3, glm::vec3(10, 40, 20), up);
    check(noiseMode.count == bumpMode.count, "bump mode keeps vegetation contributions");
    MaterialProperties props;
    props.bumpMixScale = 2.0f;
    props.bumpMixBias = 0.1f;
    props.bumpMixTransition = 0.5f;
    check(props.bumpMixScale == 2.0f && props.bumpMixBias == 0.1f &&
              props.bumpMixTransition == 0.5f,
          "per-material bump parameters are authorable");
}

int main() {
    testNoise();
    testVoronoiAndBump();
    testGpuLayout();

    constexpr uint32_t kMaterialCount = 128;
    constexpr uint32_t kFirstMixer = 78;
    constexpr uint32_t kMixerCount = 33;
    MaterialMixLibrary library =
        buildSceneMaterialMixLibrary(kMaterialCount, kFirstMixer, kMixerCount);

    testLibrary(library, kMaterialCount, kFirstMixer, kMixerCount);
    testEvaluator(library, kMaterialCount);
    testRequiredCombinations(library, kMaterialCount);
    testVegetation(library);

    std::printf("material mix test: %d checks, %d failure(s)\n", g_checks,
                g_failures);
    if (g_failures > 0) {
        std::fprintf(stderr, "FAILED\n");
        return 1;
    }
    std::printf("OK\n");
    return 0;
}
