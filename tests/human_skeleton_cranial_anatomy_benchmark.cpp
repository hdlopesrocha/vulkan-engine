// CPU performance benchmark for the complete human skeletal reconstruction,
// dentition, cranial/brain anatomy and male/female/custom skeletal profiles.
// Measures build/model/packing/SDF query/template reuse/incremental update and
// profile-switch costs; writes JSON under
// logs/human-skeleton-cranial-anatomy-upgrade/measurement/.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterDefinition.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterAnatomyDeformer.hpp"
#include "src/geometry/character/CharacterGeometryLibrary.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}

double median(std::vector<double> values) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const size_t n = values.size();
    return n % 2 ? values[n / 2] : 0.5 * (values[n / 2 - 1] + values[n / 2]);
}

double mean(const std::vector<double>& values) {
    double s = 0.0;
    for (double v : values) s += v;
    return values.empty() ? 0.0 : s / static_cast<double>(values.size());
}

CharacterAnatomyProfile profileFor(SkeletalProfilePreset preset) {
    CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
    p.applySkeletalPreset(preset);
    p.sanitize();
    return p;
}

size_t geometryBytes(const std::vector<CharacterPrimitive>& prims) {
    size_t bytes = prims.capacity() * sizeof(CharacterPrimitive);
    for (const CharacterPrimitive& p : prims)
        bytes += p.sweep.capacity() * sizeof(CharacterSweepSample);
    return bytes;
}

}  // namespace

int main() {
    const char* outPath =
        "logs/human-skeleton-cranial-anatomy-upgrade/measurement/"
        "benchmark.json";
    std::ofstream json(outPath);
    if (!json) {
        std::cerr << "cannot write " << outPath << "\n";
        return 1;
    }

    CharacterAnatomyProfile custom = CharacterAnatomyProfile::defaultHuman();
    CharacterAnatomyProfile male = profileFor(SkeletalProfilePreset::Male);
    CharacterAnatomyProfile female = profileFor(SkeletalProfilePreset::Female);
    CharacterSkeleton sk = CharacterSkeleton(custom.skeletal,
                                             custom.proportions.height);
    CharacterSkeleton skMale = CharacterSkeleton(male.skeletal,
                                                 male.proportions.height);
    CharacterSkeleton skFemale = CharacterSkeleton(female.skeletal,
                                                   female.proportions.height);

    std::vector<double> buildMs;
    std::vector<CharacterPrimitive> prims;
    for (int i = 0; i < 7; ++i) {
        const auto t0 = Clock::now();
        prims = CharacterAnatomyBuilder::buildAll(sk, custom);
        buildMs.push_back(msSince(t0));
    }
    const size_t primCount = prims.size();
    const size_t geomBytes = geometryBytes(prims);
    size_t sweptPrims = 0, sweptSamples = 0;
    for (const CharacterPrimitive& p : prims) {
        if (!p.sweep.empty()) {
            ++sweptPrims;
            sweptSamples += p.sweep.size();
        }
    }

    std::vector<double> modelMs, packMs;
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    CharacterSdfModel model;
    for (int i = 0; i < 7; ++i) {
        const auto t0 = Clock::now();
        model.build(prims, custom.morphology.effectiveSurfaceBlendScale());
        modelMs.push_back(msSince(t0));
        const auto t1 = Clock::now();
        model.packGpuWords(words, field);
        packMs.push_back(msSince(t1));
    }

    // SDF query performance (Complete surface mask and all-layer mask).
    const uint32_t completeMask = characterVisualizationLayerMask(
        CharacterVisualizationMode::Complete) & kAllAnatomicalLayersMask;
    std::vector<glm::vec3> probes;
    probes.reserve(512);
    for (int i = 0; i < 512; ++i) {
        const float u = static_cast<float>((i * 37) % 512) / 511.0f;
        const float v = static_cast<float>((i * 71) % 512) / 511.0f;
        const float w = static_cast<float>((i * 113) % 512) / 511.0f;
        probes.emplace_back(-0.28f + 0.56f * u, 0.02f + 1.78f * v,
                            -0.20f + 0.40f * w);
    }
    auto queryProbe = [&](uint32_t mask, int repeats, double& avgUs) {
        std::vector<double> samples;
        samples.reserve(static_cast<size_t>(repeats));
        float accumulator = 0.0f;
        for (int r = 0; r < repeats; ++r) {
            const auto t0 = Clock::now();
            for (const glm::vec3& p : probes)
                accumulator += model.evaluate(p, mask);
            const double totalUs = msSince(t0) * 1000.0;
            samples.push_back(totalUs / static_cast<double>(probes.size()));
        }
        avgUs = median(samples);
        return accumulator;
    };
    double completeUs = 0.0, allLayerUs = 0.0;
    volatile float sink = queryProbe(completeMask, 7, completeUs);
    sink += queryProbe(kAllAnatomicalLayersMask, 7, allLayerUs);
    (void)sink;

    // Template library reuse.
    CharacterGeometryLibrary library;
    library.createDefaultHumanTemplates();
    const size_t defaultTemplates = library.uniqueTemplateCount();
    const double defaultReuse = library.reuseRatio(kCharacterRegionCount);
    const auto keyA = library.createAnatomyTemplate(sk, custom, "anatomy");
    const auto keyB = library.createAnatomyTemplate(sk, custom, "anatomy");
    const auto keyMale = library.createAnatomyTemplate(skMale, male, "anatomy");
    const bool dedupSame = keyA.valid() && keyB.valid() &&
                           keyA == keyB;

    // Incremental deformer timings.
    CharacterAnatomyDeformer deformer;
    std::vector<double> restUpdateMs, rootUpdateMs, elbowUpdateMs,
        mouthUpdateMs, switchMs, maleBuildMs, femaleBuildMs;
    const auto t0 = Clock::now();
    deformer.configure(skMale, male);
    deformer.update(SkeletonPose{}, nullptr, 0.0f, 0.0f, true);
    maleBuildMs.push_back(msSince(t0));
    {
        const auto t1 = Clock::now();
        deformer.configure(skFemale, female);
        deformer.update(SkeletonPose{}, nullptr, 0.0f, 0.0f, true);
        femaleBuildMs.push_back(msSince(t1));
    }
    for (int i = 0; i < 5; ++i) {
        SkeletonPose rootPose;
        rootPose.rootPosition = glm::vec3(0.25f, 0.0f, 0.40f);
        const auto tr = Clock::now();
        deformer.update(rootPose, nullptr, 0.0f, 0.0f);
        rootUpdateMs.push_back(msSince(tr));
        SkeletonPose elbowPose;
        elbowPose.localRotations[static_cast<size_t>(
            CharacterBoneId::LeftElbow)] =
            glm::angleAxis(glm::radians(-45.0f), glm::vec3(1.0f, 0.0f, 0.0f));
        const auto te = Clock::now();
        deformer.update(elbowPose, nullptr, 0.0f, 0.0f);
        elbowUpdateMs.push_back(msSince(te));
        CharacterAnatomyProfile dental = female;
        dental.dental.toothSizeScale = 0.95f + 0.01f * i;
        dental.sanitize();
        deformer.setProfile(dental, characterRegionBit(CharacterRegion::Mouth));
        const auto tm = Clock::now();
        deformer.update(SkeletonPose{}, nullptr, 0.0f, 0.0f);
        mouthUpdateMs.push_back(msSince(tm));
        deformer.setProfile(female, kAllCharacterRegionsMask);
        deformer.setSkeleton(skFemale);
        const auto ts = Clock::now();
        deformer.update(SkeletonPose{}, nullptr, 0.0f, 0.0f, true);
        switchMs.push_back(msSince(ts));
    }
    (void)restUpdateMs;

    // Stature-normalized measurement comparison for male/female.
    const float maleShoulder = male.skeletal.shoulderJointWidthM(1.75f);
    const float femaleShoulder = female.skeletal.shoulderJointWidthM(1.75f);
    const float maleHipSpacing = male.skeletal.acetabularSpacingM(1.75f);
    const float femaleHipSpacing = female.skeletal.acetabularSpacingM(1.75f);
    const float maleBrainL =
        male.skeletal.brainVolumeLitres(male.proportions.height);
    const float femaleBrainL =
        female.skeletal.brainVolumeLitres(female.proportions.height);

    json << "{\n";
    json << "  \"profile_build_all_ms\": {\"median\": "
         << median(buildMs) << ", \"mean\": " << mean(buildMs) << "},\n";
    json << "  \"primitives\": " << primCount << ",\n";
    json << "  \"swept_primitives\": " << sweptPrims << ",\n";
    json << "  \"swept_samples\": " << sweptSamples << ",\n";
    json << "  \"geometry_memory_bytes\": " << geomBytes << ",\n";
    json << "  \"model_build_ms\": {\"median\": " << median(modelMs)
         << ", \"mean\": " << mean(modelMs) << "},\n";
    json << "  \"pack_gpu_words_ms\": {\"median\": " << median(packMs)
         << ", \"mean\": " << mean(packMs) << "},\n";
    json << "  \"packed_words\": " << words.size() << ",\n";
    json << "  \"packed_bytes\": " << words.size() * sizeof(glm::vec4) << ",\n";
    json << "  \"surface_groups\": " << model.surfaceGroupCount() << ",\n";
    json << "  \"domains\": " << model.domainCount() << ",\n";
    json << "  \"primitive_bvh_nodes\": " << model.primitiveNodeCount()
         << ",\n";
    json << "  \"group_bvh_nodes\": " << model.groupNodeCount() << ",\n";
    json << "  \"sdf_query_complete_us_per_probe\": " << completeUs << ",\n";
    json << "  \"sdf_query_all_layers_us_per_probe\": " << allLayerUs << ",\n";
    json << "  \"template_library_default_templates\": " << defaultTemplates
         << ",\n";
    json << "  \"template_library_default_reuse_ratio\": " << defaultReuse
         << ",\n";
    json << "  \"anatomy_template_dedup_same_profile\": "
         << (dedupSame ? "true" : "false") << ",\n";
    json << "  \"anatomy_template_male_differs\": "
         << (keyMale != keyA ? "true" : "false") << ",\n";
    json << "  \"deformer_male_configure_update_ms\": "
         << maleBuildMs.front() << ",\n";
    json << "  \"deformer_female_configure_update_ms\": "
         << femaleBuildMs.front() << ",\n";
    json << "  \"deformer_root_translation_update_ms\": "
         << median(rootUpdateMs) << ",\n";
    json << "  \"deformer_left_elbow_partial_update_ms\": "
         << median(elbowUpdateMs) << ",\n";
    json << "  \"deformer_mouth_dental_region_update_ms\": "
         << median(mouthUpdateMs) << ",\n";
    json << "  \"profile_switch_full_rebuild_ms\": " << median(switchMs)
         << ",\n";
    json << "  \"same_stature_175m_shoulder_width_m\": {\"male\": "
         << maleShoulder << ", \"female\": " << femaleShoulder << "},\n";
    json << "  \"same_stature_175m_hip_joint_spacing_m\": {\"male\": "
         << maleHipSpacing << ", \"female\": " << femaleHipSpacing << "},\n";
    json << "  \"reference_stature_brain_volume_l\": {\"male\": "
         << maleBrainL << ", \"female\": " << femaleBrainL << "}\n";
    json << "}\n";
    json.close();

    std::cout << "human_skeleton_cranial_anatomy_benchmark: build median "
              << median(buildMs) << " ms, model/pack "
              << median(modelMs) + median(packMs) << " ms, query "
              << completeUs << " / " << allLayerUs << " us/probe, words "
              << words.size() << ", prims " << primCount << "\n";
    return 0;
}
