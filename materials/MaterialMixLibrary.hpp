#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "MaterialGroup.hpp"
#include "MaterialMixDefinition.hpp"
#include "MaterialMixReference.hpp"
#include "TerrainGroupMixer.hpp"
#include "TextureMaterialMixer.hpp"

// Authoring-time registry of Material Groups, Terrain Group Mixers and the
// compact mix definitions referenced by brush indices. Vulkan-free: the
// renderer uploads it through MaterialMixManager, scene code edits it, and the
// CPU tests (and the procedural vegetation distribution) evaluate the same data
// without a device.
//
// Brush resolution contract:
//   * A brush index remains ONE int in the octree (Vertex::brushIndex).
//   * Brush indices with no registered reference keep the legacy direct path.
//   * A reference either selects a group (level 1) or a terrain mix (level 2).
//   * Mix definitions are shared: many brush indices / chunks can reference the
//     same terrain mixer, so no per-vertex duplication is introduced.
class MaterialMixLibrary {
public:
    // Register a group and return its stable id.
    uint32_t addGroup(MaterialGroup group);
    // Register a terrain mixer and return its stable id.
    uint32_t addTerrainMixer(TerrainGroupMixer mixer);
    // Register a mix definition and return its stable id.
    uint32_t addMixDefinition(MaterialMixDefinition definition);
    // Register an explicit weighted Texture Mixer. Entries inherit their group,
    // vegetation densities and tint from the material group that owns the
    // material, so no new texture or material data is created.
    uint32_t addTextureMixer(TextureMaterialMixer mixer);

    // Reuse an identical mixer by content key, or register a new one. Returns
    // -1 when the shared mixer budget is exhausted.
    int getOrCreateTextureMixer(const TextureMaterialMixer& mixer);

    // Mutable access for live editing (widgets). Call touch() afterwards so the
    // renderer re-uploads the changed records.
    MaterialGroup& group(uint32_t id);
    const MaterialGroup& group(uint32_t id) const;
    TerrainGroupMixer& terrainMixer(uint32_t id);
    const TerrainGroupMixer& terrainMixer(uint32_t id) const;
    MaterialMixDefinition& mixDefinition(uint32_t id);
    const MaterialMixDefinition& mixDefinition(uint32_t id) const;
    TextureMaterialMixer& textureMixer(uint32_t id);
    const TextureMaterialMixer& textureMixer(uint32_t id) const;

    // Look a group up by its authored name (-1 when absent). Configuration
    // helpers use this to bind vegetation rules without hardcoding ids.
    [[nodiscard]] int findGroup(std::string_view name) const;
    // Find a terrain mixer by authored name (-1 when absent).
    [[nodiscard]] int findTerrainMixer(std::string_view name) const;
    // Find a mix definition by authored name (-1 when absent).
    [[nodiscard]] int findMixDefinition(std::string_view name) const;
    // Find a Texture Mixer by authored name (-1 when absent).
    [[nodiscard]] int findTextureMixer(std::string_view name) const;

    [[nodiscard]] size_t groupCount() const { return groups_.size(); }
    [[nodiscard]] size_t terrainMixerCount() const { return terrainMixers_.size(); }
    [[nodiscard]] size_t mixDefinitionCount() const { return mixDefinitions_.size(); }
    [[nodiscard]] size_t textureMixerCount() const { return textureMixers_.size(); }
    static constexpr uint32_t kMaxTextureMixers = 128;

    // ── Brush resolution ────────────────────────────────────────────────
    // Ensure the brush table covers `count` indices. Existing entries are kept.
    void resizeBrushes(size_t count);
    [[nodiscard]] size_t brushCount() const { return brushRefs_.size(); }

    // Level 1 only: a brush blends the variations of `groupId` around
    // `primaryMaterial` (the material the Land Brush assigned).
    void setBrushGroup(uint32_t brush, uint32_t groupId, uint32_t primaryMaterial);
    // Level 2: a brush evaluates the terrain mixer of `definitionId`
    // (MaterialMixMode::TerrainMix), keeping `primaryMaterial` for parameters.
    void setBrushMix(uint32_t brush, uint32_t definitionId);
    // Explicit weighted mixer: `mixerId` selects a shared TextureMaterialMixer record.
    void setBrushTextureMix(uint32_t brush, uint32_t mixerId, uint32_t primaryMaterial);

    // Restore the legacy direct path for a brush.
    void setBrushDirect(uint32_t brush, uint32_t material);

    // Reserve a range of brush indices for dynamically authored texture
    // mixers. `bindTextureMixer` allocates one slot per mixer and is idempotent;
    // -1 means exhausted. Slots are shared by all nodes painting that mixer.
    void setTextureMixerBrushRange(uint32_t first, uint32_t count);
    int bindTextureMixer(uint32_t mixerId);
    [[nodiscard]] int textureMixerBrush(uint32_t mixerId) const;

    // Resolve a brush; out-of-range / unregistered brushes are direct.
    [[nodiscard]] MaterialMixReference resolve(uint32_t brush) const;

    // Number of material indices the library may reference. Used by validation.
    void setMaterialCount(uint32_t count) { materialCount_ = count; }
    [[nodiscard]] uint32_t materialCount() const { return materialCount_; }

    // ── Change tracking ─────────────────────────────────────────────────
    // Incremented by every mutating call (or explicit touch). The renderer
    // uploads only when the revision changes.
    [[nodiscard]] uint64_t revision() const { return revision_; }
    void touch() { ++revision_; }

    // Structural validation. Returns human-readable problems; an empty vector
    // means the library is safe to upload. `noiseLayerCount` bounds the noise
    // slice ids (0 disables that check).
    [[nodiscard]] std::vector<std::string> validate(uint32_t noiseLayerCount = 0) const;

private:
    std::vector<MaterialGroup> groups_;
    std::vector<TerrainGroupMixer> terrainMixers_;
    std::vector<MaterialMixDefinition> mixDefinitions_;
    std::vector<TextureMaterialMixer> textureMixers_;
    std::vector<MaterialMixReference> brushRefs_;
    std::unordered_map<std::string, uint32_t> textureMixerKeys_;
    std::unordered_map<uint32_t, int> mixerBrushMap_;
    uint32_t mixerBrushFirst_ = 0;
    uint32_t mixerBrushCount_ = 0;
    std::vector<bool> mixerBrushUsed_;
    uint32_t materialCount_ = 0;
    uint64_t revision_ = 1;
};
