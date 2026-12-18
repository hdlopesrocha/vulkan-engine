#pragma once

#include <vector>

#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/world/vegetation/ForestConfiguration.hpp"
#include "src/world/vegetation/MaterialVegetationRules.hpp"

// Default material-to-vegetation rules for the built-in Material Groups. This
// is authored configuration, not engine logic: every entry can be replaced at
// runtime without touching the distribution system.
std::vector<MaterialVegetationRules> buildSceneVegetationRules(
    const MaterialMixLibrary& library);

// The four forest archetypes exposed for tests and the settings UI. Each is a
// fully editable ForestConfiguration; they are starting points, not fixed
// presets.
std::vector<ForestConfiguration> sceneForestConfigurations();
