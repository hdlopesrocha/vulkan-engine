#pragma once

#include <cstdint>
#include <memory>

namespace tree {
class TreeHandler;
}

namespace sceneforest {

// Immutable geometry-only tree artifact shared by material views. It owns the
// generated or authored TreeHandler skeleton/clusters and the deterministic
// seed base. It never carries authoritative semantic material binding state.
struct BiomeTreeGeometryArtifact {
    std::shared_ptr<const tree::TreeHandler> tree;
    std::uint32_t seedBase = 0;
    std::uint64_t geometryKey = 0;
};

} // namespace sceneforest
