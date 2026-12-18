// Reusable explicit-weight Texture Mixer: validation, normalization, sharing,
// consecutive strokes, vegetation density and CPU/GPU layout parity.
//
// Build/run: scripts/test_texture_mixer.sh

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/materials/MaterialMixEvaluator.hpp"
#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/geometry/materials/TextureMaterialMixer.hpp"
#include "src/render/gpu/ssbo/TextureMixerGpu.hpp"
#include "src/world/vegetation/MaterialVegetationRules.hpp"
#include "src/world/vegetation/VegetationDistribution.hpp"
#include "src/world/vegetation/VegetationRule.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void near(float a, float b, const char* what) {
    check(std::fabs(a - b) <= 1.0e-4f, what);
}

TextureMaterialMixer mixer(std::vector<std::pair<uint32_t, float>> entries) {
    TextureMaterialMixer m;
    for (const auto& [material, weight] : entries) m.addMaterial(material, weight);
    m.normalize();
    return m;
}

MaterialMixLibrary smallLibrary() {
    MaterialMixLibrary lib;
    lib.setMaterialCount(8);
    MaterialGroup grass;
    grass.name = "Grass";
    grass.variations.push_back({3u, 1.0f, 0.0f, 0u});
    grass.vegetationDensity = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
    lib.addGroup(std::move(grass));
    MaterialGroup sand;
    sand.name = "Sand";
    sand.variations.push_back({4u, 1.0f, 0.0f, 0u});
    sand.vegetationDensity = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
    lib.addGroup(std::move(sand));
    lib.resizeBrushes(64);
    return lib;
}

} // namespace

int main() {
    // ── Validation and normalization ───────────────────────────────────────
    {
        TextureMaterialMixer m;
        check(!m.valid(8), "empty mixer rejected");
        check(m.addMaterial(3, 0.5f) == 0, "add material");
        check(m.addMaterial(3, 0.25f) == 0, "duplicate material merges");
        near(m.weightOf(3), 0.75f, "duplicate weight accumulated");
        check(m.addMaterial(99, 1.0f) == 1, "out-of-range material stored but flagged");
        check(!m.valid(8), "invalid material id rejected");
        check(m.removeMaterial(99), "remove material");
        check(!m.setWeight(99, 1.0f), "setWeight on absent material rejected");
        check(m.setWeight(3, 2.0f), "setWeight on present material");
        check(!m.setWeight(3, -1.0f), "negative weight rejected");
        check(m.normalize(), "normalize succeeds");
        near(m.weightOf(3), 1.0f, "normalized single material");
        check(!TextureMaterialMixer().normalize(), "normalizing empty mixer fails");
    }
    {
        TextureMaterialMixer three = mixer({{3, 0.4f}, {4, 0.35f}, {7, 0.25f}});
        check(three.valid(8), "three-material mixer valid");
        near(three.weightOf(3), 0.4f, "first weight preserved");
        near(three.weightOf(4), 0.35f, "second weight preserved");
        near(three.weightOf(7), 0.25f, "third weight preserved");
        check(three.entryFor(3) != nullptr && three.entryFor(99) == nullptr, "query contributions");
        TextureMaterialMixer four;
        check(four.addMaterial(1, 1) == 0 && four.addMaterial(2, 1) == 1 &&
                  four.addMaterial(3, 1) == 2 && four.addMaterial(4, 1) == 3,
              "four contributions accepted");
        check(four.addMaterial(7, 1) == -1, "fifth contribution rejected");
    }

    // ── Library sharing, dedup, lifetime ───────────────────────────────────
    MaterialMixLibrary lib = smallLibrary();
    const uint32_t grassSand = lib.addTextureMixer(mixer({{3, 0.5f}, {4, 0.5f}}));
    check(lib.textureMixerCount() == 1, "mixer registered");
    check(lib.getOrCreateTextureMixer(mixer({{3, 0.5f}, {4, 0.5f}})) ==
              static_cast<int>(grassSand),
          "identical mixer reused");
    check(lib.getOrCreateTextureMixer(mixer({{3, 0.7f}, {4, 0.3f}})) !=
              static_cast<int>(grassSand),
          "different weights create a distinct mixer");
    check(lib.findTextureMixer("") >= 0, "find by name");

    lib.setTextureMixerBrushRange(10, 32u);
    lib.setBrushTextureMix(10, grassSand, 3);
    check(lib.resolve(10).mode == MaterialMixMode::TextureMix &&
              lib.resolve(10).index == grassSand,
          "brush resolves to texture mixer mode");
    check(lib.bindTextureMixer(grassSand) == 10 ||
              lib.textureMixerBrush(grassSand) >= 0,
          "brush index bound for mixer");
    const int bound = lib.textureMixerBrush(grassSand);
    check(lib.bindTextureMixer(grassSand) == bound, "binding is idempotent");
    check(lib.validate(8).empty(), "library validates");

    // ── CPU evaluation ─────────────────────────────────────────────────────
    NoiseFieldCpu noise;
    MaterialMixEvaluator evaluator(lib, noise);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    MaterialMixSampleCpu sample = evaluator.evaluate(static_cast<uint32_t>(bound),
                                                     glm::vec3(10, 50, 0), up);
    check(sample.count == 2, "two contributions evaluated");
    near(sample.contributions[0].weight + sample.contributions[1].weight, 1.0f,
         "contributions normalized");
    bool sawGrass = false, sawSand = false;
    for (int i = 0; i < sample.count; ++i) {
        sawGrass = sawGrass || sample.contributions[i].material == 3;
        sawSand = sawSand || sample.contributions[i].material == 4;
    }
    check(sawGrass && sawSand, "both materials participate");
    near(evaluator.vegetationDensity(static_cast<uint32_t>(bound),
                                     glm::vec3(10, 50, 0), up).x, 0.5f,
         "vegetation density follows weights");

    // ── Consecutive painting ───────────────────────────────────────────────
    TextureMaterialMixer grass70 = mixer({{3, 0.7f}, {4, 0.3f}});
    TextureMaterialMixer sand = mixer({{4, 1.0f}});
    TextureMaterialMixer combined = TextureMaterialMixer::blended(grass70, sand, 0.5f);
    near(combined.weightOf(3), 0.35f, "existing grass contribution halved");
    near(combined.weightOf(4), 0.65f, "incoming sand blended in");
    check(combined.valid(8), "combined mixer valid");

    // ── Vegetation responds to weights ─────────────────────────────────────
    VegetationDistribution distribution;
    MaterialVegetationRules grassRules;
    grassRules.group = 0;
    VegetationRule grassRule;
    grassRule.type = VegetationType::Grass;
    grassRule.density = 1.0f;
    grassRule.minContribution = 0.0f;
    grassRules.rules.push_back(grassRule);
    MaterialVegetationRules sandRules;
    sandRules.group = 1;
    distribution.setRules({grassRules, sandRules});
    const VegetationSample grassHeavy = distribution.sample(
        evaluator.evaluate(static_cast<uint32_t>(bound), glm::vec3(0), up), glm::vec3(0), up);
    const int sandHeavyId = lib.addTextureMixer(mixer({{3, 0.2f}, {4, 0.8f}}));
    lib.setBrushTextureMix(11, static_cast<uint32_t>(sandHeavyId), 4);
    const int sandHeavyBrush = lib.bindTextureMixer(static_cast<uint32_t>(sandHeavyId));
    const VegetationSample sandHeavy = distribution.sample(
        evaluator.evaluate(static_cast<uint32_t>(sandHeavyBrush), glm::vec3(0), up),
        glm::vec3(0), up);
    check(grassHeavy.density.x > sandHeavy.density.x,
          "grass-dominant blend supports more grass than sand-dominant blend");

    // ── GPU layout parity ──────────────────────────────────────────────────
    check(sizeof(TextureMixerEntryGpu) == 48, "entry stride 48 bytes");
    check(sizeof(TextureMixerGpu) == 208, "mixer record 208 bytes");
    check(sizeof(MaterialMixReference) == 16, "brush resolution stays 16 bytes");

    std::printf("texture mixer test: %d checks, %d failure(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
