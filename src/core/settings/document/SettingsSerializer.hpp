#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/core/types/GraphicsQuality.hpp"

// Complete JSON codec for the runtime `Settings` aggregate used by
// `.vksettings` documents. Every public field of Settings (including the
// nested foliage, procedural-SDF, wind-particle and wind-raymarch blocks) is
// serialized in a deterministic key order. Unknown keys inside the settings
// object are preserved through `extraFields`.
geojson::Value serializeSettings(const Settings& settings);
bool applySettingsJson(const geojson::Value& node, Settings& settings,
                       std::string* error = nullptr,
                       geojson::Value* extraFields = nullptr);
bool validateSettings(const Settings& settings, std::string* error = nullptr);

// Built-in Minimal/Maximum graphics-mode values shared by the profile files
// (`assets/settings/minimal.vksettings` / `maximum.vksettings`) and the
// fallback when those files are unavailable.
void applyBuiltinGraphicsPreset(Settings& settings, GraphicsQuality quality);
