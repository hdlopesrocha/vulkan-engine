#pragma once

#include "src/core/events/Event.hpp"
#include "src/core/types/TestTextConfig.hpp"

class ActiveTestTextConfigChangedEvent : public Event {
public:
    ActiveTestTextConfigChangedEvent(TestTextConfig config_) : config(config_) {}

    TestTextConfig config;
};
