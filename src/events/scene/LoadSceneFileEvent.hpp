#pragma once

#include "src/core/events/Event.hpp"
#include <string>

class LoadSceneFileEvent : public Event {
public:
    LoadSceneFileEvent(std::string path_) : path(path_) {}

    std::string path;
};
