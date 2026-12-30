#pragma once

#include <cstdint>
#include <string>

#include "src/geometry/octree/residency/ChunkKey.hpp"

// Explicit external-consumer quiescence boundary. In Phase 4 no production GPU
// provider is registered, so page-out is refused. Phase 5 will implement this
// gate for renderer/raymarch/GPU consumers. A gate must only return true when
// no external consumer can still reference live nodes of the chunk.
class ChunkExternalConsumerGate {
public:
    virtual ~ChunkExternalConsumerGate() = default;

    // Called without manager metadata or Octree::treeMutex held. `generation`
    // is the chunk residency generation at page-out reservation time.
    virtual bool acknowledgeQuiescent(const ChunkKey& key,
                                      std::uint64_t generation,
                                      std::string* reason) = 0;
};
