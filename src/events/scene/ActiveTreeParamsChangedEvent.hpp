#pragma once

#include "src/core/events/Event.hpp"
#include "src/world/trees/TreeParameters.hpp"

class ActiveTreeParamsChangedEvent : public Event {
public:
    ActiveTreeParamsChangedEvent(tree::TreeParameters params_) : params(params_) {}

    tree::TreeParameters params;
};
