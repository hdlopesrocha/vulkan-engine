// CPU validation for the Procedural Texture Lab data model, composition
// coverage normalization, GPU table layout/packing, update propagation and
// versioned preset serialization. Vulkan-free; run by
// scripts/test_procedural_texture_lab.sh before the headless GPU scene runs.

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "src/geometry/procedural/lab/LabCompositionMath.hpp"
#include "src/geometry/procedural/lab/LabGpuPack.hpp"
#include "src/geometry/procedural/lab/LabPreset.hpp"
#include "src/geometry/procedural/lab/ProceduralTextureLabState.hpp"
#include "src/geometry/procedural/ProceduralSdfGraphGpuPack.hpp"
#include "src/geometry/procedural/ProceduralSdfGraphValidation.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureFamily.hpp"
#include "src/geometry/procedural/ProceduralDisplacementEncoding.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/geometry/procedural/ProceduralTextureSourceMetrics.hpp"
#include "src/geometry/procedural/ProceduralTextureStudioCatalog.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/procedural/gpu_types/ProceduralLabGpuTable.hpp"
#include "src/geometry/procedural/gpu_types/ProceduralSdfGraphGpu.hpp"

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

bool close(float a, float b, float eps = 1.0e-5f) {
    return std::fabs(a - b) <= eps;
}

bool vecClose(const glm::vec3& a, const glm::vec3& b, float eps = 1.0e-5f) {
    return close(a.x, b.x, eps) && close(a.y, b.y, eps) &&
           close(a.z, b.z, eps);
}

bool settingsEqual(const ProceduralTextureSettings& a,
                   const ProceduralTextureSettings& b) {
    return a.subtype == b.subtype && a.seed == b.seed &&
           vecClose(a.primaryColor, b.primaryColor) &&
           vecClose(a.secondaryColor, b.secondaryColor) &&
           vecClose(a.jointColor, b.jointColor) &&
           vecClose(a.accentColor, b.accentColor) &&
           close(a.colorVariation, b.colorVariation) &&
           close(a.secondaryMix, b.secondaryMix) &&
           close(a.jointTint, b.jointTint) &&
           close(a.accentAmount, b.accentAmount) &&
           close(a.patternScale, b.patternScale) &&
           close(a.patternAspect, b.patternAspect) &&
           close(a.jointWidth, b.jointWidth) &&
           close(a.jointDepth, b.jointDepth) &&
           close(a.detailScale, b.detailScale) &&
           close(a.warp, b.warp) &&
           close(a.erosion, b.erosion) &&
           close(a.bumpAmplitude, b.bumpAmplitude) &&
           close(a.grainScale, b.grainScale) &&
           close(a.porosity, b.porosity) &&
           close(a.crackAmount, b.crackAmount) &&
           close(a.mossAmount, b.mossAmount) &&
           close(a.strataScale, b.strataScale) &&
           close(a.bevel, b.bevel) &&
           close(a.edgeWear, b.edgeWear) &&
           close(a.relief, b.relief) &&
           close(a.roughness, b.roughness) &&
           close(a.shininess, b.shininess) &&
           close(a.metallic, b.metallic) &&
           close(a.wetness, b.wetness) &&
           close(a.aoStrength, b.aoStrength) &&
           close(a.microDetail, b.microDetail) &&
           close(a.roughnessVariation, b.roughnessVariation) &&
           close(a.glaze, b.glaze) &&
           close(a.macroScale, b.macroScale) &&
           close(a.fiberScale, b.fiberScale) &&
           close(a.cellJitter, b.cellJitter) &&
           close(a.hueJitter, b.hueJitter) &&
           close(a.primaryFraction, b.primaryFraction) &&
           close(a.secondaryFraction, b.secondaryFraction) &&
           close(a.jointFraction, b.jointFraction) &&
           close(a.accentFraction, b.accentFraction) &&
           close(a.organicBlend, b.organicBlend) &&
           close(a.sdfRelief, b.sdfRelief) &&
           a.sdfEnabled == b.sdfEnabled && a.technique == b.technique;
}

LabCompositionEntry makeTestEntry(uint32_t base, float amount, uint32_t seed) {
    LabCompositionEntry e;
    e.baseMaterial = base;
    e.amount = amount;
    resetProceduralTextureSettings(base, e.settings);
    e.settings.seed = seed;
    return e;
}

}  // namespace

int main() {
    // ── GPU mirror layout parity (CPU C++ <-> GLSL offsets) ──────────────
    check(sizeof(ProceduralLabEntryGpu) == 336, "lab entry GPU size 336");
    check(offsetof(ProceduralLabEntryGpu, params) == 0, "lab entry params offset");
    check(offsetof(ProceduralLabEntryGpu, coverage) == 288, "lab entry coverage offset");
    check(offsetof(ProceduralLabEntryGpu, identity) == 304, "lab entry identity offset");
    check(offsetof(ProceduralLabEntryGpu, region) == 320, "lab entry region offset");
    check(sizeof(ProceduralSdfGraphNodeGpu) == 64, "graph node GPU size 64");
    check(sizeof(ProceduralSdfGraphMaterialGpu) == 32, "graph material GPU size 32");
    check(sizeof(ProceduralSdfGraphGpu) == 1760, "graph GPU size 1760");
    check(offsetof(ProceduralSdfGraphGpu, materials) == 32, "graph materials offset");
    check(offsetof(ProceduralSdfGraphGpu, nodes) == 224, "graph nodes offset");
    check(sizeof(ProceduralLabGpuTable) == 215776, "lab table size 215776");
    check(offsetof(ProceduralLabGpuTable, header) == 0, "lab table header offset");
    check(offsetof(ProceduralLabGpuTable, background) == 16, "lab table background offset");
    check(offsetof(ProceduralLabGpuTable, backgroundResponse) == 32,
          "lab table backgroundResponse offset");
    check(offsetof(ProceduralLabGpuTable, noiseA) == 48, "lab table noiseA offset");
    check(offsetof(ProceduralLabGpuTable, noiseB) == 64, "lab table noiseB offset");
    check(offsetof(ProceduralLabGpuTable, mapping) == 80, "lab table mapping offset");
    check(offsetof(ProceduralLabGpuTable, objectInvRotation) == 96,
          "lab table objectInvRotation offset");
    check(offsetof(ProceduralLabGpuTable, biome) == 112, "lab table biome offset");
    check(offsetof(ProceduralLabGpuTable, entries) == 128, "lab table entries offset");
    check(offsetof(ProceduralLabGpuTable, definitionGraphs) == 2816,
          "lab table definitionGraphs offset");
    check(offsetof(ProceduralLabGpuTable, entryGraphs) == 201696,
          "lab table entryGraphs offset");
    check(kLabMaxCompositionEntries == 8u, "max stored entries is 8");
    check(isLabBrush(makeLabBrush()), "lab brush recognised");
    check(isProceduralBrush(makeLabBrush()), "lab brush carries procedural MSB");
    check(brushBaseIndex(makeLabBrush()) == static_cast<int>(kLabBrushBase),
          "lab brush base preserved");
    check(kLabBrushBase != 254u && kLabBrushBase != 255u,
          "lab base does not collide with Normal/Land brush sentinels");
    check(!isLabBrush(makeProceduralBrush(7)), "ordinary procedural brush is not lab brush");

    // ── State defaults and editing ──────────────────────────────────────
    ProceduralTextureLabState state;
    check(state.entries.size() == 3, "default lab composition has three biome entries");
    check(state.viewer.shape == LabShape::Plane, "default lab test shape is Plane");
    {
        const LabStudioLight& fill = state.studio.fill;
        const float d = glm::length(fill.position);
        const float denom = fill.attenuation.x + fill.attenuation.y * d +
                            fill.attenuation.z * d * d;
        const float radiance = denom > 1.0e-6f ? fill.intensity / denom : 0.0f;
        check(fill.enabled && fill.point && radiance > 0.2f && radiance < 1.5f,
              "default studio fill point light is balanced (not over-bright)");
    }
    check(state.entries[0].baseMaterial == 7u &&
              state.entries[1].baseMaterial == 8u &&
              state.entries[2].baseMaterial == 73u,
          "default Rock -> Sand -> Water biome entries");
    check(state.entries[0].instanceId != state.entries[1].instanceId &&
              state.entries[1].instanceId != state.entries[2].instanceId,
          "entries have unique instance ids");
    check(close(state.entries[0].region.x, 0.0f) &&
              close(state.entries[0].region.y, 0.44f) &&
              close(state.entries[1].region.x, 0.34f) &&
              close(state.entries[1].region.y, 0.76f) &&
              close(state.entries[2].region.x, 0.64f) &&
              close(state.entries[2].region.y, 1.0f),
          "default biome intervals progress left-to-right with organic overlap");
    check(state.entries[0].regionIntensity > 0.0f &&
              state.entries[1].regionIntensity > 0.0f &&
              state.entries[2].regionIntensity > 0.0f,
          "default biome intensities set");
    check(state.distribution.maxActiveMaterials == 4u,
          "default max active is 4");
    check(state.revision > 0, "initial revision set");
    const uint64_t rev0 = state.revision;
    check(state.addMaterial(8u), "add material succeeds");
    check(state.revision > rev0 && state.entries.size() == 4, "add propagates revision");
    check(state.entries.back().settings.seed ==
              (1337u + 8u * 7919u),
          "added material gets catalogue seed");
    check(state.addMaterial(9999u) == false, "invalid base rejected");
    for (uint32_t i = 0; state.entries.size() < kLabMaxCompositionEntries; ++i)
        check(state.addMaterial(i % kProceduralTextureBaseCount), "fill to max");
    check(state.entries.size() == kLabMaxCompositionEntries, "max entries reached");
    check(!state.addMaterial(0u), "add refused above max stored entries");
    state.resetToDefaults();

    // ── Coverage normalization / zero / disabled / background ───────────
    state.entries = {
        makeTestEntry(7u, 2.0f, 11u),
        makeTestEntry(74u, 1.0f, 22u),
        makeTestEntry(8u, 0.0f, 33u),
        makeTestEntry(49u, 0.5f, 44u),
    };
    for (size_t i = 0; i < state.entries.size(); ++i)
        state.entries[i].instanceId = static_cast<uint32_t>(i + 1);
    state.entries[3].enabled = false;
    state.distribution.maxActiveMaterials = 8;
    state.distribution.backgroundCoverage = 0.20f;
    sanitizeLabState(state);
    auto active = labActiveEntryIndices(state);
    check(active.size() == 2, "zero-weight and disabled entries excluded");
    check(active[0] == 0u && active[1] == 1u, "active order deterministic by amount");
    auto weights = labNormalizedEntryWeights(state, active);
    check(weights.size() == 2u, "two active weights");
    check(close(weights[0], 2.0f / 3.0f) && close(weights[1], 1.0f / 3.0f),
          "relative amounts normalize to one");
    check(close(labNormalizedBackgroundCoverage(state, true), 0.20f),
          "explicit background coverage retained");
    check(close(labMaterialCoverage(state, true), 0.80f),
          "material coverage is 1 - background");
    // Internal fractions must not influence coverage weights.
    const auto weightsBefore = weights;
    state.entries[0].settings.primaryFraction = 10.0f;
    state.entries[0].settings.secondaryFraction = 80.0f;
    state.entries[0].settings.jointFraction = 5.0f;
    state.entries[0].settings.accentFraction = 5.0f;
    auto weightsAfter = labNormalizedEntryWeights(state,
                                                  labActiveEntryIndices(state));
    check(weightsAfter.size() == weightsBefore.size() &&
              close(weightsAfter[0], weightsBefore[0]) &&
              close(weightsAfter[1], weightsBefore[1]),
          "internal component fractions independent from composition coverage");
    // Zero weight explicitly excluded, all disabled -> full background.
    state.entries[0].amount = 0.0f;
    state.entries[1].enabled = false;
    active = labActiveEntryIndices(state);
    check(active.empty(), "no active entries after zero/disable");
    check(close(labNormalizedBackgroundCoverage(state, false), 1.0f),
          "no active entries forces full background coverage");
    check(close(labMaterialCoverage(state, false), 0.0f),
          "no active entries leaves zero material coverage");
    {
        auto emptyPacked = packProceduralLabGpuTable(state);
        check(emptyPacked.header.x == 0u &&
                  close(emptyPacked.background.w, 1.0f),
              "loaded/no-active composition uses full background");
    }
    // SDF disabled excludes an entry from live 3D composition.
    state.entries[0].amount = 1.0f;
    state.entries[1].enabled = true;
    state.entries[0].settings.sdfEnabled = false;
    active = labActiveEntryIndices(state);
    check(active.size() == 1u && active[0] == 1u,
          "SDF-disabled entry excluded from active 3D composition");
    state.resetToDefaults();

    // ── Max active cap and deterministic selection ──────────────────────
    state.entries.clear();
    const float amounts[] = {0.5f, 2.0f, 1.0f, 3.0f, 0.25f, 1.0f};
    for (uint32_t i = 0; i < 6; ++i) {
        auto e = makeTestEntry(i + 1u, amounts[i], 100u + i);
        e.instanceId = i + 1u;
        state.entries.push_back(e);
    }
    state.nextInstanceId = 7u;
    state.distribution.maxActiveMaterials = 3;
    active = labActiveEntryIndices(state);
    check(active.size() == 3u, "max active cap enforced");
    check(active[0] == 3u && active[1] == 1u && active[2] == 2u,
          "strongest entries selected; equal amounts keep earlier index");
    state.distribution.maxActiveMaterials = 99;
    sanitizeLabState(state);
    check(state.distribution.maxActiveMaterials == kLabMaxCompositionEntries,
          "max active clamped to stored-entry maximum");
    state.distribution.maxActiveMaterials = 0;
    sanitizeLabState(state);
    check(state.distribution.maxActiveMaterials == 1u,
          "max active clamped to at least one");
    state.distribution.maxActiveMaterials = 3;
    state.resetToDefaults();

    // ── Duplicates and independent seeds/settings ──────────────────────
    state.entries.clear();
    state.nextInstanceId = 1u;
    state.addMaterial(57u);
    state.entries[0].settings.seed = 1234u;
    state.entries[0].amount = 0.7f;
    const int dup = state.duplicateEntry(0);
    check(dup == 1 && state.entries.size() == 2u, "duplicate inserts after source");
    check(state.entries[1].instanceId != state.entries[0].instanceId,
          "duplicate gets new instance id");
    check(settingsEqual(state.entries[0].settings, state.entries[1].settings),
          "duplicate initially copies settings");
    state.entries[1].settings.seed = 9999u;
    state.entries[1].settings.primaryColor = glm::vec3(0.12f, 0.34f, 0.56f);
    state.entries[1].amount = 0.2f;
    check(state.entries[0].settings.seed == 1234u && close(state.entries[0].amount, 0.7f),
          "editing duplicate leaves original untouched");
    check(state.entries[1].settings.seed != state.entries[0].settings.seed,
          "duplicate has independent seed");
    auto packedDup = packProceduralLabGpuTable(state);
    check(packedDup.header.x == 2u, "both duplicate instances active");
    check(packedDup.entries[0].params.header.w !=
              packedDup.entries[1].params.header.w,
          "independent seeds packed per instance");
    uint32_t count57 = 0;
    for (uint32_t i = 0; i < packedDup.header.x; ++i)
        if (packedDup.entries[i].identity.y == 57.0f) ++count57;
    check(count57 == 2u, "multiple instances of same base coexist");
    check(state.removeEntry(1), "remove entry succeeds");
    check(state.entries.size() == 1u && state.selectedEntry == 0u,
          "selection clamps after removal");

    // ── Parameter packing / CPU-GPU layout consistency / determinism ───
    state.resetToDefaults();
    state.entries.resize(2);
    state.entries[0].baseMaterial = 7u;
    resetProceduralTextureSettings(7u, state.entries[0].settings);
    state.entries[0].settings.subtype = 3u;
    state.entries[0].settings.seed = 424242u;
    state.entries[0].settings.primaryColor = glm::vec3(0.11f, 0.22f, 0.33f);
    state.entries[0].settings.secondaryColor = glm::vec3(0.44f, 0.55f, 0.66f);
    state.entries[0].settings.jointColor = glm::vec3(0.07f, 0.08f, 0.09f);
    state.entries[0].settings.accentColor = glm::vec3(0.21f, 0.31f, 0.41f);
    state.entries[0].settings.colorVariation = 0.21f;
    state.entries[0].settings.secondaryMix = 0.22f;
    state.entries[0].settings.jointTint = 0.23f;
    state.entries[0].settings.accentAmount = 0.24f;
    state.entries[0].settings.patternScale = 8.5f;
    state.entries[0].settings.patternAspect = 1.7f;
    state.entries[0].settings.jointWidth = 0.11f;
    state.entries[0].settings.jointDepth = 0.77f;
    state.entries[0].settings.detailScale = 6.25f;
    state.entries[0].settings.warp = 0.66f;
    state.entries[0].settings.erosion = 0.44f;
    state.entries[0].settings.bumpAmplitude = 1.3f;
    state.entries[0].settings.grainScale = 21.0f;
    state.entries[0].settings.porosity = 0.31f;
    state.entries[0].settings.crackAmount = 0.42f;
    state.entries[0].settings.mossAmount = 0.53f;
    state.entries[0].settings.strataScale = 7.0f;
    state.entries[0].settings.bevel = 0.64f;
    state.entries[0].settings.edgeWear = 0.35f;
    state.entries[0].settings.relief = 1.15f;
    state.entries[0].settings.roughness = 0.49f;
    state.entries[0].settings.shininess = 0.61f;
    state.entries[0].settings.metallic = 0.72f;
    state.entries[0].settings.wetness = 0.18f;
    state.entries[0].settings.aoStrength = 0.88f;
    state.entries[0].settings.microDetail = 0.77f;
    state.entries[0].settings.roughnessVariation = 0.58f;
    state.entries[0].settings.glaze = 0.29f;
    state.entries[0].settings.macroScale = 2.75f;
    state.entries[0].settings.fiberScale = 11.0f;
    state.entries[0].settings.cellJitter = 0.63f;
    state.entries[0].settings.hueJitter = 0.47f;
    state.entries[0].settings.primaryFraction = 51.0f;
    state.entries[0].settings.secondaryFraction = 22.0f;
    state.entries[0].settings.jointFraction = 17.0f;
    state.entries[0].settings.accentFraction = 10.0f;
    state.entries[0].settings.organicBlend = 0.68f;
    state.entries[0].settings.sdfRelief = 1.4f;
    state.entries[0].settings.displacementPositive = 1.3f;
    state.entries[0].settings.displacementNegative = 0.6f;
    state.entries[0].settings.displacementStrength = 0.9f;
    state.entries[0].settings.displacementDetailScale = 1.5f;
    state.entries[0].settings.displacementNoiseIntensity = 0.4f;
    state.entries[0].settings.displacementScales = 3u;
    state.entries[0].settings.displacementInfluence = 0.6f;
    state.entries[0].settings.sdfEnabled = true;
    state.entries[0].settings.technique = ProceduralCompositionTechnique::Intersection;
    state.entries[0].amount = 0.8f;
    state.entries[0].scale = 1.25f;
    state.entries[0].blendIntensity = 0.55f;
    state.entries[0].blendSoftness = 0.45f;
    state.entries[0].randomVariation = 0.35f;
    state.entries[0].region = glm::vec2(0.05f, 0.42f);
    state.entries[0].regionIntensity = 0.85f;
    state.entries[0].regionSoftness = 0.30f;
    state.entries[1].baseMaterial = 74u;
    resetProceduralTextureSettings(74u, state.entries[1].settings);
    state.entries[1].amount = 0.2f;
    state.distribution.style = LabDistributionStyle::NoiseDriven;
    state.distribution.noiseAlgorithm = LabNoiseAlgorithm::Voronoi;
    state.distribution.noiseScale = 0.033f;
    state.distribution.frequency = 4.5f;
    state.distribution.octaves = 5;
    state.distribution.persistence = 0.62f;
    state.distribution.domainWarp = 0.45f;
    state.distribution.cellJitter = 0.81f;
    state.distribution.contrast = 1.7f;
    state.distribution.transitionSoftness = 0.28f;
    state.distribution.seed = 777u;
    state.distribution.backgroundCoverage = 0.12f;
    state.distribution.backgroundColor = glm::vec3(0.13f, 0.14f, 0.15f);
    state.distribution.backgroundRoughness = 0.66f;
    state.distribution.backgroundMetallic = 0.33f;
    state.distribution.maxActiveMaterials = 4u;
    state.viewer.shape = LabShape::RoundedCube;
    state.viewer.objectScale = 1.35f;
    state.viewer.objectRotationDeg = glm::vec3(25.0f, -15.0f, 8.0f);
    state.viewer.mappingScale = 1.6f;
    state.viewer.mappingSpace = LabMappingSpace::Object;
    state.studio.key.azimuthDeg = 77.0f;
    state.studio.fill.enabled = false;
    state.studio.ambientIntensity = 0.42f;
    state.studio.backgroundColor = glm::vec3(0.21f, 0.22f, 0.23f);
    sanitizeLabState(state);
    state.touch();

    auto packed = packProceduralLabGpuTable(state);
    auto packed2 = packProceduralLabGpuTable(state);
    check(std::memcmp(&packed, &packed2, sizeof(packed)) == 0,
          "GPU table packing deterministic");
    check(packed.header.x == 2u, "active count packed");
    check(packed.header.y == static_cast<uint32_t>(LabDistributionStyle::NoiseDriven),
          "distribution style packed");
    check(packed.header.z == static_cast<uint32_t>(LabNoiseAlgorithm::Voronoi),
          "noise algorithm packed");
    check(packed.header.w == 777u, "distribution seed packed");
    check(close(packed.background.w, 0.12f), "background coverage packed");
    check(vecClose(glm::vec3(packed.background), state.distribution.backgroundColor),
          "background colour packed");
    check(close(packed.backgroundResponse.x, 0.66f) &&
              close(packed.backgroundResponse.y, 0.33f) &&
              close(packed.backgroundResponse.z, 0.88f) &&
              close(packed.backgroundResponse.w, 1.6f),
          "background response / material coverage / mapping scale packed");
    check(close(packed.noiseA.x, 0.033f) && close(packed.noiseA.y, 4.5f) &&
              close(packed.noiseA.z, 5.0f) && close(packed.noiseA.w, 0.62f),
          "noise A packed");
    check(close(packed.noiseB.x, 0.45f) && close(packed.noiseB.y, 0.81f) &&
              close(packed.noiseB.z, 1.7f) && close(packed.noiseB.w, 0.28f),
          "noise B packed");
    check(packed.mapping.x == 1.0f && close(packed.mapping.y, 1.0f / 1.35f),
          "mapping space and inverse object scale packed");
    float expectedMaxBound = 0.0f;
    float expectedMaxRelief = 0.0f;
    {
        const std::vector<uint32_t> active = labActiveEntryIndices(state);
        for (size_t i = 0; i < active.size() && i < packed.header.x; ++i) {
            const ProceduralTextureSettings& settings =
                state.entries[active[i]].settings;
            const float relief =
                std::clamp(settings.sdfRelief, 0.0f, 8.0f) *
                std::clamp(settings.relief, 0.0f, 2.0f) *
                std::clamp(settings.bumpAmplitude, 0.0f, 2.0f);
            const float gain = std::max(settings.displacementPositive,
                                        settings.displacementNegative);
            const float detailMax =
                settings.displacementNoiseIntensity * 0.24f * 0.8f;
            const float effectiveRelief =
                relief * std::clamp(settings.displacementStrength, 0.0f, 1.5f) *
                (std::max(gain, 0.0f) + detailMax);
            expectedMaxRelief = std::max(expectedMaxRelief, effectiveRelief);
            expectedMaxBound = std::max(
                expectedMaxBound,
                effectiveRelief *
                    std::max(packed.entries[i].params.lipParams.x, 1.0e-4f));
        }
    }
    check(expectedMaxRelief > 0.0f &&
              close(packed.mapping.z, expectedMaxBound, 1.0e-4f),
          "composed geometry relief*Lq bound packed");
    check(close(packed.mapping.w, expectedMaxRelief, 1.0e-4f),
          "max live SDF relief packed");
    // Entry 0 has amount 0.8 vs 0.2 -> normalized 0.8 and 0.2 (active order).
    const ProceduralLabEntryGpu* e0 = &packed.entries[0];
    const ProceduralLabEntryGpu* e1 = &packed.entries[1];
    if (e0->identity.y != 7.0f) std::swap(e0, e1);
    check(e0->identity.y == 7.0f && e1->identity.y == 74.0f,
          "entry identities packed by base material");
    check(close(e0->coverage.x, 0.8f) && close(e1->coverage.x, 0.2f),
          "normalized entry coverage weights packed (not multiplied by bg)");
    check(close(e0->coverage.y, 1.25f) && close(e0->coverage.z, 0.55f) &&
              close(e0->coverage.w, 0.45f),
          "entry scale / blend intensity / softness packed");
    check(close(e0->identity.x, static_cast<float>(state.entries[0].instanceId)) &&
              close(e0->identity.z, 0.35f) && e0->identity.w == 1.0f,
          "entry identity / variation / enabled packed");
    check(close(e0->region.x, 0.05f) && close(e0->region.y, 0.42f) &&
              close(e0->region.z, 0.85f) && close(e0->region.w, 0.30f),
          "entry biome region / intensity / softness packed");
    check(close(packed.biome.x, kLabPlaneHalfExtentXZ) &&
              packed.biome.y > 0.0f && packed.biome.y <= 0.55f,
          "test plane biome span and organic warp packed");
    check(e0->params.header.x == 7u && e0->params.header.z == 3u &&
              e0->params.header.w == 424242u,
          "entry profile header packed");
    check(vecClose(glm::vec3(e0->params.colorA), glm::vec3(0.11f, 0.22f, 0.33f)) &&
              close(e0->params.colorA.w, 0.21f) &&
              vecClose(glm::vec3(e0->params.colorB), glm::vec3(0.44f, 0.55f, 0.66f)) &&
              vecClose(glm::vec3(e0->params.colorC), glm::vec3(0.07f, 0.08f, 0.09f)) &&
              vecClose(glm::vec3(e0->params.colorD), glm::vec3(0.21f, 0.31f, 0.41f)),
          "entry colours packed");
    check(close(e0->params.surfaceA.x, 0.49f) && close(e0->params.surfaceA.z, 0.72f) &&
              close(e0->params.surfaceA.w, 0.18f) && close(e0->params.surfaceB.w, 0.29f),
          "entry PBR response packed (metallic preserved)");
    check(close(e0->params.componentA.x, 51.0f) &&
              close(e0->params.componentA.y, 22.0f) &&
              close(e0->params.componentA.z, 17.0f) &&
              close(e0->params.componentA.w, 10.0f) &&
              close(e0->params.componentB.x, 0.68f) &&
              close(e0->params.componentB.y, 1.4f) &&
              close(e0->params.componentB.z,
                    static_cast<float>(ProceduralCompositionTechnique::Intersection)) &&
              close(e0->params.componentB.w, 1.0f),
          "entry internal composition fractions/technique packed");
    // Update propagation: edit only entry 1; entry 0 record stays identical,
    // header stays identical.
    ProceduralLabGpuTable previous = packed;
    state.entries[1].settings.roughness = 0.31f;
    state.touch();
    auto updated = packProceduralLabGpuTable(state);
    check(std::memcmp(&updated.header, &previous.header,
                      offsetof(ProceduralLabGpuTable, entries)) == 0,
          "material edit keeps global table header unchanged");
    const ProceduralLabEntryGpu* old0 = &previous.entries[0];
    const ProceduralLabEntryGpu* new0 = &updated.entries[0];
    const ProceduralLabEntryGpu* old1 = &previous.entries[1];
    const ProceduralLabEntryGpu* new1 = &updated.entries[1];
    if (old0->identity.y != 7.0f) {
        std::swap(old0, old1); std::swap(new0, new1);
    }
    check(std::memcmp(old0, new0, sizeof(ProceduralLabEntryGpu)) == 0,
          "unedited entry record unchanged after editing another entry");
    check(std::memcmp(old1, new1, sizeof(ProceduralLabEntryGpu)) != 0,
          "modified entry record changes");
    state.entries[0].settings.roughness = 0.27f;
    state.touch();
    auto dominantUpdated = packProceduralLabGpuTable(state);
    check(std::memcmp(&dominantUpdated.entries[1], &updated.entries[1],
                      sizeof(ProceduralLabEntryGpu)) == 0,
          "editing dominant entry leaves other entry record unchanged");
    const ProceduralLabEntryGpu* dupOld = nullptr;
    const ProceduralLabEntryGpu* dupNew = nullptr;
    for (uint32_t i = 0; i < updated.header.x; ++i) {
        if (updated.entries[i].identity.y == 7.0f) {
            dupOld = &updated.entries[i];
            dupNew = &dominantUpdated.entries[i];
            break;
        }
    }
    check(dupOld && dupNew &&
              std::memcmp(dupOld, dupNew, sizeof(ProceduralLabEntryGpu)) != 0,
          "editing dominant entry updates its record");
    // Rotation changes mapping inverse quaternion and object-space mapping.
    state.viewer.objectRotationDeg = glm::vec3(90.0f, 0.0f, 0.0f);
    auto rotated = packProceduralLabGpuTable(state);
    check(std::memcmp(&rotated.objectInvRotation,
                      &previous.objectInvRotation,
                      sizeof(glm::vec4)) != 0,
          "object rotation changes packed inverse quaternion");
    check(close(glm::length(glm::vec4(rotated.objectInvRotation)), 1.0f, 1.0e-4f),
          "inverse rotation quaternion normalized");

    // ── Preset versioned serialization round-trip ───────────────────────
    LabPreset p;
    p.name = "Unit Test Preset";
    p.state = state;
    p.state.studio.key.point = true;
    p.state.studio.key.position = glm::vec3(11.0f, 22.0f, 33.0f);
    p.state.studio.key.color = glm::vec3(0.9f, 0.8f, 0.7f);
    p.state.studio.fill.azimuthDeg = 123.0f;
    p.state.studio.fill.elevationDeg = 44.0f;
    p.state.studio.rim.enabled = false;
    p.state.studio.rigRotationDeg = 55.0f;
    p.state.studio.ambientColor = glm::vec3(0.6f, 0.7f, 0.8f);
    p.state.studio.zenithColor = glm::vec3(0.2f, 0.3f, 0.4f);
    p.state.studio.shadows = false;
    p.state.previewMode = LabPreviewMode::SdfGeometry;
    std::vector<uint8_t> bytes;
    std::string error;
    check(serializeLabPreset(p, bytes, &error), "preset serialize succeeds: " + error);
    check(bytes.size() > 64, "preset payload non-trivial");
    LabPreset restored;
    check(deserializeLabPreset(bytes.data(), bytes.size(), restored, &error),
          "preset deserialize succeeds: " + error);
    check(restored.name == p.name, "preset name round-trips");
    check(restored.state.viewer.shape == p.state.viewer.shape &&
              close(restored.state.viewer.objectScale, p.state.viewer.objectScale) &&
              vecClose(restored.state.viewer.objectRotationDeg,
                       p.state.viewer.objectRotationDeg) &&
              close(restored.state.viewer.mappingScale, p.state.viewer.mappingScale) &&
              restored.state.viewer.mappingSpace == p.state.viewer.mappingSpace,
          "preset viewer/mapping round-trips");
    check(restored.state.distribution.style == p.state.distribution.style &&
              restored.state.distribution.noiseAlgorithm == p.state.distribution.noiseAlgorithm &&
              close(restored.state.distribution.noiseScale, p.state.distribution.noiseScale) &&
              close(restored.state.distribution.frequency, p.state.distribution.frequency) &&
              restored.state.distribution.octaves == p.state.distribution.octaves &&
              close(restored.state.distribution.persistence, p.state.distribution.persistence) &&
              close(restored.state.distribution.domainWarp, p.state.distribution.domainWarp) &&
              close(restored.state.distribution.cellJitter, p.state.distribution.cellJitter) &&
              close(restored.state.distribution.contrast, p.state.distribution.contrast) &&
              close(restored.state.distribution.transitionSoftness, p.state.distribution.transitionSoftness) &&
              restored.state.distribution.seed == p.state.distribution.seed &&
              close(restored.state.distribution.backgroundCoverage, p.state.distribution.backgroundCoverage) &&
              vecClose(restored.state.distribution.backgroundColor, p.state.distribution.backgroundColor) &&
              close(restored.state.distribution.backgroundRoughness, p.state.distribution.backgroundRoughness) &&
              close(restored.state.distribution.backgroundMetallic, p.state.distribution.backgroundMetallic) &&
              restored.state.distribution.maxActiveMaterials == p.state.distribution.maxActiveMaterials,
          "preset distribution round-trips");
    check(restored.state.entries.size() == p.state.entries.size(),
          "preset entry count round-trips");
    for (size_t i = 0; i < restored.state.entries.size(); ++i) {
        const auto& a = restored.state.entries[i];
        const auto& b = p.state.entries[i];
        check(a.instanceId == b.instanceId && a.baseMaterial == b.baseMaterial &&
                  a.enabled == b.enabled && close(a.amount, b.amount) &&
                  close(a.scale, b.scale) &&
                  close(a.blendIntensity, b.blendIntensity) &&
                  close(a.blendSoftness, b.blendSoftness) &&
                  close(a.randomVariation, b.randomVariation) &&
                  close(a.region.x, b.region.x) &&
                  close(a.region.y, b.region.y) &&
                  close(a.regionIntensity, b.regionIntensity) &&
                  close(a.regionSoftness, b.regionSoftness),
              "preset entry identity/coverage/biome region round-trips");
        check(settingsEqual(a.settings, b.settings),
              "preset complete material parameter overrides round-trip");
    }
    const auto& ls = restored.state.studio;
    const auto& os = p.state.studio;
    check(ls.key.point == os.key.point && vecClose(ls.key.position, os.key.position) &&
              vecClose(ls.key.color, os.key.color) && close(ls.key.intensity, os.key.intensity) &&
              close(ls.fill.azimuthDeg, os.fill.azimuthDeg) &&
              close(ls.fill.elevationDeg, os.fill.elevationDeg) &&
              ls.rim.enabled == os.rim.enabled &&
              close(ls.rigRotationDeg, os.rigRotationDeg) &&
              vecClose(ls.ambientColor, os.ambientColor) &&
              close(ls.ambientIntensity, os.ambientIntensity) &&
              vecClose(ls.backgroundColor, os.backgroundColor) &&
              vecClose(ls.zenithColor, os.zenithColor) &&
              ls.shadows == os.shadows,
          "preset studio lighting round-trips");
    check(restored.state.previewMode == p.state.previewMode,
          "preset preview mode round-trips");
    auto restoredPacked = packProceduralLabGpuTable(restored.state);
    auto originalPacked = packProceduralLabGpuTable(p.state);
    check(std::memcmp(&restoredPacked, &originalPacked, sizeof(restoredPacked)) == 0,
          "restored preset packs identical GPU table");

    // Version/magic/truncation compatibility.
    std::vector<uint8_t> bad = bytes;
    bad[0] = 'X';
    check(!deserializeLabPreset(bad.data(), bad.size(), restored, &error),
          "invalid magic rejected");
    bad = bytes;
    const uint32_t badVersion = kLabPresetVersion + 1u;
    std::memcpy(bad.data() + 8, &badVersion, sizeof(badVersion));
    check(!deserializeLabPreset(bad.data(), bad.size(), restored, &error),
          "unsupported future preset version rejected");
    bad = bytes;
    const uint32_t oldVersion = 0u;
    std::memcpy(bad.data() + 8, &oldVersion, sizeof(oldVersion));
    check(!deserializeLabPreset(bad.data(), bad.size(), restored, &error),
          "unsupported old preset version rejected");
    check(!deserializeLabPreset(bytes.data(), bytes.size() / 2, restored, &error),
          "truncated preset rejected");
    std::vector<uint8_t> trailing = bytes;
    trailing.push_back(0u);
    check(!deserializeLabPreset(trailing.data(), trailing.size(), restored, &error),
          "unexpected trailing preset data rejected");
    // File save/load round-trip under /tmp/opencode.
    const std::string tmpPath = "/tmp/opencode/procedural_texture_lab_test.ptlab";
    check(saveLabPreset(p, tmpPath, &error), "preset file save succeeds: " + error);
    LabPreset fromFile;
    check(loadLabPreset(fromFile, tmpPath, &error), "preset file load succeeds: " + error);
    check(fromFile.name == p.name && fromFile.state.entries.size() == p.state.entries.size(),
          "preset file round-trips");

    // ── Built-in representative presets ─────────────────────────────────
    const auto& builtIns = builtInLabPresets();
    check(builtIns.size() == 8u, "eight built-in representative presets");
    const char* expectedNames[] = {
        "Rock + Moss", "Sand + Gravel", "Soil + Grass", "Rock + Sand + Soil",
        "Wood + Moss", "Metal + Rust", "Brick + Mortar", "Snow + Rock"};
    for (size_t i = 0; i < builtIns.size() && i < 8; ++i) {
        check(builtIns[i].name == expectedNames[i],
              std::string("built-in preset name ") + expectedNames[i]);
        LabPreset copy = builtIns[i];
        copy.state.touch();
        auto table = packProceduralLabGpuTable(copy.state);
        check(table.header.x == copy.state.entries.size() && table.header.x >= 2u,
              std::string("built-in preset packs all entries: ") + std::to_string(copy.state.entries[0].settings.seed));
        for (const LabCompositionEntry& e : copy.state.entries) {
            check(e.baseMaterial < kProceduralTextureBaseCount,
                  "built-in preset base material valid");
            check(e.settings.sdfEnabled, "built-in preset entries enable live SDF");
        }
        check(close(labNormalizedBackgroundCoverage(copy.state, true),
                    copy.state.distribution.backgroundCoverage),
              "built-in preset background coverage valid");
        std::vector<uint8_t> data;
        check(serializeLabPreset(copy, data, &error),
              "built-in preset serializes");
        LabPreset roundTrip;
        check(deserializeLabPreset(data.data(), data.size(), roundTrip, &error),
              "built-in preset deserializes");
        check(roundTrip.name == copy.name, "built-in preset name survives serialization");
    }
    check(findBuiltInLabPreset("Rock + Moss") != nullptr, "find built-in preset");
    check(findBuiltInLabPreset("Missing") == nullptr, "unknown preset lookup is null");
    check(close(builtIns[6].state.distribution.backgroundCoverage, 0.04f) &&
              vecClose(builtIns[6].state.distribution.backgroundColor,
                       glm::vec3(0.20f, 0.19f, 0.17f)),
          "Brick + Mortar preset keeps explicit background coverage");
    check(close(builtIns[7].state.distribution.noiseScale, 0.016f) &&
              builtIns[7].state.viewer.shape == LabShape::RoundedCube,
          "Snow + Rock preset keeps viewer/shape overrides");

    // Deterministic randomizer still produces a valid, sanitized state.
    LabPreset randomPreset = builtIns[0];
    const uint64_t beforeRandom = randomPreset.state.revision;
    randomizeLabPreset(randomPreset.state, 12345u);
    LabPreset randomAgain = builtIns[0];
    randomizeLabPreset(randomAgain.state, 12345u);
    check(randomPreset.state.revision > beforeRandom, "randomize bumps revision");
    auto rp1 = packProceduralLabGpuTable(randomPreset.state);
    auto rp2 = packProceduralLabGpuTable(randomAgain.state);
    check(std::memcmp(&rp1, &rp2, sizeof(rp1)) == 0,
          "randomize is deterministic for the same seed");

    // ── Per-texture GPU SDF graph catalogue (all 113 packs) ─────────────
    {
        const auto& defs = proceduralTextureStudioDefinitions();
        check(defs.size() == kProceduralTextureBaseCount,
              "studio catalogue covers all 113 packs");
        std::set<uint64_t> hashes;
        std::set<std::string> topologies;
        uint32_t wetDefinitions = 0u, lavaDefinitions = 0u;
        uint32_t flagCounts[16] = {};
        for (uint32_t i = 0; i < defs.size(); ++i) {
            const ProceduralTextureStudioDefinition& d = defs[i];
            const ProceduralTextureInfo* info = proceduralTextureInfo(i);
            check(d.id == i && info && d.name == info->name,
                  "studio definition keeps canonical id/name order");
            check(!d.category.empty() && !d.subtype.empty() &&
                      !d.description.empty(),
                  "studio definition metadata present: " + d.name);
            check(d.source.name && std::string(d.source.name) == d.name,
                  "source metrics joined to definition: " + d.name);
            for (uint32_t bit = 0; bit < 16u; ++bit) {
                if (hasSourceFlag(d.source.flags,
                                  static_cast<ProceduralTextureSourceFlag>(1u << bit)))
                    ++flagCounts[bit];
            }
            check(std::filesystem::exists(
                      std::string("assets/textures/") + d.name + "/COLOR.jpg"),
                  "source pack assets exist on disk: " + d.name);
            check(d.graph.nodes.size() >= 8u &&
                      d.graph.nodes.size() <= kProceduralSdfGraphMaxNodes,
                  "individual graph node count bounded: " + d.name);
            ProceduralSdfGraphValidation v;
            check(validateProceduralSdfGraph(d.graph, &v) && v.valid,
                  "studio graph structurally valid: " + d.name + " " +
                      d.validationSummary);
            check(v.complete && v.geometryNodes >= 2u && v.csgNodes >= 1u &&
                      v.noiseNodes >= 3u && v.realismNodes >= 1u &&
                      v.materialNodes >= 1u && v.scaleLevels == 7u &&
                      v.uniqueMaterials >= 2u,
                  "studio graph complete multi-scale material-aware definition: " +
                      d.name);
            hashes.insert(d.graphHash);
            std::string topo;
            for (const ProceduralSdfGraphNode& n : d.graph.nodes) {
                topo += std::to_string(static_cast<uint32_t>(n.op));
                topo += ",";
            }
            topologies.insert(topo);
            check(d.graphHash == proceduralSdfGraphHash(d.graph),
                  "graph hash deterministic: " + d.name);
            check(d.quality.structurallyValid && d.quality.complete &&
                      d.quality.graphNodeCount == d.graph.nodes.size() &&
                      d.quality.authoringScore > 0.5f,
                  "studio definition quality summary: " + d.name);
            check(d.quality.mapCount == 5u &&
                      d.referenceMaps.size() == 5u,
                  "five reference maps recorded: " + d.name);
            for (const ProceduralTextureReferenceMap& r : d.referenceMaps) {
                check(r.present && !r.mapName.empty() &&
                          r.relativePath.find("assets/textures/") == 0 &&
                          r.width > 0u && r.height > 0u,
                      "reference map provenance present: " + d.name + "/" + r.mapName);
                check(std::filesystem::exists(r.relativePath),
                      "reference map file exists: " + r.relativePath);
            }
            check(!d.parameters.empty(),
                  "per-texture editable parameter metadata present: " + d.name);
            for (const ProceduralTextureStudioParameter& p : d.parameters) {
                if (p.nodeIndex >= d.graph.nodes.size() || p.bank > 1u ||
                    p.component > 3u || p.label == nullptr) {
                    check(false, "parameter metadata references graph node: " + d.name);
                    break;
                }
            }
            if (hasSourceFlag(d.source.flags,
                              ProceduralTextureSourceFlag::WetTarget)) {
                ++wetDefinitions;
                bool wetNode = false, puddleNode = false;
                for (const ProceduralSdfGraphNode& n : d.graph.nodes) {
                    if (n.op == ProceduralSdfNodeOp::RealismWetFilm) wetNode = true;
                    if (n.op == ProceduralSdfNodeOp::RealismPuddles) puddleNode = true;
                }
                check(wetNode, "wet target graph carries wet-film operator: " + d.name);
                if (hasSourceFlag(d.source.flags,
                                  ProceduralTextureSourceFlag::PuddleTarget))
                    check(puddleNode,
                          "standing-water target carries puddle operator: " + d.name);
            }
            if (hasSourceFlag(d.source.flags,
                              ProceduralTextureSourceFlag::NonWaterFluid)) {
                ++lavaDefinitions;
                bool lavaNode = false;
                for (const ProceduralSdfGraphNode& n : d.graph.nodes)
                    if (n.op == ProceduralSdfNodeOp::RealismLava) lavaNode = true;
                check(lavaNode, "lava graph carries lava realism operator");
            }
        }
        check(hashes.size() == defs.size(), "all 113 graph hashes are unique");
        check(topologies.size() >= 60u,
              "individual per-pack graph topologies, not one generic per category");
        check(wetDefinitions == 6u, "six audited wetness-target definitions");
        check(lavaDefinitions == 1u, "one non-water lava definition");
        check(flagCounts[0] == 10u && flagCounts[1] == 13u &&
                  flagCounts[2] == 12u && flagCounts[3] == 9u &&
                  flagCounts[4] == 13u && flagCounts[5] == 3u &&
                  flagCounts[6] == 10u && flagCounts[7] == 11u &&
                  flagCounts[8] == 10u && flagCounts[9] == 28u &&
                  flagCounts[10] == 6u && flagCounts[11] == 2u &&
                  flagCounts[12] == 2u && flagCounts[13] == 1u &&
                  flagCounts[14] == 1u && flagCounts[15] == 1u,
              "audited anomaly/wetness flag counts preserved for all 113 packs");
        // Reference-map exception audit.
        const auto* grass = proceduralTextureStudioDefinition(63u);
        check(grass && grass->referenceMaps[3].width == 512u &&
                  grass->referenceMaps[3].generatedFallback,
              "Grass_003 neutral 512 OCC anomaly recorded");
        const auto* forest = proceduralTextureStudioDefinition(67u);
        check(forest && forest->referenceMaps[0].width == 2048u,
              "Forest_Floor_004 2048 resolution recorded");
        const auto* plaster = proceduralTextureStudioDefinition(92u);
        check(plaster && plaster->referenceMaps[0].width == 256u,
              "Plaster_002 256 resolution recorded");
        const auto* azulejo = proceduralTextureStudioDefinition(111u);
        check(azulejo && azulejo->referenceMaps[0].width == 2048u,
              "Azulejos_001 2048 resolution recorded");
        const auto* tiles = proceduralTextureStudioDefinition(44u);
        check(tiles && tiles->referenceMaps[4].derivedFromSpec &&
                  hasSourceFlag(tiles->source.flags,
                                ProceduralTextureSourceFlag::SpecDerivedRoughness),
              "SPEC-derived roughness recorded for Tiles_002");
        const auto* snow = proceduralTextureStudioDefinition(9u);
        check(snow && hasSourceFlag(snow->source.flags,
                                    ProceduralTextureSourceFlag::FrozenSnow),
              "Snow_001 frozen flag recorded without wet conflict");
    }

    // ── Graph authoring helpers, packing and GPU table graphs ───────────
    {
        ProceduralSdfGraph graph;
        resetProceduralSdfGraph(graph);
        check(graph.nodes.empty() && graph.outputNode == kProceduralSdfNoInput,
              "reset graph clears nodes/output");
        const uint32_t prim = addProceduralSdfGraphNode(
            graph, ProceduralSdfNodeOp::RoundBox, 0u);
        const uint32_t noise = addProceduralSdfGraphNode(
            graph, ProceduralSdfNodeOp::NoiseFbm, 0u, prim);
        const uint32_t second = addProceduralSdfGraphNode(
            graph, ProceduralSdfNodeOp::Pebble, 1u);
        const uint32_t csg = addProceduralSdfGraphNode(
            graph, ProceduralSdfNodeOp::CsgMaterialUnion, 0u, prim, second);
        check(prim == 0u && noise == 1u && second == 2u && csg == 3u,
              "graph node append order and indices");
        ProceduralSdfGraphValidation v;
        validateProceduralSdfGraph(graph, &v);
        check(v.valid && v.geometryNodes == 2u && v.csgNodes == 1u &&
                  v.noiseNodes == 1u && v.uniqueMaterials == 2u,
              "authored graph validation counts");
        check(!v.complete, "minimal graph not marked multi-scale/realism complete");
        const uint64_t h0 = proceduralSdfGraphHash(graph);
        graph.nodes[0].paramsA[0] = 0.41f;
        check(proceduralSdfGraphHash(graph) != h0, "graph hash changes on edit");
        check(moveProceduralSdfGraphNode(graph, 1u, 1u),
              "valid node move keeps acyclic earlier inputs");
        check(moveProceduralSdfGraphNode(graph, 1u, 1u) &&
                  graph.nodes[3].op == ProceduralSdfNodeOp::CsgMaterialUnion &&
                  graph.nodes[3].inputA == 0u && graph.nodes[3].inputB == 2u,
              "node move remaps input references");
        graph.nodes[3].inputA = 9u;
        check(!validateProceduralSdfGraph(graph, &v) && !v.errors.empty(),
              "forward/out-of-range graph input rejected");
        graph.nodes[3].inputA = 0u;
        graph.nodes[2].material = 99u;
        check(!validateProceduralSdfGraph(graph, &v),
              "out-of-range node material rejected");
        graph.nodes[2].material = 1u;
        graph.outputNode = 1u;  // noise node output still valid structurally
        check(validateProceduralSdfGraph(graph, &v), "valid graph after repairs");
        // Reusable GPU graph packing.
        ProceduralSdfGraphGpu gp;
        packProceduralSdfGraphGpu(graph, 7u, gp);
        check(gp.header.x == graph.nodes.size() && gp.header.y == 7u &&
                  gp.header.w == graph.outputNode &&
                  gp.nodes[0].code.x == static_cast<uint32_t>(ProceduralSdfNodeOp::RoundBox) &&
                  gp.nodes[3].code.z == 0u && gp.nodes[3].code.w == 2u,
              "graph GPU pack mirrors nodes, inputs and output");
        // Preset round-trips edited graph + material + flags.
        ProceduralTextureLabState gs;
        gs.entries[0].graph.nodes[0].paramsA[0] = 0.37f;
        gs.entries[0].graph.materials[0].roughness = 0.41f;
        gs.entries[0].graphEdited = true;
        gs.entries[0].graphEnabled = false;
        auto packedGraph = packProceduralLabGpuTable(gs);
        check(packedGraph.entryGraphs[0].header.x == 0u,
              "disabled entry graph packs empty graph record");
        check(packedGraph.definitionGraphs[0].header.x > 0u &&
                  packedGraph.definitionGraphs[112].header.x > 0u,
              "all 113 definition graphs packed into lab table");
        LabPreset gpPreset;
        gpPreset.name = "Graph Roundtrip";
        gpPreset.state = gs;
        std::vector<uint8_t> bytes;
        std::string error;
        check(serializeLabPreset(gpPreset, bytes, &error),
              "graph preset serializes: " + error);
        LabPreset restored;
        check(deserializeLabPreset(bytes.data(), bytes.size(), restored, &error),
              "graph preset deserializes: " + error);
        check(restored.state.entries[0].graphEdited &&
                  !restored.state.entries[0].graphEnabled &&
                  close(restored.state.entries[0].graph.nodes[0].paramsA[0], 0.37f) &&
                  close(restored.state.entries[0].graph.materials[0].roughness, 0.41f),
              "edited graph fields round-trip through preset v3");
        gs.entries[0].graphEnabled = true;
        const auto packedOn = packProceduralLabGpuTable(gs);
        const auto packedAgain = packProceduralLabGpuTable(gs);
        check(std::memcmp(&packedOn, &packedAgain, sizeof(packedOn)) == 0,
              "graph table packing deterministic");
        // Invalid custom graph falls back to catalogue definition on GPU pack.
        gs.entries[0].graph.nodes[0].material = 200u;
        const auto packedFallback = packProceduralLabGpuTable(gs);
        check(packedFallback.entryGraphs[0].header.x > 0u,
              "invalid custom graph safely falls back to definition graph");
    }

    // Shapes/mapping/preview enums expose names.
    for (uint32_t i = 0; i < kLabShapeCount; ++i)
        check(std::string(labShapeName(static_cast<LabShape>(i))) != "Unknown",
              "lab shape name present");
    for (uint32_t i = 0; i < kLabMappingSpaceCount; ++i)
        check(std::string(labMappingSpaceName(static_cast<LabMappingSpace>(i))) != "Unknown",
              "mapping space name present");
    for (uint32_t i = 0; i < kLabNoiseAlgorithmCount; ++i)
        check(std::string(labNoiseAlgorithmName(static_cast<LabNoiseAlgorithm>(i))) != "Unknown",
              "noise algorithm name present");
    for (uint32_t i = 0; i < kLabDistributionStyleCount; ++i)
        check(std::string(labDistributionStyleName(static_cast<LabDistributionStyle>(i))) != "Unknown",
              "distribution style name present");
    for (uint32_t i = 0; i < kLabPreviewModeCount; ++i)
        check(std::string(labPreviewModeName(static_cast<LabPreviewMode>(i))) != "Unknown",
              "preview mode name present");

    std::printf("procedural_texture_lab_test: %d checks, %d failures\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
