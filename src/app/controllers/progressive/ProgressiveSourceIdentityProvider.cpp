#include "src/app/controllers/progressive/ProgressiveSourceIdentityProvider.hpp"

#include <algorithm>
#include <cstdint>
#include <set>

namespace {

struct Digest {
    std::uint64_t value = 1469598103934665603ull;
};

void mixByte(Digest& digest, std::uint8_t byte) {
    digest.value ^= byte;
    digest.value *= 1099511628211ull;
}

void mixU32(Digest& digest, std::uint32_t value) {
    for (int i = 0; i < 4; ++i)
        mixByte(digest, static_cast<std::uint8_t>((value >> (8 * i)) & 0xffu));
}

void mixU64(Digest& digest, std::uint64_t value) {
    for (int i = 0; i < 8; ++i)
        mixByte(digest, static_cast<std::uint8_t>((value >> (8 * i)) & 0xffu));
}

void mixKey(Digest& digest, const ChunkKey& key) {
    mixU64(digest, key.worldIdHash);
    mixU32(digest, key.layerId);
    mixU32(digest, static_cast<std::uint32_t>(key.gridX));
    mixU32(digest, static_cast<std::uint32_t>(key.gridY));
    mixU32(digest, static_cast<std::uint32_t>(key.gridZ));
    mixU32(digest, key.chunkLevel);
}

bool keyLess(const ChunkKey& a, const ChunkKey& b) {
    return a < b;
}

}  // namespace

ProgressiveSourceIdentityResult ProgressiveSourceIdentityProvider::build(
    const ProgressiveSourceIdentityRequest& request) {
    ProgressiveSourceIdentityResult result;
    result.components.sceneBindingToken = request.sceneBindingToken;
    result.components.contentEpoch = request.contentEpoch;
    result.components.sourceSnapshotId = request.sourceSnapshotId;
    result.components.components = request.components;
    std::sort(result.components.components.begin(),
              result.components.components.end(),
              [](const ProgressiveSourceComponent& a,
                 const ProgressiveSourceComponent& b) {
                  return keyLess(a.key, b.key);
              });
    for (std::size_t i = 1; i < result.components.components.size(); ++i) {
        if (result.components.components[i].key ==
            result.components.components[i - 1].key) {
            result.ok = false;
            result.error = "duplicate chunk component";
            return result;
        }
    }
    if (request.sceneBindingToken == 0u) {
        result.ok = false;
        result.error = "scene binding token is zero";
        return result;
    }

    // Task D capture checks treeGeneration against the actual Octree
    // structureGeneration. Use the common generation when all components agree;
    // mixed tree generations are represented by an aggregate and will not pass
    // a single-tree capture check (multi-tree aggregation is not silently
    // treated as one tree).
    bool haveCommonTreeGeneration = false;
    std::uint64_t commonTreeGeneration = 0u;
    bool mixedTreeGeneration = false;
    for (const ProgressiveSourceComponent& component :
         result.components.components) {
        if (component.treeGeneration == 0u) continue;
        if (!haveCommonTreeGeneration) {
            haveCommonTreeGeneration = true;
            commonTreeGeneration = component.treeGeneration;
        } else if (component.treeGeneration != commonTreeGeneration) {
            mixedTreeGeneration = true;
        }
    }
    if (!haveCommonTreeGeneration) commonTreeGeneration = 0u;
    Digest revisionDigest;
    mixU64(revisionDigest, request.sceneBindingToken);
    mixU64(revisionDigest, request.contentEpoch);
    mixU64(revisionDigest, request.sourceSnapshotId);
    mixU32(revisionDigest,
           static_cast<std::uint32_t>(
               result.components.components.size()));
    for (const ProgressiveSourceComponent& component :
         result.components.components) {
        mixKey(revisionDigest, component.key);
        mixU64(revisionDigest, component.treeGeneration);
        mixU64(revisionDigest, component.revision);
    }
    std::uint64_t treeGeneration = commonTreeGeneration;
    if (mixedTreeGeneration) {
        Digest treeDigest;
        mixU64(treeDigest, request.sceneBindingToken);
        mixU64(treeDigest, request.sourceSnapshotId);
        mixU32(treeDigest,
               static_cast<std::uint32_t>(
                   result.components.components.size()));
        for (const ProgressiveSourceComponent& component :
             result.components.components) {
            mixKey(treeDigest, component.key);
            mixU64(treeDigest, component.treeGeneration);
            mixU64(treeDigest, component.revision);
        }
        treeGeneration = treeDigest.value;
    }

    result.identity.contentEpoch = request.contentEpoch;
    result.identity.treeGeneration = treeGeneration;
    result.identity.sourceRevision = revisionDigest.value;
    result.identity.sourceSnapshotId = request.sourceSnapshotId;
    result.ok = true;
    result.error = "";
    return result;
}
