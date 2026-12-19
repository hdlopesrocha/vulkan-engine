#include "src/geometry/procedural/lab/ProceduralTextureLabState.hpp"

#include <algorithm>
#include <cmath>

#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/geometry/procedural/ProceduralTextureStudioCatalog.hpp"

namespace {

LabCompositionEntry makeEntry(uint32_t base, float amount) {
    LabCompositionEntry e;
    e.baseMaterial = std::min(base, kProceduralTextureBaseCount - 1u);
    e.amount = amount;
    resetProceduralTextureSettings(e.baseMaterial, e.settings);
    copyProceduralTextureStudioGraph(e.baseMaterial, e.graph);
    e.graphEdited = false;
    e.graphEnabled = true;
    return e;
}

}  // namespace

ProceduralTextureLabState::ProceduralTextureLabState() {
    // Default test composition for the Plane test shape: rock on the left,
    // sand in the middle and a wet water-like material on the right. The
    // normalized region bands overlap so the organic distribution noise
    // produces irregular, warped transitions instead of hard seams.
    entries.push_back(makeEntry(7u, 1.0f));   // Rough_rock_021 (rock)
    entries.push_back(makeEntry(8u, 1.0f));   // Sand_007 (sand)
    entries.push_back(makeEntry(73u, 1.0f));  // Ground_Wet_003 (water-like)
    entries[0].region = glm::vec2(0.00f, 0.44f);
    entries[1].region = glm::vec2(0.34f, 0.76f);
    entries[2].region = glm::vec2(0.64f, 1.00f);
    entries[0].regionIntensity = 1.0f;
    entries[1].regionIntensity = 1.0f;
    entries[2].regionIntensity = 0.92f;
    entries[0].regionSoftness = 0.56f;
    entries[1].regionSoftness = 0.50f;
    entries[2].regionSoftness = 0.58f;
    entries[0].blendIntensity = 0.72f;
    entries[1].blendIntensity = 0.72f;
    entries[2].blendIntensity = 0.78f;
    entries[0].blendSoftness = 0.46f;
    entries[1].blendSoftness = 0.42f;
    entries[2].blendSoftness = 0.48f;

    ProceduralTextureSettings& water = entries[2].settings;
    water.primaryColor = glm::vec3(0.03f, 0.15f, 0.23f);
    water.secondaryColor = glm::vec3(0.08f, 0.38f, 0.48f);
    water.jointColor = glm::vec3(0.01f, 0.06f, 0.10f);
    water.accentColor = glm::vec3(0.55f, 0.78f, 0.82f);
    water.wetness = 1.0f;
    water.roughness = 0.16f;
    water.metallic = 0.0f;
    water.aoStrength = 0.55f;

    entries[0].instanceId = nextInstanceId++;
    entries[1].instanceId = nextInstanceId++;
    entries[2].instanceId = nextInstanceId++;
    distribution.style = LabDistributionStyle::Organic;
    distribution.noiseAlgorithm = LabNoiseAlgorithm::PerlinFbm;
    distribution.noiseScale = 0.018f;
    distribution.domainWarp = 0.85f;
    distribution.transitionSoftness = 0.58f;
    distribution.backgroundCoverage = 0.0f;
    distribution.maxActiveMaterials = 4u;
    viewer.shape = LabShape::Plane;
}

void ProceduralTextureLabState::resetToDefaults() {
    *this = ProceduralTextureLabState{};
    touch();
}

bool ProceduralTextureLabState::addMaterial(uint32_t baseMaterial) {
    if (entries.size() >= kLabMaxCompositionEntries) return false;
    if (baseMaterial >= kProceduralTextureBaseCount) return false;
    LabCompositionEntry e = makeEntry(baseMaterial, 1.0f);
    e.instanceId = nextInstanceId++;
    entries.push_back(e);
    selectedEntry = static_cast<uint32_t>(entries.size() - 1u);
    touch();
    return true;
}

bool ProceduralTextureLabState::removeEntry(uint32_t index) {
    if (index >= entries.size()) return false;
    entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(index));
    refreshSelection();
    touch();
    return true;
}

int ProceduralTextureLabState::duplicateEntry(uint32_t index) {
    if (index >= entries.size() || entries.size() >= kLabMaxCompositionEntries)
        return -1;
    LabCompositionEntry copy = entries[index];
    copy.instanceId = nextInstanceId++;
    const auto insertAt = entries.begin() + static_cast<std::ptrdiff_t>(index + 1u);
    const int newIndex = static_cast<int>(entries.insert(insertAt, copy) -
                                          entries.begin());
    selectedEntry = static_cast<uint32_t>(newIndex);
    touch();
    return newIndex;
}

void ProceduralTextureLabState::resetEntry(uint32_t index) {
    if (index >= entries.size()) return;
    LabCompositionEntry& e = entries[index];
    const uint32_t base = e.baseMaterial;
    const uint32_t id = e.instanceId;
    e = makeEntry(base, 1.0f);
    e.instanceId = id;
    touch();
}

void ProceduralTextureLabState::select(uint32_t index) {
    if (entries.empty()) {
        selectedEntry = 0u;
        return;
    }
    selectedEntry = std::min(index, static_cast<uint32_t>(entries.size() - 1u));
}

LabCompositionEntry* ProceduralTextureLabState::selected() {
    if (entries.empty()) return nullptr;
    refreshSelection();
    return &entries[selectedEntry];
}

const LabCompositionEntry* ProceduralTextureLabState::selected() const {
    if (entries.empty()) return nullptr;
    const uint32_t index = std::min(
        selectedEntry, static_cast<uint32_t>(entries.size() - 1u));
    return &entries[index];
}

void ProceduralTextureLabState::refreshSelection() {
    if (entries.empty()) {
        selectedEntry = 0u;
    } else if (selectedEntry >= entries.size()) {
        selectedEntry = static_cast<uint32_t>(entries.size() - 1u);
    }
}
