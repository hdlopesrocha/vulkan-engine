#pragma once

#include "src/world/layers/Layer.hpp"

// One Lisbon landmark layer entry (id + layer name) used when a fresh local
// scene needs its landmark layers appended before the forest roots.
struct LandmarkLayer {
    Layer::Id id;
    const char* name;
};
