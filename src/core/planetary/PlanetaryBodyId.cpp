#include "src/core/planetary/PlanetaryBodyId.hpp"

#include <cstring>

const char* planetaryBodyIdName(PlanetaryBodyId id) {
    switch (id) {
        case PlanetaryBodyId::Earth: return "earth";
        case PlanetaryBodyId::Moon: return "moon";
    }
    return "earth";
}

bool planetaryBodyIdFromName(const char* name, PlanetaryBodyId& out) {
    if (!name) return false;
    if (std::strcmp(name, "earth") == 0) { out = PlanetaryBodyId::Earth; return true; }
    if (std::strcmp(name, "moon") == 0) { out = PlanetaryBodyId::Moon; return true; }
    return false;
}
