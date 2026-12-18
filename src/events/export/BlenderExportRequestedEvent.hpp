#pragma once

#include "src/core/events/Event.hpp"
#include <string>

class BlenderExportRequestedEvent : public Event {
public:
    BlenderExportRequestedEvent(std::string path_) : path(path_) {}

    std::string path;
};
