#pragma once

#include "src/core/events/Event.hpp"
#include <cstdint>

class LabEntryRemovedEvent : public Event {
public:
    LabEntryRemovedEvent(uint32_t index_) : index(index_) {}

    uint32_t index;
};
