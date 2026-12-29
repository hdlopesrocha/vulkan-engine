#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"

std::size_t WildlifeRenderSnapshot::memoryBytes() const {
    return sizeof(*this) +
           animals_.capacity() * sizeof(WildlifeRenderAnimal) +
           enabledSpecies_.capacity() * sizeof(std::uint32_t);
}
