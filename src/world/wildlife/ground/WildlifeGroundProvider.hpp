#pragma once

#include <cstdint>

#include "src/world/wildlife/ground/WildlifeGroundProviderKind.hpp"
#include "src/world/wildlife/ground/WildlifeGroundSample.hpp"

// Vulkan-free, read-only ground query boundary. The pose solver depends only on
// this interface: it never includes Octree, LocalScene, scene ownership,
// renderer or Vulkan types. Implementations own/snapshot their backing data and
// must never mutate terrain, octree topology, ecology or simulation state.
// Queries are const; concurrent calls are permitted only when the concrete
// provider documents thread safety (all shipped providers are safe: immutable
// shared_ptr data or a per-query shared tree lock).
class WildlifeGroundProvider {
public:
    virtual ~WildlifeGroundProvider() = default;

    // Query the traversable-surface sample at arbitrary world X/Z. Invalid
    // results are explicit (sample.status != Valid); never fabricated.
    virtual WildlifeGroundSample sampleGround(float worldX, float worldZ) const = 0;

    // Monotonic/content revision of the backing surface. Cache validity
    // includes this value: any terrain sample change must bump it.
    virtual std::uint64_t revision() const = 0;

    // Stable identity of the backing surface/provider instance for cache
    // keys. Distinct surfaces must not collide while both are live.
    virtual std::uint64_t surfaceIdentity() const = 0;

    virtual WildlifeGroundProviderKind kind() const = 0;
    virtual const char* name() const = 0;

    // True only for a provider backed by authoritative geometry/terrain data.
    // The Task 04 planar support-plane fallback is not a provider at all.
    virtual bool authoritative() const { return true; }
};
