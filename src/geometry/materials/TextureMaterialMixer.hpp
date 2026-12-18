#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

// Reusable explicit-weight blend of existing materials. A mixer stores only
// material ids, weights and the src/world/vegetation/tint data derived from the material
// groups that own those materials — never texture data or a new material set.
// Records are shared by index; many nodes and brushes can point at one mixer.
struct TextureMaterialMixer {
    struct Entry {
        uint32_t material = 0;
        float weight = 1.0f;
        uint32_t group = 0;            // owning material group (for vegetation rules)
        uint32_t flags = 0;            // reserved
        glm::vec4 vegetation = glm::vec4(0.0f); // grass, bush, ground, tree
        glm::vec4 tintCanopy = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);
    };

    static constexpr uint32_t kMaxContributions = 4;

    std::string name;
    std::vector<Entry> entries;
    uint32_t id = 0;

    // Add a material, or add its weight to an existing entry. Returns the entry
    // index, or -1 for an invalid material/weight or when full.
    int addMaterial(uint32_t material, float weight);
    // Remove every entry referring to `material`. Returns true when removed.
    bool removeMaterial(uint32_t material);
    // Set the weight of an existing material (negative weights are rejected).
    bool setWeight(uint32_t material, float weight);
    // Query weight; 0 when the material is absent.
    float weightOf(uint32_t material) const;
    const Entry* entryFor(uint32_t material) const;

    // Divide all positive weights by their sum. Returns false for an empty or
    // all-zero mixer (which stays unchanged).
    bool normalize();
    bool valid(uint32_t materialCount = 0) const;

    // Replace this mixer's entries with `other`.
    void replace(const TextureMaterialMixer& other);
    // Merge `other` into this mixer: existing weights are scaled by
    // (1 - factor), incoming weights added as (factor * weight). Duplicated
    // materials keep their accumulated weight and are normalized at the end.
    void merge(const TextureMaterialMixer& other, float factor = 0.5f);

    // Blend two mixers into a new one (used by consecutive brush strokes).
    static TextureMaterialMixer blended(const TextureMaterialMixer& base, const TextureMaterialMixer& other,
                                float factor = 0.5f);

    // Stable content key for dedup: normalized material/weight pairs.
    std::string contentKey() const;
};
