#pragma once

#include <glm/glm.hpp>

#include "src/geometry/sdf/composition/BrushEntry.hpp"

// One brush stamp recorded for undo/replay. Stored by value so the history is
// independent of the live Brush3dManager entries.
namespace app {

struct BrushHistoryEvent {
    BrushEntry entry;
    glm::vec3 sweepStart = glm::vec3(0.0f);
    double timestamp = 0.0;
    glm::vec3 boundsCenter = glm::vec3(0.0f);
    float boundsRadius = 0.0f;
};

} // namespace app
