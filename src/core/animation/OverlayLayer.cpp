#include "src/core/animation/OverlayLayer.hpp"

#include <cmath>

namespace {

bool finite(float v) { return std::isfinite(v); }
bool finite4(const glm::vec4& v) {
    return finite(v.x) && finite(v.y) && finite(v.z) && finite(v.w);
}

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

}  // namespace

bool OverlayLayer::validate(std::string* error) const {
    if (type != OverlayLayerType::Image && type != OverlayLayerType::Text)
        return fail(error, "overlay layer has invalid type");
    if (!finite(opacity) || opacity < 0.0f || opacity > 1.0f)
        return fail(error, "overlay opacity must be in [0,1]");
    if (!finite(x) || !finite(y) || !finite(width) || !finite(height))
        return fail(error, "overlay position/size must be finite");
    if (width < 0.0f || height < 0.0f)
        return fail(error, "overlay width/height must be non-negative");
    if (type == OverlayLayerType::Image) {
        if (imagePath.empty())
            return fail(error, "image overlay requires an imagePath");
    } else {
        if (fontPath.empty())
            return fail(error, "text overlay requires a fontPath");
        if (!finite(fontSize) || fontSize <= 0.0f || fontSize > 4096.0f)
            return fail(error, "text overlay fontSize must be in (0,4096]");
        if (!finite(lineHeight) || lineHeight <= 0.0f || lineHeight > 4096.0f)
            return fail(error, "text overlay lineHeight must be in (0,4096]");
        if (!finite4(color) || color.x < 0.0f || color.x > 1.0f ||
            color.y < 0.0f || color.y > 1.0f || color.z < 0.0f ||
            color.z > 1.0f || color.w < 0.0f || color.w > 1.0f)
            return fail(error, "text overlay color must be in [0,1]");
    }
    return true;
}

std::vector<OverlayLayer> OverlayLayer::brandingDefaults() {
    std::vector<OverlayLayer> layers;
    // 128x128 logo in the bottom-left corner (16 px outer margin).
    OverlayLayer logo;
    logo.id = "branding-logo";
    logo.name = "Logo";
    logo.type = OverlayLayerType::Image;
    logo.enabled = true;
    logo.opacity = 1.0f;
    logo.x = 16.0f;
    logo.y = 16.0f;
    logo.width = 128.0f;
    logo.height = 128.0f;
    logo.imagePath = "assets/branding/logo.png";
    layers.push_back(logo);

    // Two lines of 32 px text (64 px block), vertically centred against the
    // 128 px logo and placed just to its right (12 px gap).
    OverlayLayer credit;
    credit.id = "branding-credit";
    credit.name = "Developed By";
    credit.type = OverlayLayerType::Text;
    credit.enabled = true;
    credit.opacity = 1.0f;
    credit.x = 16.0f + 128.0f + 12.0f;
    credit.y = 16.0f + (128.0f - 64.0f) * 0.5f;
    credit.text = "developed by:\nhdlopesrocha";
    credit.fontPath = "assets/fonts/Rajdhani-SemiBold.ttf";
    credit.fontSize = 32.0f;
    credit.lineHeight = 32.0f;
    credit.color = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
    credit.shadow = true;
    layers.push_back(credit);
    return layers;
}
