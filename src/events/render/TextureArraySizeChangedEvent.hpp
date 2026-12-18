#pragma once

#include "src/core/events/Event.hpp"
#include <cstdint>

class TextureArraySizeChangedEvent : public Event {
public:
    TextureArraySizeChangedEvent(uint32_t size_) : size(size_) {}

    uint32_t size;
};
