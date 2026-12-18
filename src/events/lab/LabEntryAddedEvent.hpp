#pragma once

#include "src/core/events/Event.hpp"
#include <cstdint>

class LabEntryAddedEvent : public Event {
public:
    LabEntryAddedEvent(uint32_t baseMaterial_) : baseMaterial(baseMaterial_) {}

    uint32_t baseMaterial;
};
