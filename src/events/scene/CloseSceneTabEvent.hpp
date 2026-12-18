#pragma once

#include "src/core/events/Event.hpp"
#include <cstddef>

class CloseSceneTabEvent : public Event {
public:
    CloseSceneTabEvent(size_t index_) : index(index_) {}

    size_t index;
};
