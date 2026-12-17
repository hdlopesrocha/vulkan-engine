#include "ProceduralTextureLabState.hpp"

#include <algorithm>
#include <cmath>

#include "../services/ProceduralTextureCatalog.hpp"
#include "../services/ProceduralTextureSettings.hpp"
#include "../services/ProceduralTextureStudioCatalog.hpp"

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
    entries.push_back(makeEntry(7u, 0.65f));   // Rough_rock_021
    entries.push_back(makeEntry(74u, 0.35f));  // Rock_Moss_001
    entries[0].instanceId = nextInstanceId++;
    entries[1].instanceId = nextInstanceId++;
    entries[1].blendIntensity = 0.75f;
    entries[1].blendSoftness = 0.45f;
    distribution.style = LabDistributionStyle::Organic;
    distribution.noiseAlgorithm = LabNoiseAlgorithm::PerlinFbm;
    distribution.backgroundCoverage = 0.0f;
    distribution.maxActiveMaterials = 4u;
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

void ProceduralTextureLabState::randomizeSeed(uint32_t index, uint32_t seed) {
    if (index >= entries.size()) return;
    entries[index].settings.seed = seed;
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
