#include "src/core/animation/AnimationPropertyRegistry.hpp"

#include <algorithm>
#include <cctype>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/FacialAction.hpp"
#include "src/core/character/FacialExpression.hpp"
#include "src/world/characters/CharacterGraspFamily.hpp"
#include "src/world/characters/CharacterInteractionAction.hpp"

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
    add("environment.clouds.densityScale", "Cloud Density Scale", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.1f, 4.0f);

    // ── Earth planetary atmosphere / volumetric clouds (TASK 04) ────────
    add("earth.atmosphere.density", "Earth Atmospheric Density", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f,
        true, "Multiplier on the Earth spherical atmosphere density.");
    add("earth.atmosphere.visibilityKm", "Earth Atmospheric Visibility (km)",
        "Atmosphere", AnimationValueType::Float, InterpolationMode::Linear,
        true, 0.5f, 300.0f, true,
        "Horizontal visibility used for Earth aerosol/haze extinction.");
    add("earth.atmosphere.sunDirection", "Earth Sun Direction", "Atmosphere",
        AnimationValueType::Vec3, InterpolationMode::Linear, true, -1.0f, 1.0f,
        true, "Unit direction toward the sun in the astronomical frame.");
    add("earth.clouds.coverage", "Earth Cloud Coverage Scale", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);
    add("earth.clouds.altitudeMeters", "Earth Cloud Altitude (m)", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f,
        30000.0f, true, "Low cloud-layer base altitude above the reference sphere.");
    add("earth.clouds.density", "Earth Cloud Density", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);
    add("earth.weather.state", "Earth Weather State", "Atmosphere",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 7.0f,
        true, "0 Clear, 1 Thin, 2 Dense, 3 Storm, 4 Rain-bearing, 5 Haze, 6 Sunrise/Sunset, 7 Night.");
    add("earth.camera.altitudeMeters", "Earth Camera Altitude (m)", "Camera",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f,
        40000000.0f, true, "Radial altitude of the camera above the Earth reference sphere.");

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

    // ── Animation Studio effects (bullet/smoke + particle physics) ──────
    add("effects.smoke.enabled", "Smoke/Bullet Cloud Enabled", "Effects",
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("effects.smoke.loopDuration", "Smoke Cycle Duration (s)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 2.0f, 120.0f);
    add("effects.smoke.growthDuration", "Smoke Expansion (s)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.5f, 60.0f);
    add("effects.smoke.scale", "Smoke Scale (m)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 8.0f, 1024.0f);
    add("effects.smoke.density", "Smoke Density", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.05f, 2.0f);
    add("effects.bullet.enabled", "Auto Bullet Animation Enabled", "Effects",
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("effects.bullet.radius", "Bullet Radius (m)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.5f, 100.0f);
    add("effects.bullet.speed", "Bullet Speed (m/s)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 1.0f, 1000.0f);
    add("effects.bullet.length", "Bullet Path Length (m)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 10.0f, 2000.0f);
    add("effects.bullet.angle", "Bullet Launch Angle (deg)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.0f, 360.0f);
    add("effects.bullet.loopDuration", "Bullet Cycle Duration (s)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 1.0f, 60.0f);
    add("effects.particles.enabled", "Particle Physics Enabled", "Effects",
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("effects.particles.count", "Particle Count", "Effects",
        AnimationValueType::Int, InterpolationMode::Constant, true, 1.0f, 8192.0f);
    add("effects.particles.spawnRadius", "Spawn Radius (m)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 16.0f, 512.0f);
    add("effects.particles.spawnHeight", "Spawn Height (m)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 5.0f, 2000.0f);
    add("effects.particles.radius", "Particle Radius (m)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.2f, 8.0f);
    add("effects.particles.resetSeconds", "Reseed Interval (s)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 5.0f, 300.0f);
    add("effects.particles.gravity", "Gravity (m/s^2)", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.0f, 30.0f);
    add("effects.particles.restitution", "Restitution", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.0f, 1.0f);
    add("effects.particles.friction", "Friction", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.0f, 1.0f);
    add("effects.particles.damping", "Damping", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.0f, 1.0f);
    add("effects.particles.ior", "Index of Refraction", "Effects",
        AnimationValueType::Float, InterpolationMode::Constant, true, 1.0f, 2.0f);
    add("effects.particles.solverIterations", "Solver Iterations", "Effects",
        AnimationValueType::Int, InterpolationMode::Constant, true, 1.0f, 8.0f);
    add("effects.particles.substeps", "Simulation Substeps", "Effects",
        AnimationValueType::Int, InterpolationMode::Constant, true, 1.0f, 8.0f);

    // ── Human Character Studio properties (stable semantic ids) ─────────
    const char* characterCategory = "Character";
    add("Character.Root.Position", "Root Position", characterCategory,
        AnimationValueType::Vec3, InterpolationMode::Linear);
    add("Character.Root.Rotation", "Root Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.Pelvis.Rotation", "Pelvis Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.Pelvis.VerticalOffset", "Pelvis Vertical Offset (m)",
        characterCategory, AnimationValueType::Float,
        InterpolationMode::Linear, true, -0.25f, 0.15f);
    add("Character.Spine.Rotation", "Spine Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.Chest.Rotation", "Chest Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.Neck.Rotation", "Neck Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.Head.Rotation", "Head Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftHip.Rotation", "Left Hip Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftKnee.Rotation", "Left Knee Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftAnkle.Rotation", "Left Ankle Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.RightHip.Rotation", "Right Hip Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.RightKnee.Rotation", "Right Knee Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.RightAnkle.Rotation", "Right Ankle Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftShoulder.Rotation", "Left Shoulder Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftElbow.Rotation", "Left Elbow Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftWrist.Rotation", "Left Wrist Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.RightShoulder.Rotation", "Right Shoulder Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.RightElbow.Rotation", "Right Elbow Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.RightWrist.Rotation", "Right Wrist Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.Body.Breathing", "Breathing", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.LeftShoulder.Abduction", "Left Shoulder Abduction",
        characterCategory, AnimationValueType::Float, InterpolationMode::Linear,
        true, -1.5f, 1.5f);
    add("Character.RightShoulder.Abduction", "Right Shoulder Abduction",
        characterCategory, AnimationValueType::Float, InterpolationMode::Linear,
        true, -1.5f, 1.5f);
    add("Character.Body.Heartbeat", "Heartbeat Amplitude", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.Body.BreathRate", "Breathing Rate (Hz)", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.02f, 2.0f);
    add("Character.Body.PosturalSway", "Postural Sway Amplitude",
        characterCategory, AnimationValueType::Float, InterpolationMode::Linear,
        true, 0.0f, 1.0f);
    add("Character.Body.Fat", "Overall Body Fat", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.Body.SubcutaneousFat", "Subcutaneous Fat", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.Body.VisceralFat", "Visceral Fat", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.Body.MuscleVolume", "Muscle Volume Scale", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.45f, 1.85f);
    add("Character.Body.Height", "Body Height (m)", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 1.35f, 2.15f);
    add("Character.Body.ShoulderWidth", "Shoulder Width (m)", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.28f, 0.58f);
    add("Character.Body.ChestWidth", "Chest Width (m)", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.20f, 0.48f);
    add("Character.Body.WaistWidth", "Waist Width (m)", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.18f, 0.52f);
    add("Character.Body.HipWidth", "Hip Width (m)", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.22f, 0.52f);
    add("Character.Body.Asymmetry", "Body Asymmetry", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, -1.0f, 1.0f);
    add("Character.Locomotion.Enabled", "Locomotion Enabled",
        characterCategory, AnimationValueType::Bool,
        InterpolationMode::Constant);
    add("Character.Locomotion.Paused", "Locomotion Paused",
        characterCategory, AnimationValueType::Bool,
        InterpolationMode::Constant);
    add("Character.Locomotion.ForwardSpeed", "Forward Speed (m/s)",
        characterCategory, AnimationValueType::Float,
        InterpolationMode::Linear, true, -6.5f, 6.5f);
    add("Character.Locomotion.StrafeSpeed", "Strafe Speed (m/s)",
        characterCategory, AnimationValueType::Float,
        InterpolationMode::Linear, true, -4.0f, 4.0f);
    add("Character.Locomotion.TurnRate", "Turn Rate (deg/s)",
        characterCategory, AnimationValueType::Float,
        InterpolationMode::Linear, true, -360.0f, 360.0f);
    add("Character.Locomotion.Run", "Run Requested", characterCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("Character.Locomotion.Sit", "Sit Amount", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.Locomotion.Squat", "Squat Amount", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.Locomotion.Kneel", "Kneel Amount", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.Locomotion.WeightShift", "Weight Shift", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, -1.0f, 1.0f);
    add("Character.Locomotion.SingleLeg", "Single-Leg Balance",
        characterCategory, AnimationValueType::Float, InterpolationMode::Linear,
        true, 0.0f, 1.0f);
    add("Character.Locomotion.SingleLegSupportLeft",
        "Single-Leg Support Left", characterCategory, AnimationValueType::Bool,
        InterpolationMode::Constant);
    add("Character.Locomotion.Gesture", "Locomotion Gesture",
        characterCategory, AnimationValueType::Int, InterpolationMode::Constant,
        true, 0.0f, 6.0f);
    add("Character.Locomotion.GestureWeight", "Gesture Weight",
        characterCategory, AnimationValueType::Float,
        InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.Locomotion.HasReachTarget", "Has Object Reach Target",
        characterCategory, AnimationValueType::Bool,
        InterpolationMode::Constant);
    add("Character.Locomotion.ReachTarget", "Object Reach Target (m)",
        characterCategory, AnimationValueType::Vec3,
        InterpolationMode::Linear);
    add("Character.Interaction.Enabled", "Interaction Enabled",
        characterCategory, AnimationValueType::Bool,
        InterpolationMode::Constant);
    add("Character.Interaction.Paused", "Interaction Paused",
        characterCategory, AnimationValueType::Bool,
        InterpolationMode::Constant);
    add("Character.Interaction.TargetObjectId", "Interaction Target Object Id",
        characterCategory, AnimationValueType::Int,
        InterpolationMode::Constant, true, 0.0f, 4294967295.0f);
    add("Character.Interaction.LeftObjectId", "Interaction Left Object Id",
        characterCategory, AnimationValueType::Int,
        InterpolationMode::Constant, true, 0.0f, 4294967295.0f);
    add("Character.Interaction.RightObjectId", "Interaction Right Object Id",
        characterCategory, AnimationValueType::Int,
        InterpolationMode::Constant, true, 0.0f, 4294967295.0f);
    add("Character.Interaction.UseLeftHand", "Interaction Use Left Hand",
        characterCategory, AnimationValueType::Bool,
        InterpolationMode::Constant);
    add("Character.Interaction.UseRightHand", "Interaction Use Right Hand",
        characterCategory, AnimationValueType::Bool,
        InterpolationMode::Constant);
    add("Character.Interaction.TwoHanded", "Interaction Two Handed",
        characterCategory, AnimationValueType::Bool,
        InterpolationMode::Constant);
    add("Character.Interaction.GraspFamily", "Interaction Grasp Family",
        characterCategory, AnimationValueType::Int,
        InterpolationMode::Constant, true, 0.0f,
        static_cast<float>(kCharacterGraspFamilyCount - 1));
    add("Character.Interaction.Action", "Interaction Action",
        characterCategory, AnimationValueType::Int,
        InterpolationMode::Constant, true, 0.0f,
        static_cast<float>(kCharacterInteractionActionCount - 1));
    add("Character.Interaction.ContactActive", "Interaction Contact Active",
        characterCategory, AnimationValueType::Bool,
        InterpolationMode::Constant);
    add("Character.Interaction.GraspActive", "Interaction Grasp Active",
        characterCategory, AnimationValueType::Bool,
        InterpolationMode::Constant);
    add("Character.Interaction.ReleaseRequested",
        "Interaction Release Requested", characterCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("Character.Interaction.HasReachTarget",
        "Interaction Has Reach Target", characterCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("Character.Interaction.ReachTarget",
        "Interaction Reach Target (m)", characterCategory,
        AnimationValueType::Vec3, InterpolationMode::Linear);
    add("Character.Interaction.InteractionStrength",
        "Interaction Strength Multiplier", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.2f,
        2.0f);
    add("Character.Interaction.ObjectMassScale",
        "Interaction Object Mass Scale", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.1f,
        5.0f);
    add("Character.Interaction.EnvironmentalContact",
        "Interaction Environmental Contact", characterCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("Character.Interaction.EnvironmentalObjectId",
        "Interaction Environmental Object Id", characterCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f,
        4294967295.0f);
    add("Character.Interaction.HeldObjectId",
        "Interaction Held Object Id", characterCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f,
        4294967295.0f);
    add("Character.Interaction.GraspStable",
        "Interaction Grasp Stable", characterCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("Character.Interaction.LoadKg", "Interaction Load (kg)",
        characterCategory, AnimationValueType::Float,
        InterpolationMode::Linear, true, 0.0f, 500.0f);
    add("Character.Interaction.BalanceMargin",
        "Interaction Balance Margin (m)", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, -1.0f,
        1.0f);
    add("Character.Interaction.ContactCount",
        "Interaction Contact Count", characterCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f,
        1000.0f);
    add("Character.Interaction.ReachErrorLeft",
        "Interaction Reach Error Left (m)", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f,
        10.0f);
    add("Character.Interaction.ReachErrorRight",
        "Interaction Reach Error Right (m)", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f,
        10.0f);
    add("Character.Face.Jaw.Open", "Jaw Open", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.Face.LeftEye.Blink", "Left Eye Blink", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.Face.RightEye.Blink", "Right Eye Blink", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("Character.Face.Gaze.Yaw", "Gaze Yaw (deg)", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, -45.0f, 45.0f);
    add("Character.Face.Gaze.Pitch", "Gaze Pitch (deg)", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, -35.0f, 35.0f);
    const auto pascalKey = [](const char* key) {
        std::string out;
        bool upperNext = true;
        for (const char* c = key; c && *c; ++c) {
            if (*c == '-' || *c == '_' || *c == ' ') {
                upperNext = true;
                continue;
            }
            const unsigned char uc = static_cast<unsigned char>(*c);
            out.push_back(static_cast<char>(upperNext
                ? std::toupper(uc) : std::tolower(uc)));
            upperNext = false;
        }
        return out;
    };
    for (size_t i = 0; i < kFacialExpressionCount; ++i) {
        const auto expression = static_cast<FacialExpression>(i);
        if (expression == FacialExpression::Neutral) continue;
        const std::string name = pascalKey(facialExpressionKey(expression));
        const std::string id = std::string("Character.Face.Expression.") + name;
        const std::string display = name + " Expression";
        add(id.c_str(), display.c_str(), characterCategory,
            AnimationValueType::Float, InterpolationMode::Linear, true,
            0.0f, 1.0f);
    }
    for (size_t i = 0; i < kFacialActionCount; ++i) {
        const auto action = static_cast<FacialAction>(i);
        const std::string name = pascalKey(facialActionKey(action));
        const std::string id = std::string("Character.Face.Action.") + name;
        const std::string display = std::string(facialActionDisplayName(action)) +
                                    " Action";
        add(id.c_str(), display.c_str(), characterCategory,
            AnimationValueType::Float, InterpolationMode::Linear, true,
            0.0f, 1.0f);
    }
    for (const char* side : {"Left", "Right"}) {
        const std::string prefix = std::string("Character.") + side + "Hand.";
        const std::string thumbId = prefix + "ThumbOpposition";
        add(thumbId.c_str(), (std::string(side) + " Thumb Opposition").c_str(),
            characterCategory, AnimationValueType::Float,
            InterpolationMode::Linear, true, 0.0f, 1.0f);
        const std::string tendonVisibility = prefix + "TendonVisibility";
        add(tendonVisibility.c_str(),
            (std::string(side) + " Hand Tendon Visibility").c_str(),
            characterCategory, AnimationValueType::Float,
            InterpolationMode::Linear, true, 0.0f, 1.0f);
        for (const char* gesture : {"Open", "Fist", "Point", "Pinch", "Grip"}) {
            const std::string id = prefix + "Gesture." + gesture;
            const std::string display = std::string(side) + " Hand " +
                gesture + " Weight";
            add(id.c_str(), display.c_str(), characterCategory,
                AnimationValueType::Float, InterpolationMode::Linear, true,
                0.0f, 1.0f);
        }
        const std::string toeCurl = std::string("Character.") + side +
            "Foot.ToeCurl";
        add(toeCurl.c_str(), (std::string(side) + " Foot Toe Curl").c_str(),
            characterCategory, AnimationValueType::Float,
            InterpolationMode::Linear, true, -0.15f, 1.15f);
        const std::string arch = std::string("Character.") + side + "Foot.Arch";
        add(arch.c_str(), (std::string(side) + " Foot Arch").c_str(),
            characterCategory, AnimationValueType::Float,
            InterpolationMode::Linear, true, 0.0f, 1.0f);
    }
    const char* postures[] = {"ForwardHead", "RoundedShoulders", "Kyphosis",
                              "Lordosis", "PelvicTilt", "KneeValgus",
                              "FootRotation"};
    for (const char* posture : postures) {
        const std::string id = std::string("Character.Posture.") + posture;
        add(id.c_str(), posture, characterCategory, AnimationValueType::Float,
            InterpolationMode::Linear, true, -45.0f, 45.0f);
    }
    add("Character.Mandible.Rotation", "Mandible Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftClavicle.Rotation", "Left Clavicle Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.RightClavicle.Rotation", "Right Clavicle Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftScapula.Rotation", "Left Scapula Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.RightScapula.Rotation", "Right Scapula Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.Lumbar1.Rotation", "Lumbar 1 Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.Thoracic1.Rotation", "Thoracic 1 Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.Cervical1.Rotation", "Cervical 1 Rotation", characterCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftThumbProximal.Rotation", "Left Thumb Proximal Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftIndexProximal.Rotation", "Left Index Proximal Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftMiddleProximal.Rotation", "Left Middle Proximal Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.RightIndexProximal.Rotation", "Right Index Proximal Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftHalluxProximal.Rotation", "Left Hallux Proximal Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    add("Character.LeftToe2Proximal.Rotation", "Left Toe 2 Proximal Rotation",
        characterCategory, AnimationValueType::Quat, InterpolationMode::Linear);
    // Every remaining articulated skeleton bone gets its stable
    // Character.<CompactDisplayName>.Rotation channel. This matches
    // HumanCharacterStudioController::boneForPropertySuffix() and the walk
    // project's generated key/finger/toe/spine tracks; Root keeps its separate
    // Character.Root.Rotation channel.
    auto compactBoneName = [](CharacterBoneId bone) {
        std::string compact;
        for (const char* p = characterBoneDisplayName(bone); p && *p; ++p) {
            if (*p != ' ' && *p != '_' && *p != '-') compact.push_back(*p);
        }
        return compact;
    };
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto bone = static_cast<CharacterBoneId>(i);
        if (bone == CharacterBoneId::Root) continue;
        const std::string id =
            std::string("Character.") + compactBoneName(bone) + ".Rotation";
        if (find(id) != nullptr) continue;
        const std::string display =
            std::string(characterBoneDisplayName(bone)) + " Rotation";
        add(id.c_str(), display.c_str(), characterCategory,
            AnimationValueType::Quat, InterpolationMode::Linear);
    }
    add("Character.Muscles.BicepsLeft.Activation", "Left Biceps Activation",
        characterCategory, AnimationValueType::Float, InterpolationMode::Linear,
        true, 0.0f, 1.0f);
    add("Character.Muscles.QuadricepsLeft.Activation",
        "Left Quadriceps Activation", characterCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    const char* muscleAliases[] = {
        "BicepsRight", "TricepsLeft", "TricepsRight", "DeltoidLeft",
        "DeltoidRight", "QuadricepsRight", "HamstringsLeft", "HamstringsRight",
        "GastrocnemiusLeft", "GastrocnemiusRight", "SoleusLeft", "SoleusRight",
        "GluteusLeft", "GluteusRight", "RectusAbdominis", "ErectorSpinae",
        "Trapezius", "LatissimusDorsi", "PectoralisMajor", "Diaphragm",
        "ThenarLeft", "ThenarRight", "FacialFrontalis",
        "FacialOrbicularisOculi", "FacialZygomaticus", "FacialMasseter",
        "FacialOrbicularisOris"};
    for (const char* alias : muscleAliases) {
        const std::string id = std::string("Character.Muscles.") + alias +
                               ".Activation";
        const std::string display = std::string(alias) + " Activation";
        add(id.c_str(), display.c_str(), characterCategory,
            AnimationValueType::Float, InterpolationMode::Linear, true,
            0.0f, 1.0f);
    }

    // ── Matrix Digital Rain Sphere (logical scene/effect controls) ───────
    const char* matrixCategory = "Matrix Sphere";
    add("matrixSphere.sphereRadius", "Sphere Radius (m)", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.25f, 8.0f);
    add("matrixSphere.sphereTransparency", "Shell Transparency", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("matrixSphere.sphereEmissionIntensity", "Shell Emission Intensity", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 8.0f);
    add("matrixSphere.sphereEmissionColor", "Shell Emission Colour", matrixCategory,
        AnimationValueType::Color, InterpolationMode::Linear);
    add("matrixSphere.sphereRimIntensity", "Shell Rim Intensity", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);
    add("matrixSphere.sphereInternalIllumination", "Sphere Internal Illumination", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 8.0f);
    add("matrixSphere.sphereColor", "Shell Base Colour", matrixCategory,
        AnimationValueType::Color, InterpolationMode::Linear);

    add("matrixSphere.rainDepthDistribution", "Rain Depth Distribution", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("matrixSphere.rainDensity", "Rain Volume Density", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.05f, 2.0f);
    add("matrixSphere.rainStreamCount", "Rain Stream Count", matrixCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 1.0f, 512.0f);
    add("matrixSphere.rainCharsPerStream", "Chars Per Stream", matrixCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 1.0f, 64.0f);
    add("matrixSphere.rainSpeed", "Rain Speed (m/s)", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.05f, 8.0f);
    add("matrixSphere.rainSpeedVariation", "Rain Speed Variation", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("matrixSphere.rainStreamLength", "Rain Stream Length (m)", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.25f, 12.0f);
    add("matrixSphere.rainChangeInterval", "Glyph Change Interval (s)", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Constant, true, 0.10f, 0.18f);
    add("matrixSphere.rainGlyphSize", "Glyph Size (m)", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.025f, 0.5f);
    add("matrixSphere.rainBrightness", "Glyph Brightness", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 8.0f);
    add("matrixSphere.rainSeed", "Rain Deterministic Seed", matrixCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f, 2147483647.0f);
    add("matrixSphere.rainTrailIntensity", "Rain Trail Intensity", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 2.0f);

    add("matrixSphere.glyphShadowsEnabled", "Glyph Shadows Enabled", matrixCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("matrixSphere.glyphShadowIntensity", "Glyph Shadow Intensity", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);
    add("matrixSphere.glyphShadowSoftness", "Glyph Shadow Softness", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);
    add("matrixSphere.glyphShadowBias", "Glyph Shadow Bias", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 0.1f);
    add("matrixSphere.glyphShadowResolution", "Glyph Shadow Resolution", matrixCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 64.0f, 2048.0f);
    add("matrixSphere.glyphShadowOpacity", "Glyph Shadow Opacity", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("matrixSphere.glyphShadowDistance", "Glyph Shadow Distance (m)", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.05f, 32.0f);
    add("matrixSphere.glyphShadowReceiverStrength", "Glyph Shadow Receiver Strength", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);
    add("matrixSphere.glyphShadowOnShell", "Glyph Shadows On Shell", matrixCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("matrixSphere.glyphShadowBetweenSymbols", "Glyph Shadows Between Symbols", matrixCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);

    add("matrixSphere.lensFlareEnabled", "Lens Flare Enabled", matrixCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("matrixSphere.lensFlareIntensity", "Lens Flare Intensity", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 6.0f);
    add("matrixSphere.lensFlareThreshold", "Lens Flare Threshold", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("matrixSphere.lensFlareHaloRadius", "Lens Flare Halo Radius", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.01f, 1.0f);
    add("matrixSphere.lensFlareStreakIntensity", "Lens Flare Streak Intensity", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);
    add("matrixSphere.lensFlareStreakLength", "Lens Flare Streak Length", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.02f, 2.0f);
    add("matrixSphere.lensFlareGhostIntensity", "Lens Flare Ghost Intensity", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);
    add("matrixSphere.lensFlareGhostCount", "Lens Flare Ghost Count", matrixCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f, 8.0f);
    add("matrixSphere.lensFlareChromaticStrength", "Lens Flare Chromatic Strength", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 2.0f);
    add("matrixSphere.lensFlareStarburstIntensity", "Lens Flare Starburst Intensity", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4.0f);
    add("matrixSphere.lensFlareOcclusionStrength", "Lens Flare Occlusion Strength", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);

    add("matrixSphere.cameraDistance", "Matrix Camera Distance", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 2.0f, 64.0f);
    add("matrixSphere.cameraOrbitDegrees", "Matrix Camera Orbit (deg)", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 90.0f);
    add("matrixSphere.cameraPushIn", "Matrix Camera Push-In (m)", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 8.0f);
    add("matrixSphere.cameraFovDegrees", "Matrix Camera FOV (deg)", matrixCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 10.0f, 120.0f);

    // ── SDF wall destruction (per-sequence physics/fracture controls) ───
    add("destruction.enabled", "Wall Destruction Enabled", "SDF Destruction",
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("destruction.gravity", "Gravity (m/s^2)", "SDF Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 50.0f);
    add("destruction.solverIterations", "Solver Iterations", "SDF Destruction",
        AnimationValueType::Int, InterpolationMode::Constant, true, 1.0f, 32.0f);
    add("destruction.restitution", "Restitution", "SDF Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("destruction.staticFriction", "Static Friction", "SDF Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.5f);
    add("destruction.dynamicFriction", "Dynamic Friction", "SDF Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.5f);
    add("destruction.seedCount", "Voronoi Seed Count", "SDF Destruction",
        AnimationValueType::Int, InterpolationMode::Constant, true, 4.0f, 128.0f);
    add("destruction.randomSeed", "Fracture Random Seed", "SDF Destruction",
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f, 4294967295.0f);
    add("destruction.impactFraction", "Impact Momentum Transfer", "SDF Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 2.0f);
    add("destruction.affectedWidth", "Fracture Width (m)", "SDF Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.2f, 20.0f);
    add("destruction.affectedHeight", "Fracture Height (m)", "SDF Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.2f, 12.0f);
    add("destruction.dustIntensity", "Dust Intensity", "SDF Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 2.0f);
    add("destruction.debrisAmount", "Secondary Debris", "SDF Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 2.0f);
    add("destruction.sphereRadius", "Projectile Radius (m)", "SDF Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.03f, 1.0f);
    add("destruction.sphereSpeed", "Projectile Forward Speed (m/s)", "SDF Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 60.0f);

    // ── Individual-brick masonry destruction (Real Brick Wall film) ─────
    add("masonry.enabled", "Real Brick Destruction Enabled", "Real Brick Destruction",
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("masonry.gravity", "Gravity (m/s^2)", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 50.0f);
    add("masonry.solverIterations", "Solver Iterations", "Real Brick Destruction",
        AnimationValueType::Int, InterpolationMode::Constant, true, 1.0f, 32.0f);
    add("masonry.restitution", "Restitution", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("masonry.staticFriction", "Static Friction", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.5f);
    add("masonry.dynamicFriction", "Dynamic Friction", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.5f);
    add("masonry.mortarStrength", "Mortar Strength", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.05f, 4.0f);
    add("masonry.directImpactRadius", "Direct Impact Radius (m)", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.1f, 3.0f);
    add("masonry.damageRadius", "Mortar Damage Radius (m)", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.1f, 8.0f);
    add("masonry.crackSpeed", "Crack Front Speed (m/s)", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.05f, 8.0f);
    add("masonry.supportDelay", "Support-Loss Delay (s)", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.02f, 3.0f);
    add("masonry.neighborLoad", "Neighbour Load Transfer", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 2.0f);
    add("masonry.bondFailureLoad", "Bond Failure Load", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.1f, 4.0f);
    add("masonry.randomSeed", "Structure Random Seed", "Real Brick Destruction",
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f, 4294967295.0f);
    add("masonry.sphereRadius", "Projectile Radius (m)", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.05f, 2.0f);
    add("masonry.sphereSpeed", "Projectile Approach Speed (m/s)", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 60.0f);
    add("masonry.dustIntensity", "Dust Intensity", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 2.0f);
    add("masonry.debrisAmount", "Debris Amount", "Real Brick Destruction",
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 2.0f);
    // ── Live brush preview ────────────────────────────────────────────────
    // These properties drive the engine's real SDF brush preview (BrushEntry
    // in MyApp::brushManager) before the corresponding ApplyBrush command
    // lands. Values map one-to-one onto BrushEntry fields; the preview itself
    // is rendered by the existing BrushSdfRenderer/PostProcess pass.
    const char* brushCategory = "Brush Preview";
    add("brush.preview.enabled", "Preview Enabled", brushCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("brush.preview.position", "Preview Position", brushCategory,
        AnimationValueType::Vec3, InterpolationMode::Linear);
    add("brush.preview.rotation", "Preview Rotation", brushCategory,
        AnimationValueType::Quat, InterpolationMode::Linear);
    add("brush.preview.scale", "Preview Scale", brushCategory,
        AnimationValueType::Vec3, InterpolationMode::Linear);
    add("brush.preview.sdfType", "Preview SDF Type", brushCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f, 12.0f);
    add("brush.preview.brushMode", "Preview Operation", brushCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f, 2.0f);
    add("brush.preview.materialIndex", "Preview Material", brushCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f, 112.0f);
    add("brush.preview.opacity", "Preview Opacity", brushCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("brush.preview.hsv", "Preview HSV", brushCategory,
        AnimationValueType::Vec3, InterpolationMode::Linear);
    add("brush.preview.minSize", "Preview Min Size", brushCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.05f, 4096.0f);
    add("brush.preview.useEffect", "Preview Effect Enabled", brushCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("brush.preview.effectType", "Preview Effect Type", brushCategory,
        AnimationValueType::Int, InterpolationMode::Constant, true, 0.0f, 5.0f);
    add("brush.preview.effectAmplitude", "Preview Effect Amplitude", brushCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 4096.0f);
    add("brush.preview.effectFrequency", "Preview Effect Frequency", brushCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0001f, 1.0f);
    add("brush.preview.effectThreshold", "Preview Effect Threshold", brushCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 0.0f, 1.0f);
    add("brush.preview.effectCellSize", "Preview Effect Cell Size", brushCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, 1.0f, 4096.0f);
    add("brush.preview.effectContrast", "Preview Effect Contrast", brushCategory,
        AnimationValueType::Float, InterpolationMode::Linear, true, -4.0f, 4.0f);
    add("brush.preview.sweep", "Preview Sweep Mode", brushCategory,
        AnimationValueType::Bool, InterpolationMode::Constant);
    add("brush.preview.sweepStart", "Preview Sweep Start", brushCategory,
        AnimationValueType::Vec3, InterpolationMode::Linear);


}
