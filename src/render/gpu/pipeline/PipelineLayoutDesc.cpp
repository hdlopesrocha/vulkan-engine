#include "src/render/gpu/pipeline/PipelineLayoutDesc.hpp"

#include "src/render/gpu/pipeline/PipelineHash.hpp"

#include <algorithm>
#include <cstring>

std::vector<uint8_t> PipelineLayoutDesc::serialize() const {
    std::vector<uint8_t> out;
    PipelineHash::appendU32(out, static_cast<uint32_t>(flags));
    PipelineHash::appendU32(out, static_cast<uint32_t>(setLayouts.size()));
    for (size_t i = 0; i < setLayouts.size(); ++i) {
        const bool hasContentKey =
            i < setLayoutContentKeys.size() &&
            !setLayoutContentKeys[i].empty();
        PipelineHash::appendU8(out, hasContentKey ? 1u : 0u);
        if (hasContentKey) {
            PipelineHash::appendU32(
                out, static_cast<uint32_t>(setLayoutContentKeys[i].size()));
            PipelineHash::appendBytes(out, setLayoutContentKeys[i].data(),
                                      setLayoutContentKeys[i].size());
        } else {
            uint64_t handle = 0;
            static_assert(sizeof(setLayouts[i]) <= sizeof(handle));
            std::memcpy(&handle, &setLayouts[i], sizeof(setLayouts[i]));
            PipelineHash::appendU64(out, handle);
        }
    }

    std::vector<VkPushConstantRange> ranges = pushConstantRanges;
    std::sort(ranges.begin(), ranges.end(),
              [](const VkPushConstantRange& a, const VkPushConstantRange& b) {
                  if (a.stageFlags != b.stageFlags)
                      return a.stageFlags < b.stageFlags;
                  if (a.offset != b.offset) return a.offset < b.offset;
                  return a.size < b.size;
              });
    PipelineHash::appendU32(out, static_cast<uint32_t>(ranges.size()));
    for (const VkPushConstantRange& range : ranges) {
        PipelineHash::appendU32(out, static_cast<uint32_t>(range.stageFlags));
        PipelineHash::appendU32(out, range.offset);
        PipelineHash::appendU32(out, range.size);
    }
    return out;
}
