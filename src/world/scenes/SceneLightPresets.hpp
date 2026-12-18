#pragma once

#include <string>

#include "src/world/lighting/LightCollection.hpp"

namespace scene {

// Replaces a scene's light collection with the authored preset for its type.
// Called when a tab is created or when an in-place generate changes the scene
// type; regeneration of the same type keeps the user's edited lights.
// A loaded .scene bundle (V4) replaces the collection again from its saved
// block, so the preset only supplies the compatibility default for V1-V3 files.
void applySceneLightPreset(lighting::LightCollection& lights,
                           const std::string& typeId);

} // namespace scene
