#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuTable.hpp"

#include <cstring>

uint64_t SdfCompressedGpuTable::memoryBytes() const {
    return serializeWords().size() * sizeof(uint32_t);
}

std::vector<uint32_t> SdfCompressedGpuTable::serializeWords() const {
    std::vector<uint32_t> words;
    auto append = [&words](const void* data, size_t size) {
        const size_t old = words.size();
        words.resize(old + (size + 3u) / 4u, 0u);
        std::memcpy(words.data() + old, data, size);
    };
    SdfCompressedGpuHeader h = header;
    h.templateCount = static_cast<uint32_t>(templates.size());
    h.instanceCount = static_cast<uint32_t>(instances.size());
    h.lodCount = static_cast<uint32_t>(lods.size());
    h.payloadWordCount = static_cast<uint32_t>(payload.size());
    const size_t baseWords = (sizeof(SdfCompressedGpuHeader) +
                              templates.size() * sizeof(SdfCompressedGpuTemplate) +
                              instances.size() * sizeof(SdfCompressedGpuInstance) +
                              lods.size() * sizeof(SdfCompressedGpuLod)) / sizeof(uint32_t);
    h.payloadOffsetWords = static_cast<uint32_t>(baseWords);
    append(&h, sizeof(h));
    for (const auto& t : templates) append(&t, sizeof(t));
    for (const auto& i : instances) append(&i, sizeof(i));
    for (const auto& l : lods) append(&l, sizeof(l));
    words.insert(words.end(), payload.begin(), payload.end());
    return words;
}
