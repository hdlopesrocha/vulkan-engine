#pragma once

#include "src/core/events/Event.hpp"
#include <cstddef>

class SwitchSceneTabEvent : public Event {
public:
    SwitchSceneTabEvent(size_t index_) : index(index_) {}

    size_t index;
};
