#include "src/core/animation/AnimationPropertyRegistry.hpp"

#include <algorithm>

AnimationPropertyRegistry::AnimationPropertyRegistry() = default;

void AnimationPropertyRegistry::clear() {
    descriptors_.clear();
}

void AnimationPropertyRegistry::registerProperty(const AnimationPropertyDescriptor& descriptor) {
    if (descriptor.id.empty()) return;
    for (AnimationPropertyDescriptor& existing : descriptors_) {
        if (existing.id == descriptor.id) {
            existing = descriptor;
            return;
        }
    }
    descriptors_.push_back(descriptor);
}

void AnimationPropertyRegistry::removeProperty(const std::string& id) {
    descriptors_.erase(
        std::remove_if(descriptors_.begin(), descriptors_.end(),
                       [&](const AnimationPropertyDescriptor& d) { return d.id == id; }),
        descriptors_.end());
}

const AnimationPropertyDescriptor* AnimationPropertyRegistry::find(const std::string& id) const {
    for (const AnimationPropertyDescriptor& d : descriptors_) {
        if (d.id == id) return &d;
    }
    return nullptr;
}

std::vector<std::string> AnimationPropertyRegistry::categories() const {
    std::vector<std::string> out;
    for (const AnimationPropertyDescriptor& d : descriptors_) {
        if (std::find(out.begin(), out.end(), d.category) == out.end())
            out.push_back(d.category);
    }
    return out;
}

void AnimationPropertyRegistry::registerBuiltins() {
    auto add = [&](const char* id, const char* display, const char* category,
                   AnimationValueType type, InterpolationMode interp,
                   bool range = false, float minV = 0.0f, float maxV = 0.0f,
                   bool supported = true, const char* note = "") {
        AnimationPropertyDescriptor d;
        d.id = id;
        d.displayName = display;
        d.category = category;
        d.type = type;
        d.defaultInterpolation = interp;
        d.hasRange = range;
        d.minValue = minV;
        d.maxValue = maxV;
        d.supported = supported;
        d.note = note;
        registerProperty(d);
    };

    // ── Camera ──────────────────────────────────────────────────────────
    add("camera.position", "Camera Position", "Camera", AnimationValueType::Vec3,
        InterpolationMode::CatmullRom);
    add("camera.rotation", "Camera Rotation", "Camera", AnimationValueType::Quat,
        InterpolationMode::Linear);
    add("camera.target", "Camera Look-At Target", "Camera", AnimationValueType::Vec3,
        InterpolationMode::CatmullRom);
    add("camera.focalLength", "Camera Focal Length (mm)", "Camera", AnimationValueType::Float,
        InterpolationMode::Linear, true, 8.0f, 400.0f, true,
        "Full-frame vertical FOV mapping using the configured sensor height.");
    add("camera.fov", "Camera Field of View (deg)", "Camera", AnimationValueType::Float,
        InterpolationMode::Linear, true, 5.0f, 170.0f);
    add("camera.roll", "Camera Roll (deg)", "Camera", AnimationValueType::Float,
        InterpolationMode::Linear, true, -180.0f, 180.0f);
    add("camera.shake", "Camera Shake Offset", "Camera", AnimationValueType::Vec3,
        InterpolationMode::Linear);

    // ── Lighting / sun / time of day ────────────────────────────────────
    add("sun.direction", "Sun Direction", "Lighting", AnimationValueType::Vec3,
        InterpolationMode::Linear, true, -1.0f, 1.0f);
    add("light.default.direction", "Directional Light Direction", "Lighting",
        AnimationValueType::Vec3, InterpolationMode::Linear, true, -1.0f, 1.0f);
    add("environment.timeOfDay", "Time of Day Preset", "Lighting",
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.0f, 5.0f,
        true, "0 Dawn, 1 Morning, 2 Noon, 3 Afternoon, 4 Sunset, 5 Night");
    add("environment.sunElevation", "Sun Elevation (deg)", "Lighting",
        AnimationValueType::Float, InterpolationMode::Linear, true, -20.0f, 90.0f);
    add("environment.sunAzimuth", "Sun Azimuth (deg)", "Lighting",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 360.0f);
    add("environment.season", "Season", "Lighting", AnimationValueType::Float,
        InterpolationMode::Constant, true, 0.0f, 3.0f);
    add("environment.weatherPreset", "Weather Preset", "Lighting",
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.0f, 6.0f);

    // ── Atmosphere / sky / clouds ───────────────────────────────────────
    add("environment.atmosphere.density", "Fog Density", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 0.01f);
    add("environment.atmosphere.distanceDensity", "Distance Haze", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 0.001f);
    add("environment.atmosphere.color", "Fog Color", "Atmosphere",
        AnimationValueType::Color, InterpolationMode::Linear);
    add("environment.atmosphere.scattering", "Scattering Scale", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);
    add("environment.sky.warmth", "Sky Warmth", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("environment.sky.horizonColor", "Sky Horizon Color", "Atmosphere",
        AnimationValueType::Color, InterpolationMode::Linear);
    add("environment.sky.zenithColor", "Sky Zenith Color", "Atmosphere",
        AnimationValueType::Color, InterpolationMode::Linear);
    add("environment.clouds.coverage", "Cloud Coverage (low)", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("environment.clouds.midCoverage", "Cloud Coverage (mid)", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("environment.clouds.highCoverage", "Cloud Coverage (high)", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("environment.clouds.timeScale", "Cloud Time Scale", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("environment.clouds.windResponse", "Cloud Wind Response", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 10.0f);
    add("environment.clouds.exposure", "Cloud Exposure", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);

    // ── Wind / water / vegetation ───────────────────────────────────────
    add("environment.wind.speed", "Wind Speed Multiplier", "Weather",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 5.0f);
    add("environment.wind.amplitude", "Wind Amplitude", "Weather",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 64.0f);
    add("environment.water.color", "Water Color", "Weather",
        AnimationValueType::Color, InterpolationMode::Linear);
    add("environment.water.waveAmplitude", "Water Wave Amplitude", "Weather",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 64.0f);
    add("environment.water.waveSpeed", "Water Wave Speed", "Weather",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 256.0f);

    // ── Post-processing / renderer settings (existing Settings fields) ──
    add("settings.raycastPixelSize", "Raycast Pixel Size", "Post-processing",
        AnimationValueType::Int, InterpolationMode::Constant, true, 1.0f, 8.0f);
    add("settings.sdfMaxSteps", "SDF Max Steps", "Post-processing",
        AnimationValueType::Int, InterpolationMode::Constant, true, 16.0f, 256.0f);
    add("settings.sdfSmokeSamples", "SDF Smoke Samples", "Post-processing",
        AnimationValueType::Int, InterpolationMode::Constant, true, 4.0f, 12.0f);
    add("settings.shadows", "Shadows Enabled", "Post-processing",
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("settings.reflections", "Reflections Enabled", "Post-processing",
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("settings.refractions", "Refractions Enabled", "Post-processing",
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("settings.clouds", "Clouds Enabled", "Post-processing",
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("settings.vegetation", "Vegetation Enabled", "Post-processing",
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("settings.debugMode", "Debug View Mode", "Post-processing",
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f, 200.0f);
    add("settings.exposure", "Cloud Exposure", "Post-processing",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);
}
