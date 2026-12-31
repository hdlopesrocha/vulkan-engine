#pragma once

#include "src/app/controllers/progressive/ProgressiveSourceIdentityComponents.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveSourceIdentity.hpp"

struct ProgressiveSourceIdentityResult {
    bool ok = false;
    ProgressiveSourceIdentity identity;
    ProgressiveSourceIdentityComponents components;
    const char* error = "";
};
