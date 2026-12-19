#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuTable.hpp"

#include <cstring>

uint32_t SdfCompressedGpuTable::expectedPayloadOffsetWords() const {
    const size_t baseBytes = sizeof(SdfCompressedGpuHeader) +
                             templates.size() * sizeof(SdfCompressedGpuTemplate) +
                             instances.size() * sizeof(SdfCompressedGpuInstance) +
                             lods.size() * sizeof(SdfCompressedGpuLod) +
                             roots.size() * sizeof(SdfCompressedGpuSceneRoot);
    return static_cast<uint32_t>(baseBytes / sizeof(uint32_t));
}

bool SdfCompressedGpuTable::valid() const {
    if (header.magic != 0x53434750u || header.version == 0u) return false;
    if (templates.size() != header.templateCount ||
        instances.size() != header.instanceCount ||
        lods.size() != header.lodCount ||
        payload.size() != header.payloadWordCount) {
        return false;
    }
    const uint32_t baseWords = expectedPayloadOffsetWords();
    if (header.payloadOffsetWords != baseWords) return false;
    for (const SdfCompressedGpuTemplate& t : templates) {
        if (t.payloadOffsetWords > payload.size() ||
            t.payloadWordCount > payload.size() - t.payloadOffsetWords) {
            return false;
        }
        if (t.lodCount > 0u &&
            (t.lodOffset > lods.size() ||
             t.lodCount > lods.size() - t.lodOffset)) {
            return false;
        }
        if (t.encoding >= static_cast<uint32_t>(SdfCompressedGpuEncoding::Count))
            return false;
    }
    for (const SdfCompressedGpuLod& l : lods) {
        if (l.payloadOffsetWords > payload.size() ||
            l.payloadWordCount > payload.size() - l.payloadOffsetWords) {
            return false;
        }
        if (l.kind >= static_cast<uint32_t>(SdfCompressedGpuEncoding::Count))
            return false;
    }
    for (const SdfCompressedGpuInstance& i : instances) {
        if (i.templateId >= templates.size()) return false;
    }
    for (const SdfCompressedGpuSceneRoot& r : roots) {
        if (r.instanceCount > 0u &&
            (r.instanceBase > instances.size() ||
             r.instanceCount > instances.size() - r.instanceBase)) {
            return false;
        }
        if ((r.flags & 1u) != 0u && r.rootInstance >= instances.size()) {
            return false;
        }
    }
    return true;
}

uint64_t SdfCompressedGpuTable::memoryBytes() const {
    return sizeof(SdfCompressedGpuHeader) +
           templates.size() * sizeof(SdfCompressedGpuTemplate) +
           instances.size() * sizeof(SdfCompressedGpuInstance) +
           lods.size() * sizeof(SdfCompressedGpuLod) +
           roots.size() * sizeof(SdfCompressedGpuSceneRoot) +
           payload.size() * sizeof(uint32_t);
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
    h.payloadOffsetWords = expectedPayloadOffsetWords();
    append(&h, sizeof(h));
    for (const auto& t : templates) append(&t, sizeof(t));
    for (const auto& i : instances) append(&i, sizeof(i));
    for (const auto& l : lods) append(&l, sizeof(l));
    for (const auto& r : roots) append(&r, sizeof(r));
    words.insert(words.end(), payload.begin(), payload.end());
    return words;
}
