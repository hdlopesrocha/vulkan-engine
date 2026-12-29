#include "src/app/controllers/ClothesLabRenderPacker.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>

#include "src/core/clothing/GarmentFabricMaterial.hpp"
#include "src/core/clothing/GarmentMaterialSet.hpp"
#include "src/geometry/clothing/GarmentGeometryTemplate.hpp"
#include "src/world/clothing/OutfitRuntime.hpp"

namespace {

uint32_t fnvSeed(const std::string& text, uint32_t salt) {
    uint32_t h = salt;
    for (unsigned char c : text) {
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

}  // namespace

bool ClothesLabRenderPacker::pack(
    const std::vector<GarmentRenderLayer>& layers,
    const std::vector<DynamicSdfBodyGpu>& baseBodies,
    const std::vector<glm::vec4>& baseWords,
    std::vector<DynamicSdfBodyGpu>& outBodies,
    std::vector<glm::vec4>& outWords,
    ClothesLabRenderStats* stats,
    std::string* error) {
    const auto packStart = std::chrono::steady_clock::now();
    ClothesLabRenderStats local;
    if (baseWords.size() > kCharacterSdfMaxWords) {
        if (error) *error = "base dynamic SDF word stream exceeds capacity";
        return false;
    }
    std::vector<DynamicSdfBodyGpu> bodies = baseBodies;
    if (bodies.size() > kDynamicSdfMaxBodies) {
        if (error) *error = "base dynamic SDF body list exceeds capacity";
        return false;
    }
    std::vector<glm::vec4> words = baseWords;
    local.baseBodyCount = static_cast<uint32_t>(baseBodies.size());
    local.baseBodyBytes =
        static_cast<uint32_t>(baseBodies.size() * sizeof(DynamicSdfBodyGpu));

    for (const GarmentRenderLayer& layer : layers) {
        if (!layer.runtime) continue;
        for (const std::string& instanceId : layer.instanceIds) {
            const GarmentGeometryTemplate* templatePtr = nullptr;
            const GarmentGeometryTemplate* posed =
                layer.runtime->posedTemplate(instanceId);
            if (posed && posed->valid()) templatePtr = posed;
            else {
                const GarmentGeometryTemplate* fitted =
                    layer.runtime->fittedTemplate(instanceId);
                if (fitted && fitted->valid()) templatePtr = fitted;
            }
            const GarmentMaterialSet* materials =
                layer.runtime->materials(instanceId);
            if (!templatePtr || !materials) {
                ++local.skippedInstanceCount;
                continue;
            }
            if (bodies.size() >= kDynamicSdfMaxBodies) {
                if (error) *error = "dynamic SDF body capacity exhausted";
                return false;
            }
            std::vector<glm::vec4> localWords;
            CharacterSdfPackedField field;
            templatePtr->packGpuWords(localWords, field);
            if (!field.valid || localWords.empty()) {
                ++local.skippedInstanceCount;
                continue;
            }
            const uint32_t sdfOffset = static_cast<uint32_t>(words.size());
            const uint32_t fabricOffset = sdfOffset +
                static_cast<uint32_t>(localWords.size());
            const size_t maxSlots = templatePtr->materialSlotNames.empty()
                ? 1u : templatePtr->materialSlotNames.size();
            if (maxSlots > 32u) {
                if (error) *error = "garment material slot count exceeds 32";
                return false;
            }
            const size_t needed = localWords.size() + maxSlots * 6u;
            if (words.size() + needed > kCharacterSdfMaxWords) {
                if (error) *error = "dynamic SDF word stream capacity exhausted";
                return false;
            }
            words.insert(words.end(), localWords.begin(), localWords.end());
            // Pack one 6-word GarmentFabricGpuRecord per template material
            // slot in the stable order used by surfaceSubId.
            for (size_t slotIndex = 0; slotIndex < maxSlots; ++slotIndex) {
                const std::string slotName =
                    slotIndex < templatePtr->materialSlotNames.size()
                        ? templatePtr->materialSlotNames[slotIndex]
                        : std::string("body");
                const GarmentFabricMaterial* material =
                    materials->find(slotName);
                GarmentFabricGpuRecord record;
                if (material) {
                    record = material->packGpuRecord();
                } else {
                    record.colorRoughness = glm::vec4(0.35f, 0.35f, 0.35f, 0.85f);
                    record.surfaceParams = glm::vec4(0.0f, 0.2f, 0.25f, 0.2f);
                    record.patternParams = glm::vec4(120.0f, 0.0f, 0.2f, 0.2f);
                    record.detailParams = glm::vec4(0.2f, 0.2f, 0.0f, 0.0f);
                    record.lodParams = glm::vec4(1.0f, 0.15f, 0.0f, 0.0f);
                }
                words.push_back(record.colorRoughness);
                words.push_back(record.surfaceParams);
                words.push_back(record.patternParams);
                words.push_back(record.detailParams);
                words.push_back(record.lodParams);
                words.push_back(record.reserved);
                ++local.fabricRecordCount;
            }
            field.primitiveOffset += sdfOffset;
            field.sweepOffset += sdfOffset;
            field.primitiveNodeOffset += sdfOffset;
            field.groupOffset += sdfOffset;
            field.groupNodeOffset += sdfOffset;

            DynamicSdfBodyGpu body{};
            body.posType = glm::vec4(0.0f, 0.0f, 0.0f, 0.0f);
            body.rot = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
            body.boundsMin = glm::vec4(field.boundsMin, 1.0f);
            body.boundsMax = glm::vec4(field.boundsMax, 1.0f);
            body.shape = glm::vec4(
                static_cast<float>(field.primitiveCount),
                static_cast<float>(field.sweepCount),
                static_cast<float>(field.primitiveNodeCount),
                static_cast<float>(field.groupCount));
            body.cutMin = glm::vec4(
                static_cast<float>(field.primitiveOffset),
                static_cast<float>(field.sweepOffset),
                static_cast<float>(field.primitiveNodeOffset),
                static_cast<float>(field.groupOffset));
            // cutMax.z stores the fabric table offset for garment fields
            // (skin sidecar offset for character fields).
            body.cutMax = glm::vec4(
                static_cast<float>(field.groupNodeOffset),
                static_cast<float>(field.groupRoot),
                static_cast<float>(fabricOffset),
                static_cast<float>(field.groupNodeCount));
            // Benign far-away brick-wall parameters keep the frozen water
            // secondary pass safely missing kCharacterField records.
            body.wall0 = glm::vec4(1.0f, 1.0f, 1.0f, 0.5f);
            body.wall1 = glm::vec4(0.25f, 0.01f, 0.005f, 0.0f);
            body.home = glm::vec4(1000.0f, 0.0f, 0.0f, 0.0f);
            body.carveCenter = glm::vec4(0.0f);
            // meta.y = 1 marks a garment field in the solid shader.
            body.meta = glm::uvec4(
                fnvSeed(instanceId, layer.preview ? 0x51ed270bu : 0x9e3779b9u),
                1u, 0u, DynamicSdfBodyGpu::kCharacterField);
            bodies.push_back(body);
            local.primitiveCount += field.primitiveCount;
            if (layer.preview) ++local.previewBodyCount;
            else ++local.garmentBodyCount;
        }
    }
    outBodies = std::move(bodies);
    outWords = std::move(words);
    local.wordCount = static_cast<uint32_t>(outWords.size());
    local.garmentBodyBytes = static_cast<uint32_t>(
        (local.garmentBodyCount + local.previewBodyCount) *
        sizeof(DynamicSdfBodyGpu));
    local.wordBytes = static_cast<uint32_t>(outWords.size() * sizeof(glm::vec4));
    local.packMilliseconds = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - packStart).count();
    if (stats) *stats = local;
    return true;
}
