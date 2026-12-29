#include "src/world/insects/InsectRenderSnapshot.hpp"

std::size_t InsectRenderSnapshot::memoryBytes() const {
    return sizeof(*this) + items_.capacity() * sizeof(InsectRenderItem) +
           enabledSpecies_.capacity() * sizeof(std::uint32_t);
}
