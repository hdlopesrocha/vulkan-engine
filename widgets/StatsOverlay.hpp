#pragma once

#include "StatsOverlayData.hpp"

namespace app {

// Draws the top-left performance overlay from an app-filled snapshot.
class StatsOverlay {
public:
    void render(const StatsOverlayData& data);
};

} // namespace app
