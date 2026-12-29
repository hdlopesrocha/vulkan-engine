#pragma once

#include <string>

#include "src/world/geotime/GeologicalTimePoint.hpp"

// Named geological epoch/time marker on a timeline. Markers are display and
// navigation metadata; they do not alter simulation events.
struct GeologicalEpochMarker {
    std::string id;
    std::string name;
    GeologicalTimePoint time;
    std::string description;
};
