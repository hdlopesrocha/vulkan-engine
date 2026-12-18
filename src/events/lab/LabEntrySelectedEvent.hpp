#pragma once

#include "src/core/events/Event.hpp"
#include <cstdint>

class LabEntrySelectedEvent : public Event {
public:
    LabEntrySelectedEvent(uint32_t index_) : index(index_) {}

    uint32_t index;
};
