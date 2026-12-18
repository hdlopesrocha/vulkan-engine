#include "src/render/gpu/pipeline/DescriptorSetLayoutDesc.hpp"

#include "src/render/gpu/pipeline/PipelineHash.hpp"

#include <algorithm>

std::vector<uint8_t> DescriptorSetLayoutDesc::serialize() const {
    std::vector<uint8_t> out;
    PipelineHash::appendU32(out, static_cast<uint32_t>(flags));

    std::vector<const Binding*> sorted;
    sorted.reserve(bindings.size());
    for (const Binding& b : bindings) sorted.push_back(&b);
    std::sort(sorted.begin(), sorted.end(),
              [](const Binding* a, const Binding* b) {
                  return a->binding < b->binding;
              });

    PipelineHash::appendU32(out, static_cast<uint32_t>(sorted.size()));
    for (const Binding* b : sorted) {
        PipelineHash::appendU32(out, b->binding);
        PipelineHash::appendEnum(out, b->descriptorType);
        PipelineHash::appendU32(out, b->descriptorCount);
        PipelineHash::appendU32(out, static_cast<uint32_t>(b->stageFlags));
        PipelineHash::appendU32(out, static_cast<uint32_t>(b->bindingFlags));
        PipelineHash::appendU32(
            out, static_cast<uint32_t>(b->immutableSamplers.size()));
        for (VkSampler sampler : b->immutableSamplers) {
            uint64_t handle = 0;
            static_assert(sizeof(sampler) <= sizeof(handle));
            __builtin_memcpy(&handle, &sampler, sizeof(sampler));
            PipelineHash::appendU64(out, handle);
        }
    }
    return out;
}
