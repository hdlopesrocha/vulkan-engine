#include "src/core/animation/OverlayLayerType.hpp"

const char* overlayLayerTypeName(OverlayLayerType type) {
    switch (type) {
        case OverlayLayerType::Image: return "image";
        case OverlayLayerType::Text: return "text";
    }
    return "image";
}

bool overlayLayerTypeFromName(const std::string& name, OverlayLayerType& out) {
    if (name == "image" || name == "Image") {
        out = OverlayLayerType::Image;
        return true;
    }
    if (name == "text" || name == "Text") {
        out = OverlayLayerType::Text;
        return true;
    }
    return false;
}
