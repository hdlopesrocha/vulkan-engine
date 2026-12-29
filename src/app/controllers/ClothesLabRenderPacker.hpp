#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/render/passes/octree/DynamicSdfRecord.hpp"

class OutfitRuntime;

// One runtime source to pack into the shared dynamic-SDF word stream.
struct GarmentRenderLayer {
    const OutfitRuntime* runtime = nullptr;
    std::vector<std::string> instanceIds;
    bool preview = false;
};

struct ClothesLabRenderStats {
    uint32_t baseBodyCount = 0u;
    uint32_t garmentBodyCount = 0u;
    uint32_t previewBodyCount = 0u;
    uint32_t primitiveCount = 0u;
    uint32_t fabricRecordCount = 0u;
    uint32_t wordCount = 0u;
    uint32_t skippedInstanceCount = 0u;
    uint32_t baseBodyBytes = 0u;
    uint32_t garmentBodyBytes = 0u;
    uint32_t wordBytes = 0u;
    double packMilliseconds = 0.0;
};

// Packs fitted/deformed garment templates into additional kCharacterField
// records using the existing dynamic SDF body/word buffers. Garment fields are
// flagged with meta.y = 1 and carry a fabric material table after their SDF
// words; each primitive's surfaceSubId (low 5 bits) selects its slot record.
// Base character bodies/words are preserved verbatim so body and clothing
// render through one raymarch path.
class ClothesLabRenderPacker {
public:
    static bool pack(
        const std::vector<GarmentRenderLayer>& layers,
        const std::vector<DynamicSdfBodyGpu>& baseBodies,
        const std::vector<glm::vec4>& baseWords,
        std::vector<DynamicSdfBodyGpu>& outBodies,
        std::vector<glm::vec4>& outWords,
        ClothesLabRenderStats* stats = nullptr,
        std::string* error = nullptr);
};
