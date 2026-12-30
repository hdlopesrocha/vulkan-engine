#include "src/geometry/octree/residency/ChunkSource.hpp"

#include <cmath>

ChunkSource ChunkSource::octree(const ChunkKey& key,
                                std::shared_ptr<Octree> tree,
                                const glm::vec3& cubeMin, float cubeLength) {
    ChunkSource source;
    source.kind_ = Kind::Octree;
    source.key_ = key;
    source.cubeMin_ = cubeMin;
    source.cubeLength_ = cubeLength;
    source.tree_ = std::move(tree);
    return source;
}

ChunkSource ChunkSource::nativeSdfCmp01(
    const ChunkKey& key, const glm::vec3& cubeMin, float cubeLength,
    std::shared_ptr<const std::vector<std::uint8_t>> nativeBytes) {
    ChunkSource source;
    source.kind_ = Kind::NativeSdfCmp01;
    source.key_ = key;
    source.cubeMin_ = cubeMin;
    source.cubeLength_ = cubeLength;
    source.nativeBytes_ = std::move(nativeBytes);
    return source;
}

ChunkSource ChunkSource::snapshot(
    const ChunkKey& key, const glm::vec3& cubeMin, float cubeLength,
    std::shared_ptr<const ChunkSnapshot> snapshot) {
    ChunkSource source;
    source.kind_ = Kind::Snapshot;
    source.key_ = key;
    source.cubeMin_ = cubeMin;
    source.cubeLength_ = cubeLength;
    source.snapshot_ = std::move(snapshot);
    return source;
}

bool ChunkSource::valid() const {
    if (!std::isfinite(cubeMin_.x) || !std::isfinite(cubeMin_.y) ||
        !std::isfinite(cubeMin_.z) || !std::isfinite(cubeLength_) ||
        cubeLength_ <= 0.0f)
        return false;
    switch (kind_) {
        case Kind::Octree: return tree_ != nullptr;
        case Kind::NativeSdfCmp01:
            return nativeBytes_ != nullptr && !nativeBytes_->empty();
        case Kind::Snapshot: return snapshot_ != nullptr;
    }
    return false;
}
