#pragma once

#include <string>

#include "src/world/lighting/LightCollection.hpp"

class SceneDocument;

namespace scene {

// Replaces a scene's light collection with the authored lights from its
// `.vkscene` document. The string overload resolves the built-in document
// library by sceneType (falling back to the neutral sun for unknown types);
// runtime benchmark overrides for the Lighting Test profile/count are applied
// after the authored preset and never appended to it.
void applySceneLightPreset(lighting::LightCollection& lights,
                           const std::string& typeId);
void applySceneLightPreset(lighting::LightCollection& lights,
                           const SceneDocument& document);

} // namespace scene
