#pragma once

#include "src/geometry/procedural/ProceduralTextureFamily.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"

// Reusable complete editor for one ProceduralTextureSettings record (all
// identity, colour, structure, imperfection, PBR, large-scale and 3D SDF
// composition fields) drawn as collapsible groups. Used by the Procedural
// Texture Lab's selected-material panel; every edit sets `changed`.
bool drawProceduralSettingsEditor(ProceduralTextureSettings& settings,
                                  ProceduralTextureFamily family,
                                  bool& changed);
