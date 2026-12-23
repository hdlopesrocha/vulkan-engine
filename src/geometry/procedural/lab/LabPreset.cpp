#include "src/geometry/procedural/lab/LabPreset.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <random>

#include "src/geometry/procedural/ProceduralCoordinateSpace.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/geometry/procedural/lab/LabCompositionMath.hpp"

namespace {

constexpr char kLabPresetMagic[8] = {'P', 'T', 'L', 'A', 'B', 'P', '0', '1'};

template <typename T>
void writePod(std::vector<uint8_t>& out, const T& value) {
    const size_t offset = out.size();
    out.resize(offset + sizeof(T));
    std::memcpy(out.data() + offset, &value, sizeof(T));
}

template <typename T>
bool readPod(const uint8_t* data, size_t size, size_t& offset, T& value) {
    if (offset + sizeof(T) > size) return false;
    std::memcpy(&value, data + offset, sizeof(T));
    offset += sizeof(T);
    return true;
}

void writeVec3(std::vector<uint8_t>& out, const glm::vec3& v) {
    writePod(out, v.x);
    writePod(out, v.y);
    writePod(out, v.z);
}

bool readVec3(const uint8_t* data, size_t size, size_t& offset, glm::vec3& v) {
    return readPod(data, size, offset, v.x) &&
           readPod(data, size, offset, v.y) &&
           readPod(data, size, offset, v.z);
}

void writeSettings(std::vector<uint8_t>& out, const ProceduralTextureSettings& s) {
    writePod(out, s.subtype);
    writePod(out, s.seed);
    writeVec3(out, s.primaryColor);
    writeVec3(out, s.secondaryColor);
    writeVec3(out, s.jointColor);
    writeVec3(out, s.accentColor);
    writePod(out, s.colorVariation);
    writePod(out, s.secondaryMix);
    writePod(out, s.jointTint);
    writePod(out, s.accentAmount);
    writePod(out, s.patternScale);
    writePod(out, s.patternAspect);
    writePod(out, s.jointWidth);
    writePod(out, s.jointDepth);
    writePod(out, s.detailScale);
    writePod(out, s.warp);
    writePod(out, s.erosion);
    writePod(out, s.bumpAmplitude);
    writePod(out, s.grainScale);
    writePod(out, s.porosity);
    writePod(out, s.crackAmount);
    writePod(out, s.mossAmount);
    writePod(out, s.strataScale);
    writePod(out, s.bevel);
    writePod(out, s.edgeWear);
    writePod(out, s.relief);
    writePod(out, s.roughness);
    writePod(out, s.shininess);
    writePod(out, s.metallic);
    writePod(out, s.wetness);
    writePod(out, s.aoStrength);
    writePod(out, s.microDetail);
    writePod(out, s.roughnessVariation);
    writePod(out, s.glaze);
    writePod(out, s.macroScale);
    writePod(out, s.fiberScale);
    writePod(out, s.cellJitter);
    writePod(out, s.hueJitter);
    writePod(out, s.primaryFraction);
    writePod(out, s.secondaryFraction);
    writePod(out, s.jointFraction);
    writePod(out, s.accentFraction);
    writePod(out, s.organicBlend);
    writePod(out, s.sdfRelief);
    writePod(out, static_cast<uint8_t>(s.sdfEnabled ? 1u : 0u));
    writePod(out, static_cast<uint32_t>(s.technique));
    // v4: continuous 3D coordinate + true SDF displacement controls.
    writePod(out, static_cast<uint32_t>(s.coordinateSpace));
    writePod(out, s.coordinateFrequency);
    writeVec3(out, s.coordinateOrigin);
    writePod(out, s.coordinateYawDeg);
    writePod(out, s.displacementPositive);
    writePod(out, s.displacementNegative);
    writePod(out, s.displacementStrength);
    writePod(out, s.displacementDetailScale);
    writePod(out, s.displacementNoiseIntensity);
    writePod(out, s.displacementScales);
    writePod(out, s.displacementInfluence);
}

bool readSettings(const uint8_t* data, size_t size, size_t& offset,
                  ProceduralTextureSettings& s, uint32_t version) {
    uint8_t enabled = 0;
    uint32_t technique = 0;
    bool ok = readPod(data, size, offset, s.subtype) &&
              readPod(data, size, offset, s.seed) &&
              readVec3(data, size, offset, s.primaryColor) &&
              readVec3(data, size, offset, s.secondaryColor) &&
              readVec3(data, size, offset, s.jointColor) &&
              readVec3(data, size, offset, s.accentColor) &&
              readPod(data, size, offset, s.colorVariation) &&
              readPod(data, size, offset, s.secondaryMix) &&
              readPod(data, size, offset, s.jointTint) &&
              readPod(data, size, offset, s.accentAmount) &&
              readPod(data, size, offset, s.patternScale) &&
              readPod(data, size, offset, s.patternAspect) &&
              readPod(data, size, offset, s.jointWidth) &&
              readPod(data, size, offset, s.jointDepth) &&
              readPod(data, size, offset, s.detailScale) &&
              readPod(data, size, offset, s.warp) &&
              readPod(data, size, offset, s.erosion) &&
              readPod(data, size, offset, s.bumpAmplitude) &&
              readPod(data, size, offset, s.grainScale) &&
              readPod(data, size, offset, s.porosity) &&
              readPod(data, size, offset, s.crackAmount) &&
              readPod(data, size, offset, s.mossAmount) &&
              readPod(data, size, offset, s.strataScale) &&
              readPod(data, size, offset, s.bevel) &&
              readPod(data, size, offset, s.edgeWear) &&
              readPod(data, size, offset, s.relief) &&
              readPod(data, size, offset, s.roughness) &&
              readPod(data, size, offset, s.shininess) &&
              readPod(data, size, offset, s.metallic) &&
              readPod(data, size, offset, s.wetness) &&
              readPod(data, size, offset, s.aoStrength) &&
              readPod(data, size, offset, s.microDetail) &&
              readPod(data, size, offset, s.roughnessVariation) &&
              readPod(data, size, offset, s.glaze) &&
              readPod(data, size, offset, s.macroScale) &&
              readPod(data, size, offset, s.fiberScale) &&
              readPod(data, size, offset, s.cellJitter) &&
              readPod(data, size, offset, s.hueJitter) &&
              readPod(data, size, offset, s.primaryFraction) &&
              readPod(data, size, offset, s.secondaryFraction) &&
              readPod(data, size, offset, s.jointFraction) &&
              readPod(data, size, offset, s.accentFraction) &&
              readPod(data, size, offset, s.organicBlend) &&
              readPod(data, size, offset, s.sdfRelief) &&
              readPod(data, size, offset, enabled) &&
              readPod(data, size, offset, technique);
    if (!ok) return false;
    if (technique >= kProceduralCompositionTechniqueCount) return false;
    s.sdfEnabled = enabled != 0u;
    s.technique = static_cast<ProceduralCompositionTechnique>(technique);
    if (version >= 4u) {
        uint32_t coordinateSpace = 0;
        if (!readPod(data, size, offset, coordinateSpace) ||
            !readPod(data, size, offset, s.coordinateFrequency) ||
            !readVec3(data, size, offset, s.coordinateOrigin) ||
            !readPod(data, size, offset, s.coordinateYawDeg) ||
            !readPod(data, size, offset, s.displacementPositive) ||
            !readPod(data, size, offset, s.displacementNegative) ||
            !readPod(data, size, offset, s.displacementStrength) ||
            !readPod(data, size, offset, s.displacementDetailScale) ||
            !readPod(data, size, offset, s.displacementNoiseIntensity) ||
            !readPod(data, size, offset, s.displacementScales) ||
            !readPod(data, size, offset, s.displacementInfluence))
            return false;
        if (coordinateSpace >= kProceduralCoordinateSpaceCount)
            return false;
        s.coordinateSpace =
            static_cast<ProceduralCoordinateSpace>(coordinateSpace);
        s.coordinateFrequency = std::clamp(s.coordinateFrequency, 0.05f, 32.0f);
        s.displacementPositive = std::clamp(s.displacementPositive, 0.0f, 2.0f);
        s.displacementNegative = std::clamp(s.displacementNegative, 0.0f, 2.0f);
        s.displacementStrength = std::clamp(s.displacementStrength, 0.0f, 1.5f);
        s.displacementDetailScale =
            std::clamp(s.displacementDetailScale, 0.25f, 3.36f);
        s.displacementNoiseIntensity =
            std::clamp(s.displacementNoiseIntensity, 0.0f, 1.0f);
        s.displacementScales = std::clamp(s.displacementScales, 1u, 4u);
        s.displacementInfluence = std::clamp(s.displacementInfluence, 0.0f, 1.0f);
    }
    return true;
}

void writeGraph(std::vector<uint8_t>& out, const ProceduralSdfGraph& g) {
    writePod(out, g.version);
    writePod(out, g.flags);
    writePod(out, g.outputNode);
    writePod(out, g.macroScale);
    writePod(out, g.mediumScale);
    writePod(out, g.microScale);
    for (const ProceduralSdfGraphMaterial& m : g.materials) {
        writeVec3(out, m.albedo);
        writePod(out, m.roughness);
        writePod(out, m.metallic);
        writePod(out, m.wetness);
        writePod(out, m.reliefScale);
        writePod(out, m.aoStrength);
        writePod(out, m.role);
    }
    const uint32_t count = static_cast<uint32_t>(
        std::min<size_t>(g.nodes.size(), kProceduralSdfGraphMaxNodes));
    writePod(out, count);
    for (uint32_t i = 0; i < count; ++i) {
        const ProceduralSdfGraphNode& n = g.nodes[i];
        writePod(out, static_cast<uint32_t>(n.op));
        writePod(out, n.inputA);
        writePod(out, n.inputB);
        writePod(out, n.material);
        writePod(out, n.scaleLevel);
        writePod(out, n.seed);
        writePod(out, static_cast<uint8_t>(n.enabled ? 1u : 0u));
        for (int k = 0; k < 4; ++k) writePod(out, n.paramsA[k]);
        for (int k = 0; k < 4; ++k) writePod(out, n.paramsB[k]);
    }
}

bool readGraph(const uint8_t* data, size_t size, size_t& offset,
               ProceduralSdfGraph& g) {
    uint32_t count = 0u;
    if (!readPod(data, size, offset, g.version) ||
        !readPod(data, size, offset, g.flags) ||
        !readPod(data, size, offset, g.outputNode) ||
        !readPod(data, size, offset, g.macroScale) ||
        !readPod(data, size, offset, g.mediumScale) ||
        !readPod(data, size, offset, g.microScale))
        return false;
    for (ProceduralSdfGraphMaterial& m : g.materials) {
        if (!readVec3(data, size, offset, m.albedo) ||
            !readPod(data, size, offset, m.roughness) ||
            !readPod(data, size, offset, m.metallic) ||
            !readPod(data, size, offset, m.wetness) ||
            !readPod(data, size, offset, m.reliefScale) ||
            !readPod(data, size, offset, m.aoStrength) ||
            !readPod(data, size, offset, m.role))
            return false;
    }
    if (!readPod(data, size, offset, count) ||
        count > kProceduralSdfGraphMaxNodes)
        return false;
    g.nodes.clear();
    g.nodes.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        ProceduralSdfGraphNode n;
        uint32_t op = 0u;
        uint8_t enabled = 0u;
        if (!readPod(data, size, offset, op) ||
            !readPod(data, size, offset, n.inputA) ||
            !readPod(data, size, offset, n.inputB) ||
            !readPod(data, size, offset, n.material) ||
            !readPod(data, size, offset, n.scaleLevel) ||
            !readPod(data, size, offset, n.seed) ||
            !readPod(data, size, offset, enabled))
            return false;
        if (op >= kProceduralSdfNodeOpCount) return false;
        n.op = static_cast<ProceduralSdfNodeOp>(op);
        n.enabled = enabled != 0u;
        for (int k = 0; k < 4; ++k)
            if (!readPod(data, size, offset, n.paramsA[k])) return false;
        for (int k = 0; k < 4; ++k)
            if (!readPod(data, size, offset, n.paramsB[k])) return false;
        g.nodes.push_back(n);
    }
    return true;
}

void writeLight(std::vector<uint8_t>& out, const LabStudioLight& l) {
    writePod(out, static_cast<uint8_t>(l.enabled ? 1u : 0u));
    writePod(out, static_cast<uint8_t>(l.point ? 1u : 0u));
    writePod(out, l.intensity);
    writeVec3(out, l.color);
    writePod(out, l.azimuthDeg);
    writePod(out, l.elevationDeg);
    writeVec3(out, l.position);
    writePod(out, l.range);
    writeVec3(out, l.attenuation);
}

bool readLight(const uint8_t* data, size_t size, size_t& offset, LabStudioLight& l) {
    uint8_t enabled = 0, point = 0;
    bool ok = readPod(data, size, offset, enabled) &&
              readPod(data, size, offset, point) &&
              readPod(data, size, offset, l.intensity) &&
              readVec3(data, size, offset, l.color) &&
              readPod(data, size, offset, l.azimuthDeg) &&
              readPod(data, size, offset, l.elevationDeg) &&
              readVec3(data, size, offset, l.position) &&
              readPod(data, size, offset, l.range) &&
              readVec3(data, size, offset, l.attenuation);
    if (!ok) return false;
    l.enabled = enabled != 0u;
    l.point = point != 0u;
    return true;
}

LabPreset makeBuiltIn(const char* name, std::initializer_list<uint32_t> bases,
                      LabDistributionStyle style, LabNoiseAlgorithm noise) {
    LabPreset p;
    p.name = name;
    p.builtIn = true;
    p.state.entries.clear();
    p.state.distribution.style = style;
    p.state.distribution.noiseAlgorithm = noise;
    p.state.distribution.seed = 2000u + static_cast<uint32_t>(bases.size()) * 131u +
                               static_cast<uint32_t>(style) * 37u;
    const float share = 1.0f / static_cast<float>(std::max<size_t>(1, bases.size()));
    uint32_t i = 0;
    for (uint32_t base : bases) {
        LabCompositionEntry e;
        e.baseMaterial = std::min(base, kProceduralTextureBaseCount - 1u);
        e.amount = share;
        e.blendIntensity = 0.55f + 0.07f * static_cast<float>(i);
        e.blendSoftness = 0.35f + 0.08f * static_cast<float>(i % 3);
        e.randomVariation = 0.25f + 0.05f * static_cast<float>(i);
        resetProceduralTextureSettings(e.baseMaterial, e.settings);
        e.settings.seed = 1337u + base * 7919u +
                             static_cast<uint32_t>(style) * 101u;
        e.instanceId = p.state.nextInstanceId++;
        p.state.entries.push_back(e);
        ++i;
    }
    p.state.selectedEntry = 0u;
    return p;
}

}  // namespace

const std::vector<LabPreset>& builtInLabPresets() {
    static const std::vector<LabPreset> presets = [] {
        std::vector<LabPreset> out;
        out.push_back(makeBuiltIn("Rock + Moss", {7u, 74u},
                                  LabDistributionStyle::Organic,
                                  LabNoiseAlgorithm::PerlinFbm));
        out.push_back(makeBuiltIn("Sand + Gravel", {8u, 49u},
                                  LabDistributionStyle::Smooth,
                                  LabNoiseAlgorithm::Wave));
        out.push_back(makeBuiltIn("Soil + Grass", {66u, 3u},
                                  LabDistributionStyle::Organic,
                                  LabNoiseAlgorithm::Voronoi));
        out.push_back(makeBuiltIn("Rock + Sand + Soil", {7u, 8u, 66u},
                                  LabDistributionStyle::NoiseDriven,
                                  LabNoiseAlgorithm::PerlinFbm));
        out.push_back(makeBuiltIn("Wood + Moss", {32u, 74u},
                                  LabDistributionStyle::Sharp,
                                  LabNoiseAlgorithm::Voronoi));
        out.push_back(makeBuiltIn("Metal + Rust", {5u, 7u},
                                  LabDistributionStyle::NoiseDriven,
                                  LabNoiseAlgorithm::Wave));
        // Give the rust half explicit iron-oxide tones while keeping every
        // value editable through the normal material editor.
        if (out[5].state.entries.size() > 1u) {
            ProceduralTextureSettings& rust = out[5].state.entries[1].settings;
            rust.primaryColor = glm::vec3(0.38f, 0.13f, 0.045f);
            rust.secondaryColor = glm::vec3(0.58f, 0.25f, 0.08f);
            rust.jointColor = glm::vec3(0.08f, 0.045f, 0.03f);
            rust.accentColor = glm::vec3(0.20f, 0.42f, 0.22f);
            rust.metallic = 0.35f;
            rust.roughness = 0.78f;
        }
        out.push_back(makeBuiltIn("Brick + Mortar", {57u, 12u},
                                  LabDistributionStyle::Sharp,
                                  LabNoiseAlgorithm::PerlinFbm));
        out[6].state.distribution.backgroundCoverage = 0.04f;
        out[6].state.distribution.backgroundColor = glm::vec3(0.20f, 0.19f, 0.17f);
        out.push_back(makeBuiltIn("Snow + Rock", {9u, 7u},
                                  LabDistributionStyle::Organic,
                                  LabNoiseAlgorithm::Wave));
        out[7].state.distribution.noiseScale = 0.016f;
        out[7].state.viewer.shape = LabShape::RoundedCube;
        for (LabPreset& p : out) sanitizeLabState(p.state);
        return out;
    }();
    return presets;
}

const LabPreset* findBuiltInLabPreset(const std::string& name) {
    for (const LabPreset& p : builtInLabPresets()) {
        if (p.name == name) return &p;
    }
    return nullptr;
}

bool serializeLabPreset(const LabPreset& preset, std::vector<uint8_t>& out,
                        std::string* error) {
    out.clear();
    out.insert(out.end(), kLabPresetMagic, kLabPresetMagic + sizeof(kLabPresetMagic));
    writePod(out, kLabPresetVersion);
    const uint32_t nameSize = static_cast<uint32_t>(std::min<size_t>(preset.name.size(), 255u));
    writePod(out, nameSize);
    out.insert(out.end(), preset.name.begin(), preset.name.begin() + nameSize);

    const ProceduralTextureLabState& s = preset.state;
    writePod(out, static_cast<uint32_t>(s.viewer.shape));
    writePod(out, s.viewer.objectScale);
    writeVec3(out, s.viewer.objectRotationDeg);
    writePod(out, s.viewer.mappingScale);
    writePod(out, static_cast<uint32_t>(s.viewer.mappingSpace));
    writePod(out, static_cast<uint32_t>(s.previewMode));

    const LabDistributionSettings& d = s.distribution;
    writePod(out, static_cast<uint32_t>(d.noiseAlgorithm));
    writePod(out, static_cast<uint32_t>(d.style));
    writePod(out, d.noiseScale);
    writePod(out, d.frequency);
    writePod(out, static_cast<int32_t>(d.octaves));
    writePod(out, d.persistence);
    writePod(out, d.domainWarp);
    writePod(out, d.cellJitter);
    writePod(out, d.contrast);
    writePod(out, d.transitionSoftness);
    writePod(out, d.seed);
    writePod(out, d.backgroundCoverage);
    writeVec3(out, d.backgroundColor);
    writePod(out, d.backgroundRoughness);
    writePod(out, d.backgroundMetallic);
    writePod(out, d.maxActiveMaterials);

    writePod(out, static_cast<uint32_t>(s.entries.size()));
    for (const LabCompositionEntry& e : s.entries) {
        writePod(out, e.instanceId);
        writePod(out, e.baseMaterial);
        writePod(out, static_cast<uint8_t>(e.enabled ? 1u : 0u));
        writePod(out, e.amount);
        writePod(out, e.scale);
        writePod(out, e.blendIntensity);
        writePod(out, e.blendSoftness);
        writePod(out, e.randomVariation);
        writePod(out, e.region.x);
        writePod(out, e.region.y);
        writePod(out, e.regionIntensity);
        writePod(out, e.regionSoftness);
        writeSettings(out, e.settings);
        writeGraph(out, e.graph);
        writePod(out, static_cast<uint8_t>(e.graphEdited ? 1u : 0u));
        writePod(out, static_cast<uint8_t>(e.graphEnabled ? 1u : 0u));
    }
    writePod(out, s.selectedEntry);
    writePod(out, s.nextInstanceId);

    writeLight(out, s.studio.key);
    writeLight(out, s.studio.fill);
    writeLight(out, s.studio.rim);
    writePod(out, s.studio.rigRotationDeg);
    writeVec3(out, s.studio.ambientColor);
    writePod(out, s.studio.ambientIntensity);
    writeVec3(out, s.studio.backgroundColor);
    writeVec3(out, s.studio.zenithColor);
    writePod(out, static_cast<uint8_t>(s.studio.shadows ? 1u : 0u));
    (void)error;
    return true;
}

bool deserializeLabPreset(const uint8_t* data, size_t size, LabPreset& out,
                          std::string* error) {
    auto fail = [&](const char* why) {
        if (error) *error = why;
        return false;
    };
    if (!data || size < sizeof(kLabPresetMagic) + sizeof(uint32_t))
        return fail("truncated preset header");
    if (std::memcmp(data, kLabPresetMagic, sizeof(kLabPresetMagic)) != 0)
        return fail("invalid preset magic");
    size_t offset = sizeof(kLabPresetMagic);
    uint32_t version = 0;
    if (!readPod(data, size, offset, version)) return fail("truncated version");
    if (version < 2u || version > kLabPresetVersion)
        return fail("unsupported preset version");

    LabPreset loaded;
    uint32_t nameSize = 0;
    if (!readPod(data, size, offset, nameSize) || nameSize > 255u ||
        offset + nameSize > size)
        return fail("invalid preset name");
    loaded.name.assign(reinterpret_cast<const char*>(data + offset), nameSize);
    offset += nameSize;

    uint32_t shape = 0, mappingSpace = 0, preview = 0;
    if (!readPod(data, size, offset, shape) ||
        !readPod(data, size, offset, loaded.state.viewer.objectScale) ||
        !readVec3(data, size, offset, loaded.state.viewer.objectRotationDeg) ||
        !readPod(data, size, offset, loaded.state.viewer.mappingScale) ||
        !readPod(data, size, offset, mappingSpace) ||
        !readPod(data, size, offset, preview))
        return fail("truncated viewer block");
    if (shape >= kLabShapeCount || mappingSpace >= kLabMappingSpaceCount ||
        preview >= kLabPreviewModeCount)
        return fail("invalid viewer enum");
    loaded.state.viewer.shape = static_cast<LabShape>(shape);
    loaded.state.viewer.mappingSpace = static_cast<LabMappingSpace>(mappingSpace);
    loaded.state.previewMode = static_cast<LabPreviewMode>(preview);

    LabDistributionSettings& d = loaded.state.distribution;
    uint32_t noiseAlg = 0, style = 0;
    int32_t octaves = 0;
    if (!readPod(data, size, offset, noiseAlg) ||
        !readPod(data, size, offset, style) ||
        !readPod(data, size, offset, d.noiseScale) ||
        !readPod(data, size, offset, d.frequency) ||
        !readPod(data, size, offset, octaves) ||
        !readPod(data, size, offset, d.persistence) ||
        !readPod(data, size, offset, d.domainWarp) ||
        !readPod(data, size, offset, d.cellJitter) ||
        !readPod(data, size, offset, d.contrast) ||
        !readPod(data, size, offset, d.transitionSoftness) ||
        !readPod(data, size, offset, d.seed) ||
        !readPod(data, size, offset, d.backgroundCoverage) ||
        !readVec3(data, size, offset, d.backgroundColor) ||
        !readPod(data, size, offset, d.backgroundRoughness) ||
        !readPod(data, size, offset, d.backgroundMetallic) ||
        !readPod(data, size, offset, d.maxActiveMaterials))
        return fail("truncated distribution block");
    if (noiseAlg >= kLabNoiseAlgorithmCount || style >= kLabDistributionStyleCount)
        return fail("invalid distribution enum");
    d.noiseAlgorithm = static_cast<LabNoiseAlgorithm>(noiseAlg);
    d.style = static_cast<LabDistributionStyle>(style);
    d.octaves = octaves;

    uint32_t entryCount = 0;
    if (!readPod(data, size, offset, entryCount) ||
        entryCount > kLabMaxCompositionEntries)
        return fail("invalid entry count");
    loaded.state.entries.clear();
    loaded.state.entries.reserve(entryCount);
    for (uint32_t i = 0; i < entryCount; ++i) {
        LabCompositionEntry e;
        uint8_t enabled = 0;
        uint8_t graphEdited = 0, graphEnabled = 1;
        if (!readPod(data, size, offset, e.instanceId) ||
            !readPod(data, size, offset, e.baseMaterial) ||
            !readPod(data, size, offset, enabled) ||
            !readPod(data, size, offset, e.amount) ||
            !readPod(data, size, offset, e.scale) ||
            !readPod(data, size, offset, e.blendIntensity) ||
            !readPod(data, size, offset, e.blendSoftness) ||
            !readPod(data, size, offset, e.randomVariation))
            return fail("truncated entry block");
        if (version >= 3u &&
            (!readPod(data, size, offset, e.region.x) ||
             !readPod(data, size, offset, e.region.y) ||
             !readPod(data, size, offset, e.regionIntensity) ||
             !readPod(data, size, offset, e.regionSoftness)))
            return fail("truncated biome region block");
        if (!readSettings(data, size, offset, e.settings, version) ||
            !readGraph(data, size, offset, e.graph) ||
            !readPod(data, size, offset, graphEdited) ||
            !readPod(data, size, offset, graphEnabled))
            return fail("truncated entry block");
        if (e.baseMaterial >= kProceduralTextureBaseCount)
            return fail("invalid base material");
        e.enabled = enabled != 0u;
        e.graphEdited = graphEdited != 0u;
        e.graphEnabled = graphEnabled != 0u;
        loaded.state.entries.push_back(e);
    }
    if (!readPod(data, size, offset, loaded.state.selectedEntry) ||
        !readPod(data, size, offset, loaded.state.nextInstanceId) ||
        !readLight(data, size, offset, loaded.state.studio.key) ||
        !readLight(data, size, offset, loaded.state.studio.fill) ||
        !readLight(data, size, offset, loaded.state.studio.rim) ||
        !readPod(data, size, offset, loaded.state.studio.rigRotationDeg) ||
        !readVec3(data, size, offset, loaded.state.studio.ambientColor) ||
        !readPod(data, size, offset, loaded.state.studio.ambientIntensity) ||
        !readVec3(data, size, offset, loaded.state.studio.backgroundColor) ||
        !readVec3(data, size, offset, loaded.state.studio.zenithColor))
        return fail("truncated studio block");
    uint8_t shadows = 0;
    if (!readPod(data, size, offset, shadows)) return fail("truncated studio tail");
    loaded.state.studio.shadows = shadows != 0u;
    if (offset != size) return fail("unexpected trailing preset data");
    sanitizeLabState(loaded.state);
    loaded.state.touch();
    out = std::move(loaded);
    return true;
}

bool saveLabPreset(const LabPreset& preset, const std::string& path,
                   std::string* error) {
    std::vector<uint8_t> bytes;
    if (!serializeLabPreset(preset, bytes, error)) return false;
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        if (error) *error = "cannot open preset file for writing";
        return false;
    }
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    if (!file) {
        if (error) *error = "failed to write preset file";
        return false;
    }
    return true;
}

bool loadLabPreset(LabPreset& out, const std::string& path, std::string* error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        if (error) *error = "cannot open preset file";
        return false;
    }
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                               std::istreambuf_iterator<char>());
    return deserializeLabPreset(bytes.data(), bytes.size(), out, error);
}

void randomizeLabPreset(ProceduralTextureLabState& state, uint32_t seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    LabDistributionSettings& d = state.distribution;
    d.style = static_cast<LabDistributionStyle>(
        static_cast<uint32_t>(rng() % kLabDistributionStyleCount));
    d.noiseAlgorithm = static_cast<LabNoiseAlgorithm>(
        static_cast<uint32_t>(rng() % kLabNoiseAlgorithmCount));
    d.noiseScale = 0.008f + unit(rng) * 0.045f;
    d.frequency = 1.5f + unit(rng) * 5.0f;
    d.octaves = 2 + static_cast<int>(rng() % 4u);
    d.persistence = 0.35f + unit(rng) * 0.4f;
    d.domainWarp = unit(rng) * 1.2f;
    d.cellJitter = 0.25f + unit(rng) * 0.75f;
    d.contrast = 0.8f + unit(rng) * 1.8f;
    d.transitionSoftness = 0.12f + unit(rng) * 0.68f;
    d.seed = rng() % 100000u;
    d.backgroundCoverage = unit(rng) < 0.5f ? 0.0f : unit(rng) * 0.25f;
    d.backgroundColor = glm::vec3(0.12f + unit(rng) * 0.18f,
                                  0.12f + unit(rng) * 0.18f,
                                  0.13f + unit(rng) * 0.18f);
    d.maxActiveMaterials = 2u + static_cast<uint32_t>(rng() % 5u);

    const float entryCountF = static_cast<float>(std::max<size_t>(1, state.entries.size()));
    for (uint32_t i = 0; i < state.entries.size(); ++i) {
        LabCompositionEntry& e = state.entries[i];
        // Keep the randomized biome bands ordered left to right along the
        // test plane while varying width, center jitter, intensity and edge
        // feather independently per entry.
        const float bandSpan = 1.0f / entryCountF;
        const float halfWidth = bandSpan * (0.58f + unit(rng) * 0.20f);
        const float bandCenter = (static_cast<float>(i) + 0.5f) * bandSpan;
        const float centerJitter = (unit(rng) - 0.5f) * bandSpan * 0.25f;
        const float c = std::clamp(bandCenter + centerJitter, halfWidth,
                                   1.0f - halfWidth);
        e.region = glm::vec2(c - halfWidth, c + halfWidth);
        e.regionIntensity = 0.65f + unit(rng) * 0.35f;
        e.regionSoftness = 0.20f + unit(rng) * 0.45f;
        e.amount = 0.25f + unit(rng) * 1.75f;
        e.scale = 0.7f + unit(rng) * 0.9f;
        e.blendIntensity = 0.25f + unit(rng) * 0.75f;
        e.blendSoftness = 0.15f + unit(rng) * 0.7f;
        e.randomVariation = unit(rng) * 0.8f;
        e.settings.seed = rng() % 1000000u;
        const float hueShift = (unit(rng) - 0.5f) * 0.16f;
        e.settings.primaryColor = glm::clamp(
            e.settings.primaryColor * (0.85f + unit(rng) * 0.35f) +
                glm::vec3(hueShift, hueShift * 0.5f, -hueShift * 0.4f),
            glm::vec3(0.01f), glm::vec3(0.98f));
        e.settings.secondaryColor = glm::clamp(
            e.settings.secondaryColor * (0.85f + unit(rng) * 0.35f),
            glm::vec3(0.01f), glm::vec3(0.98f));
        e.settings.roughness = 0.35f + unit(rng) * 0.60f;
        e.settings.metallic = unit(rng) < 0.2f ? unit(rng) * 0.8f : e.settings.metallic;
        e.settings.organicBlend = unit(rng);
        e.settings.warp = unit(rng) * 1.2f;
        e.settings.sdfRelief = 0.3f + unit(rng) * 1.5f;
    }
    state.studio.rigRotationDeg = unit(rng) * 360.0f;
    state.studio.key.color = glm::vec3(0.85f + unit(rng) * 0.15f,
                                       0.85f + unit(rng) * 0.15f,
                                       0.80f + unit(rng) * 0.2f);
    state.studio.key.intensity = 0.8f + unit(rng) * 0.6f;
    state.studio.rim.color = glm::vec3(0.7f + unit(rng) * 0.3f,
                                       0.65f + unit(rng) * 0.3f,
                                       0.65f + unit(rng) * 0.3f);
    state.studio.rim.intensity = 0.3f + unit(rng) * 0.7f;
    state.studio.ambientIntensity = 0.15f + unit(rng) * 0.35f;
    sanitizeLabState(state);
    state.touch();
}
