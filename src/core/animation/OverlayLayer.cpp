#include "src/core/animation/OverlayLayer.hpp"

#include <cmath>

namespace {

bool finite(float v) { return std::isfinite(v); }
bool finite4(const glm::vec4& v) {
    return finite(v.x) && finite(v.y) && finite(v.z) && finite(v.w);
}
bool finite3(const glm::vec3& v) {
    return finite(v.x) && finite(v.y) && finite(v.z);
}

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

}  // namespace

bool OverlayLayer::validate(std::string* error) const {
    if (type != OverlayLayerType::Image && type != OverlayLayerType::Text &&
        type != OverlayLayerType::Video)
        return fail(error, "overlay layer has invalid type");
    if (!finite(opacity) || opacity < 0.0f || opacity > 1.0f)
        return fail(error, "overlay opacity must be in [0,1]");
    if (!finite(x) || !finite(y) || !finite(width) || !finite(height))
        return fail(error, "overlay position/size must be finite");
    if (width < 0.0f || height < 0.0f)
        return fail(error, "overlay width/height must be non-negative");
    if (!finite3(chromaKeyColor) || chromaKeyColor.x < 0.0f ||
        chromaKeyColor.x > 1.0f || chromaKeyColor.y < 0.0f ||
        chromaKeyColor.y > 1.0f || chromaKeyColor.z < 0.0f ||
        chromaKeyColor.z > 1.0f)
        return fail(error, "overlay chromaKeyColor must be in [0,1]");
    if (!finite(chromaKeySimilarity) || chromaKeySimilarity < 0.0f ||
        chromaKeySimilarity > 1.0f)
        return fail(error, "overlay chromaKeySimilarity must be in [0,1]");
    if (!finite(chromaKeySmoothness) || chromaKeySmoothness < 0.0f ||
        chromaKeySmoothness > 1.0f)
        return fail(error, "overlay chromaKeySmoothness must be in [0,1]");
    if (type == OverlayLayerType::Image) {
        if (imagePath.empty())
            return fail(error, "image overlay requires an imagePath");
    } else if (type == OverlayLayerType::Video) {
        if (videoPath.empty())
            return fail(error, "video overlay requires a videoPath");
        if (!finite(videoStartSeconds) || videoStartSeconds < 0.0f ||
            videoStartSeconds > 86400.0f)
            return fail(error, "video overlay videoStartSeconds must be in [0,86400]");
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
    // Animated 3D octree/SDF logo + "developed by" / "hdlopesrocha" banner on a
    // green screen; the chroma key removes the backdrop in final exports.
    OverlayLayer banner;
    banner.id = "branding-banner";
    banner.name = "Developed By Banner";
    banner.type = OverlayLayerType::Video;
    banner.enabled = true;
    banner.opacity = 1.0f;
    banner.x = 0.0f;
    banner.y = 0.0f;
    banner.width = 0.0f;   // proportional width from height + 1280x720 aspect
    banner.height = 480.0f; // bottom-left 480 px tall banner (853.333 px wide)
    banner.videoPath = "assets/branding/developed-by-banner.mp4";
    banner.videoLoop = true;
    banner.videoStartSeconds = 0.0f;
    banner.chromaKey = true;
    banner.chromaKeyColor = glm::vec3(0.0f, 1.0f, 0.0f);
    banner.chromaKeySimilarity = 0.60f;
    banner.chromaKeySmoothness = 0.20f;
    layers.push_back(banner);
    return layers;
}
