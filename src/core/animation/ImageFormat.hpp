#pragma once

#include <string_view>

enum class ImageFormat {
    Png = 0,
    Exr = 1
};

inline const char* imageFormatName(ImageFormat format) {
    switch (format) {
        case ImageFormat::Png: return "png";
        case ImageFormat::Exr: return "exr";
    }
    return "png";
}

inline bool imageFormatFromName(const char* name, ImageFormat& out) {
    if (!name) return false;
    if (std::string_view(name) == "png") { out = ImageFormat::Png; return true; }
    if (std::string_view(name) == "exr") { out = ImageFormat::Exr; return true; }
    return false;
}
