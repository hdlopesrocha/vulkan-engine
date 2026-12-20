#pragma once

#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"

// Canonical JSON codec for the complete BrushEntry value, including the
// secondary-SDF, two-SDF target and recursive composite brush configuration.
// Used by the animation command log so ApplyBrush can snapshot every parameter
// without depending on live UI state.
geojson::Value brushEntryToJson(const BrushEntry& entry);
bool brushEntryFromJson(const geojson::Value& node, BrushEntry& out,
                        std::string* error = nullptr);
