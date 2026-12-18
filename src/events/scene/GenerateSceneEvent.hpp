#pragma once

#include "src/core/events/Event.hpp"
#include <string>
#include "src/world/scenes/LoadOptions.hpp"

class GenerateSceneEvent : public Event {
public:
    GenerateSceneEvent(std::string typeId_, scene::LoadOptions options_) : typeId(typeId_), options(options_) {}

    std::string typeId;
    scene::LoadOptions options;
};
