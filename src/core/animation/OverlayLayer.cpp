#include "src/core/animation/OverlayLayer.hpp"

#include <array>
#include <cctype>
#include <cmath>
#include <string>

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

struct BlendModeKey {
    MaterialBlendMode mode;
    const char* key;
};

// Must stay in MaterialBlendMode enum order.
constexpr std::array<BlendModeKey, 19> kBlendModeKeys{{
    {MaterialBlendMode::Normal, "normal"},
    {MaterialBlendMode::Darken, "darken"},
    {MaterialBlendMode::Multiply, "multiply"},
    {MaterialBlendMode::ColorBurn, "color-burn"},
    {MaterialBlendMode::LinearBurn, "linear-burn"},
    {MaterialBlendMode::DarkerColor, "darker-color"},
    {MaterialBlendMode::Lighten, "lighten"},
    {MaterialBlendMode::Screen, "screen"},
    {MaterialBlendMode::ColorDodge, "color-dodge"},
    {MaterialBlendMode::LighterColor, "lighter-color"},
    {MaterialBlendMode::Overlay, "overlay"},
    {MaterialBlendMode::Difference, "difference"},
    {MaterialBlendMode::Exclusion, "exclusion"},
    {MaterialBlendMode::Subtract, "subtract"},
    {MaterialBlendMode::Divide, "divide"},
    {MaterialBlendMode::Hue, "hue"},
    {MaterialBlendMode::Saturation, "saturation"},
    {MaterialBlendMode::Color, "color"},
    {MaterialBlendMode::Luminosity, "luminosity"},
}};

std::string normalizeBlendModeName(std::string_view name) {
    std::string normalized;
    normalized.reserve(name.size());
    for (const char raw : name) {
        const unsigned char c = static_cast<unsigned char>(raw);
        if (c == ' ' || c == '-' || c == '_' || c == '\t') continue;
        normalized.push_back(static_cast<char>(std::tolower(c)));
    }
    return normalized;
}

}  // namespace

const char* overlayBlendModeName(MaterialBlendMode mode) {
    for (const BlendModeKey& entry : kBlendModeKeys)
        if (entry.mode == mode) return entry.key;
    return "normal";
}

bool tryOverlayBlendModeFromName(std::string_view name, MaterialBlendMode& out) {
    const std::string normalized = normalizeBlendModeName(name);
    for (const BlendModeKey& entry : kBlendModeKeys) {
        if (normalized == normalizeBlendModeName(entry.key) ||
            normalized ==
                normalizeBlendModeName(materialBlendModeName(entry.mode))) {
            out = entry.mode;
            return true;
        }
    }
    return false;
}

MaterialBlendMode overlayBlendModeFromName(std::string_view name) {
    MaterialBlendMode mode = MaterialBlendMode::Normal;
    tryOverlayBlendModeFromName(name, mode);
    return mode;
}

bool OverlayLayer::validate(std::string* error) const {
    if (type != OverlayLayerType::Image && type != OverlayLayerType::Text &&
        type != OverlayLayerType::Video)
        return fail(error, "overlay layer has invalid type");
    if (static_cast<uint32_t>(blendMode) >
        static_cast<uint32_t>(MaterialBlendMode::Luminosity))
        return fail(error, "overlay blendMode is invalid");
    if (!finite(opacity) || opacity < 0.0f || opacity > 1.0f)
        return fail(error, "overlay opacity must be in [0,1]");
    if (!finite(x) || !finite(y) || !finite(width) || !finite(height))
        return fail(error, "overlay position/size must be finite");
    if (width < 0.0f || height < 0.0f)
        return fail(error, "overlay width/height must be non-negative");
    if (!std::isfinite(startTimeSeconds) || startTimeSeconds < 0.0)
        return fail(error, "overlay startTimeSeconds must be finite and non-negative");
    if (!std::isfinite(endTimeSeconds) || endTimeSeconds < -1.0)
        return fail(error, "overlay endTimeSeconds must be finite and >= -1");
    if (endTimeSeconds >= 0.0 && endTimeSeconds <= startTimeSeconds)
        return fail(error, "overlay endTimeSeconds must be greater than startTimeSeconds");
    if (!finite(fadeInSeconds) || fadeInSeconds < 0.0f)
        return fail(error, "overlay fadeInSeconds must be non-negative");
    if (!finite(fadeOutSeconds) || fadeOutSeconds < 0.0f)
        return fail(error, "overlay fadeOutSeconds must be non-negative");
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
    // Animated 3D octree/SDF logo + "developed by" / "hdlopesrocha" banner
    // with a transparent VP9-alpha WebM backdrop, so no chroma key is needed.
    // Screen blending keeps bright banner pixels glowing over the scene
    // without darkening it. The chroma fields stay initialized for optional
    // green-screen footage keying in the editor UI.
    OverlayLayer banner;
    banner.id = "branding-banner";
    banner.name = "Developed By Banner";
    banner.type = OverlayLayerType::Video;
    banner.enabled = true;
    banner.opacity = 1.0f;
    banner.blendMode = MaterialBlendMode::Screen;
    banner.x = 0.0f;
    banner.y = 0.0f;
    banner.width = 0.0f;   // proportional width from height + 1280x720 aspect
    banner.height = 480.0f; // bottom-left 480 px tall banner (853.333 px wide)
    banner.videoPath = "assets/branding/developed-by-banner.webm";
    banner.videoLoop = true;
    banner.videoStartSeconds = 0.0f;
    banner.chromaKey = false;
    banner.chromaKeyColor = glm::vec3(0.0f, 1.0f, 0.0f);
    banner.chromaKeySimilarity = 0.60f;
    banner.chromaKeySmoothness = 0.20f;
    layers.push_back(banner);
    return layers;
}
