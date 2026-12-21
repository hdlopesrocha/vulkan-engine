#pragma once

#include <string>

// Kind of one 2D overlay layer drawn on top of rendered animation frames.
enum class OverlayLayerType { Image = 0, Text = 1 };

const char* overlayLayerTypeName(OverlayLayerType type);
bool overlayLayerTypeFromName(const std::string& name, OverlayLayerType& out);
