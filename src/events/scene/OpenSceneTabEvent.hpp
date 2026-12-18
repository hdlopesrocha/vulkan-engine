#pragma once

#include "src/core/events/Event.hpp"
#include <string>
#include "src/world/scenes/LoadOptions.hpp"

class OpenSceneTabEvent : public Event {
public:
    OpenSceneTabEvent(std::string typeId_, scene::LoadOptions options_, bool generate_) : typeId(typeId_), options(options_), generate(generate_) {}

    std::string typeId;
    scene::LoadOptions options;
    bool generate;
};
