#pragma once

#include <cstdint>

namespace streaming {

// Which subsystem produced a given upload. Keeping categories separate lets
// solid / water meshes be generated and streamed fully in parallel.
enum class StreamCategory : uint8_t {
    Solid = 0,
    Water = 1,
    Count = 2
};

} // namespace streaming
