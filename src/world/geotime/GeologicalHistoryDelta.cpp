#include "src/world/geotime/GeologicalHistoryDelta.hpp"

std::size_t GeologicalHistoryDelta::memoryBytes() const {
    return sizeof(*this) + eventId.capacity() + label.capacity() +
           createdStructureId.capacity();
}
