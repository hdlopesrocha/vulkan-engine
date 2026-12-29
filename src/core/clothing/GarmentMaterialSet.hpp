#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/clothing/GarmentDefinition.hpp"
#include "src/core/clothing/GarmentFabricGpuRecord.hpp"
#include "src/core/clothing/GarmentFabricLibrary.hpp"
#include "src/core/clothing/GarmentFabricMaterial.hpp"

// Per-garment material assignment: one fabric material instance per material
// slot of a garment definition. Resolves catalogue defaults into reusable
// fabric profiles; later outfit/UI layers apply per-instance overrides without
// touching geometry templates.
class GarmentMaterialSet {
public:
    bool resolve(const GarmentDefinition& definition,
                 const GarmentFabricLibrary& library,
                 std::string* error = nullptr);
    bool setSlotProfile(const std::string& slot, const std::string& profileId,
                        const GarmentFabricLibrary& library,
                        std::string* error = nullptr);
    bool setSlotColor(const std::string& slot, const glm::vec3& color);
    bool setSlotRoughness(const std::string& slot, float roughness);
    bool setSlotSurfaceDetail(const std::string& slot, float intensity);
    bool setSlotTextileScale(const std::string& slot, float scale);
    bool setSlotPattern(const std::string& slot, GarmentFabricPattern pattern);
    bool setSlotBumpStrength(const std::string& slot, float strength);
    bool setSlotNormalStrength(const std::string& slot, float strength);
    bool setSlotWearEnabled(const std::string& slot, bool enabled);

    const GarmentFabricMaterial* find(const std::string& slot) const;
    GarmentFabricMaterial* find(const std::string& slot);
    std::vector<std::string> slotNames() const;
    size_t size() const { return slots_.size(); }
    size_t packGpuRecords(std::vector<GarmentFabricGpuRecord>& out) const;
    size_t packGpuWords(std::vector<glm::vec4>& out) const;
    uint64_t contentHash() const;

private:
    std::map<std::string, GarmentFabricMaterial> slots_;
    std::map<std::string, glm::vec3> colorOverride_;
};
