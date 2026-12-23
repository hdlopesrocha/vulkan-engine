#include "src/app/controllers/ProceduralBiomeTextRuntime.hpp"

#include <algorithm>
#include <cmath>

#include "src/geometry/procedural/ProceduralSdfGraph.hpp"
#include "src/geometry/procedural/ProceduralSdfNodeOp.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/geometry/procedural/ProceduralTextureStudioCatalog.hpp"
#include "src/world/scenes/ProceduralBiomeTextLayout.hpp"

namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr float kShotSeconds = 4.0f;

void initEntry(LabCompositionEntry& entry, uint32_t base, uint32_t instanceId) {
    entry = LabCompositionEntry{};
    entry.instanceId = instanceId;
    entry.baseMaterial = base;
    entry.enabled = true;
    entry.amount = 1.0f;
    // Object mapping maps the 42 m word into +/-128 base units (x6.1) and the
    // scene's real-world triplanar painter supplies uvScale 1.0, so
    // mappingScale 0.14 gives 0.256 q units per world metre at scale 0.30
    // (the previous painterScale 0.01 used mappingScale 14): 20-70 cm natural
    // graph features that stay legible at 720p without aliasing.
    entry.scale = biome_text_layout::kLabEntryScale;
    entry.blendIntensity = 0.74f;
    entry.blendSoftness = 0.02f;
    entry.randomVariation = 0.38f;
    entry.regionIntensity = 1.0f;
    entry.regionSoftness = 0.02f;
    resetProceduralTextureSettings(base, entry.settings);
    copyProceduralTextureStudioGraph(base, entry.graph);
    entry.graphEdited = false;
    entry.graphEnabled = true;
    // Authored per-biome palette (linear RGB) with enough hue/value contrast
    // between neighbouring biomes that each band reads clearly across the
    // word while still interpolating organically. Values are applied to both
    // the packed legacy profile and the live entry graph materials below.
    ProceduralTextureSettings& s = entry.settings;
    switch (base) {
        case 8u:  // Desert Sand — warm golden dunes
            s.primaryColor = glm::vec3(0.40f, 0.25f, 0.075f);
            s.secondaryColor = glm::vec3(0.66f, 0.44f, 0.16f);
            s.jointColor = glm::vec3(0.11f, 0.05f, 0.012f);
            s.accentColor = glm::vec3(0.84f, 0.64f, 0.32f);
            s.roughness = 0.86f;
            break;
        case 3u:  // Grassland — deep meadow greens
            s.primaryColor = glm::vec3(0.035f, 0.13f, 0.012f);
            s.secondaryColor = glm::vec3(0.11f, 0.29f, 0.035f);
            s.jointColor = glm::vec3(0.008f, 0.028f, 0.004f);
            s.accentColor = glm::vec3(0.26f, 0.44f, 0.07f);
            s.roughness = 0.88f;
            break;
        case 67u:  // Forest Floor — dark moss and leaf litter
            s.primaryColor = glm::vec3(0.045f, 0.075f, 0.018f);
            s.secondaryColor = glm::vec3(0.15f, 0.20f, 0.045f);
            s.jointColor = glm::vec3(0.012f, 0.014f, 0.006f);
            s.accentColor = glm::vec3(0.38f, 0.40f, 0.16f);
            s.roughness = 0.90f;
            break;
        case 70u:  // Wetland — wet dark peat and marsh green
            s.primaryColor = glm::vec3(0.085f, 0.045f, 0.018f);
            s.secondaryColor = glm::vec3(0.19f, 0.11f, 0.042f);
            s.jointColor = glm::vec3(0.016f, 0.010f, 0.005f);
            s.accentColor = glm::vec3(0.07f, 0.20f, 0.05f);
            s.roughness = 0.28f;
            s.wetness = 0.95f;
            break;
        case 74u:  // Mossy Highlands — lichen-grey rock over vivid moss
            s.primaryColor = glm::vec3(0.12f, 0.145f, 0.13f);
            s.secondaryColor = glm::vec3(0.28f, 0.31f, 0.27f);
            s.jointColor = glm::vec3(0.025f, 0.032f, 0.02f);
            s.accentColor = glm::vec3(0.055f, 0.25f, 0.028f);
            s.roughness = 0.88f;
            break;
        case 15u:  // Canyon Rock — saturated red/orange strata
            s.primaryColor = glm::vec3(0.30f, 0.070f, 0.018f);
            s.secondaryColor = glm::vec3(0.58f, 0.19f, 0.045f);
            s.jointColor = glm::vec3(0.085f, 0.025f, 0.008f);
            s.accentColor = glm::vec3(0.76f, 0.38f, 0.10f);
            s.roughness = 0.88f;
            break;
        case 25u:  // Alpine Rock — cool blue-slate granite
            s.primaryColor = glm::vec3(0.075f, 0.10f, 0.16f);
            s.secondaryColor = glm::vec3(0.25f, 0.32f, 0.43f);
            s.jointColor = glm::vec3(0.020f, 0.026f, 0.042f);
            s.accentColor = glm::vec3(0.56f, 0.66f, 0.80f);
            s.roughness = 0.80f;
            break;
        case 9u:  // Snow Tundra — bright snow with blue glacial shadows
            s.primaryColor = glm::vec3(0.50f, 0.61f, 0.78f);
            s.secondaryColor = glm::vec3(0.86f, 0.92f, 0.99f);
            s.jointColor = glm::vec3(0.14f, 0.24f, 0.46f);
            s.accentColor = glm::vec3(0.60f, 0.78f, 0.96f);
            s.roughness = 0.50f;
            s.wetness = 0.08f;
            break;
        default:
            break;
    }
    // Keep the accent-driven realism layers from washing the authored palette
    // toward a uniform pastel coat; the base/edge/moss masks still modulate
    // local tone so the natural patterns stay readable.
    for (ProceduralSdfGraphNode& node : entry.graph.nodes) {
        if (node.op == ProceduralSdfNodeOp::MaterialTint)
            node.paramsA[0] *= 0.35f;
        else if (node.op == ProceduralSdfNodeOp::RealismEdgeWear)
            node.paramsA[0] *= 0.55f;
    }
    s.sdfEnabled = true;
    // Shading-only live procedural materials: true 3D relief would force the
    // per-step graph geometry trace (~7 s/frame at 640x360); the octree shade
    // path instead perturbs the surface normal from the graph height field so
    // grass blades, strata, moss clumps and snow crusts still read as textured
    // relief while keeping the flat trace fast.
    s.sdfRelief = 0.0f;
    s.relief = 0.0f;
    s.bumpAmplitude = 0.0f;
    // Keep the styled node-material slots in sync with the custom palette
    // (LabGpuPack overwrites slots 0..3 from settings; slot 5 is the graph's
    // MaterialTint accent slot baked at catalogue copy time).
    if (entry.graph.materials.size() > 5) {
        auto& accentMat = entry.graph.materials[5];
        accentMat.albedo = glm::vec4(s.accentColor.x, s.accentColor.y, s.accentColor.z, s.roughness);
        accentMat.roughness = s.roughness;
        accentMat.aoStrength = s.aoStrength;
    }
}

}  // namespace

ProceduralBiomeTextRuntime::ProceduralBiomeTextRuntime() = default;

const ProceduralBiomeTextRuntime::Biome&
ProceduralBiomeTextRuntime::biomeBaseMaterials() {
    // Natural catalogue indices (src/geometry/procedural/ProceduralTextureCatalog.cpp):
    //  8 Sand_007 (desert dunes), 3 Grass_001 (grassland),
    // 67 Forest_Floor_004 (forest floor), 70 Mud_001 (wetland),
    // 74 Rock_Moss_001 (mossy highlands), 15 Canyon_Rock_001 (badlands),
    // 25 Rough_rock_001 (alpine granite), 9 Snow_001 (tundra snow).
    static const Biome kBases{8u, 3u, 67u, 70u, 74u, 15u, 25u, 9u};
    return kBases;
}

const char* ProceduralBiomeTextRuntime::biomeName(uint32_t index) {
    static const char* kNames[8] = {
        "Desert Sand", "Grassland", "Forest Floor", "Wetland",
        "Mossy Highlands", "Canyon Rock", "Alpine Rock", "Snow Tundra"};
    return index < 8u ? kNames[index] : "Unknown";
}

bool ProceduralBiomeTextRuntime::hasExpectedLayout(
    const ProceduralTextureLabState& state) {
    const Biome& bases = biomeBaseMaterials();
    if (state.entries.size() != bases.size()) return false;
    for (size_t i = 0; i < bases.size(); ++i) {
        if (state.entries[i].baseMaterial != bases[i]) return false;
    }
    return true;
}

void ProceduralBiomeTextRuntime::initialize(ProceduralTextureLabState& state) const {
    using namespace biome_text_layout;
    state = ProceduralTextureLabState{};
    state.entries.clear();
    state.nextInstanceId = 1u;

    state.distribution = LabDistributionSettings{};
    state.distribution.style = LabDistributionStyle::Organic;
    state.distribution.noiseAlgorithm = LabNoiseAlgorithm::PerlinFbm;
    state.distribution.noiseScale = 0.0012f;
    state.distribution.frequency = 3.0f;
    state.distribution.octaves = 4;
    state.distribution.persistence = 0.50f;
    state.distribution.domainWarp = 0.05f;
    state.distribution.cellJitter = 0.75f;
    state.distribution.contrast = 1.35f;
    state.distribution.transitionSoftness = 0.02f;
    state.distribution.seed = 20261221u;
    state.distribution.backgroundCoverage = 0.0f;
    state.distribution.backgroundColor = glm::vec3(0.15f, 0.14f, 0.13f);
    state.distribution.backgroundRoughness = 0.86f;
    state.distribution.backgroundMetallic = 0.0f;
    state.distribution.maxActiveMaterials = biome_text_layout::kBiomeCount;
    state.distribution.flowTimeSeconds = 0.0f;

    state.viewer = LabViewerSettings{};
    state.viewer.shape = LabShape::Plane;
    state.viewer.objectScale = kLabObjectScale;
    state.viewer.objectRotationDeg = kLabObjectRotationDeg;
    state.viewer.mappingScale = kLabMappingScale;
    state.viewer.mappingSpace = LabMappingSpace::Object;

    const Biome& bases = biomeBaseMaterials();
    state.entries.reserve(bases.size());
    for (uint32_t i = 0; i < bases.size(); ++i) {
        LabCompositionEntry entry;
        initEntry(entry, bases[i], i + 1u);
        state.entries.push_back(entry);
    }
    state.selectedEntry = 0u;
    state.previewMode = LabPreviewMode::Final;

    // Seed the starting regions/flow; apply() advances them.
    apply(0.0f, state);
}

ProceduralBiomeTextRuntime::Band ProceduralBiomeTextRuntime::bandAt(
    uint32_t index, float timeSeconds) const {
    const uint32_t count = biome_text_layout::kBiomeCount;
    const float i = static_cast<float>(std::min(index, count - 1u));
    const float phase = kTwoPi * std::max(timeSeconds, 0.0f) / kShotSeconds;
    const float center = (i + 0.5f) / static_cast<float>(count);
    // Each biome band drifts and breathes on a 4 s loop. Smooth neighbouring
    // phases keep a continuous organic cover from the first letter to the
    // last while adjacent biomes overlap and re-weave.
    const float drift =
        0.015f * std::sin(phase + i * 0.62f + 0.35f) +
        0.004f * std::sin(2.0f * phase - i * 0.47f + 0.8f);
    const float halfWidth =
        0.070f + 0.002f * std::sin(phase + i * 0.95f + 1.7f) +
        0.0015f * std::sin(2.0f * phase + i * 0.71f + 0.2f);
    Band band;
    band.start = std::clamp(center + drift - halfWidth, 0.0f, 0.99f);
    band.end = std::clamp(center + drift + halfWidth, 0.01f, 1.0f);
    if (index == 0u) band.start = 0.0f;
    if (index + 1u == count) band.end = 1.0f;
    if (band.end < band.start + 0.02f) band.end = std::min(1.0f, band.start + 0.02f);
    band.intensity = std::clamp(
        0.96f + 0.04f * std::sin(2.0f * phase + i * 1.13f + 0.6f), 0.0f, 1.0f);
    band.amount = std::clamp(
        0.95f + 0.15f * std::sin(phase + i * 0.83f + 1.1f), 0.3f, 1.4f);
    return band;
}

void ProceduralBiomeTextRuntime::apply(float timeSeconds,
                                       ProceduralTextureLabState& state) const {
    if (!hasExpectedLayout(state)) initialize(state);
    const float t = std::max(0.0f, timeSeconds);
    state.distribution.maxActiveMaterials = biome_text_layout::kBiomeCount;
    state.distribution.flowTimeSeconds = t * biome_text_layout::kLabFlowTimeScale;
    state.viewer.mappingSpace = LabMappingSpace::Object;
    state.viewer.objectRotationDeg = biome_text_layout::kLabObjectRotationDeg;
    state.viewer.objectScale = biome_text_layout::kLabObjectScale;
    state.viewer.mappingScale = biome_text_layout::kLabMappingScale;
    for (uint32_t i = 0; i < state.entries.size(); ++i) {
        LabCompositionEntry& entry = state.entries[i];
        const Band band = bandAt(i, t);
        entry.enabled = true;
        entry.region = glm::vec2(band.start, band.end);
        entry.regionIntensity = band.intensity;
        entry.regionSoftness = 0.02f;
        entry.amount = band.amount;
        entry.settings.sdfEnabled = true;
        entry.graphEnabled = true;
    }
    state.touch();
}
