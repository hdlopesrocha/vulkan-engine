#pragma once

#include <string>

enum class OverlayLayerType { Image = 0, Text = 1, Video = 2 };

const char* overlayLayerTypeName(OverlayLayerType type);
bool overlayLayerTypeFromName(const std::string& name, OverlayLayerType& out);
