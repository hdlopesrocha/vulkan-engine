#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/procedural/lab/LabCompositionEntry.hpp"
#include "src/geometry/procedural/lab/LabDistributionSettings.hpp"
#include "src/geometry/procedural/lab/LabPreviewMode.hpp"
#include "src/geometry/procedural/lab/LabStudioSettings.hpp"
#include "src/geometry/procedural/lab/LabViewerSettings.hpp"

// Complete independent document for the Procedural Texture Lab built-in scene.
// The state is Vulkan-free so the CPU tests, GPU packing and widget share one
// source of truth. `revision` is bumped by mutators so the app uploads the
// compact GPU composition table only when something actually changed.
class ProceduralTextureLabState {
public:
    std::vector<LabCompositionEntry> entries;
    uint32_t selectedEntry = 0u;
    LabDistributionSettings distribution;
    LabViewerSettings viewer;
    LabStudioSettings studio;
    LabPreviewMode previewMode = LabPreviewMode::Final;
    uint32_t nextInstanceId = 1u;
    uint64_t revision = 1u;

    ProceduralTextureLabState();

    void resetToDefaults();
    void touch() { ++revision; }

    // Composition editing. addMaterial refuses once kLabMaxCompositionEntries
    // is reached; duplicateEntry returns the new index or -1 on failure.
    bool addMaterial(uint32_t baseMaterial);
    bool removeEntry(uint32_t index);
    int duplicateEntry(uint32_t index);
    void resetEntry(uint32_t index);
    void select(uint32_t index);
    LabCompositionEntry* selected();
    const LabCompositionEntry* selected() const;

private:
    void refreshSelection();
};
