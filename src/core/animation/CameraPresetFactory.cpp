#include "src/core/animation/CameraPresetFactory.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

namespace {

glm::vec3 forwardOf(const glm::quat& q) {
    return glm::normalize(glm::mat3_cast(q) * glm::vec3(0.0f, 0.0f, -1.0f));
}
glm::vec3 rightOf(const glm::quat& q) {
    return glm::normalize(glm::mat3_cast(q) * glm::vec3(1.0f, 0.0f, 0.0f));
}
glm::vec3 upOf(const glm::quat& q) {
    return glm::normalize(glm::mat3_cast(q) * glm::vec3(0.0f, 1.0f, 0.0f));
}

void clearPresetTracks(AnimationSequence& seq) {
    for (auto it = seq.tracks.begin(); it != seq.tracks.end();) {
        const std::string& id = it->propertyId;
        const bool camera = id.rfind("camera.", 0) == 0;
        const bool env = id == "sun.direction" || id == "environment.timeOfDay" ||
                         id == "environment.sunElevation" ||
                         id == "environment.sunAzimuth";
        if (camera || env) it = seq.tracks.erase(it);
        else ++it;
    }
}

void addVec3Key(AnimationTrack& track, double time, const glm::vec3& v,
                InterpolationMode mode) {
    track.addKeyframe(time, AnimationValue::fromVec3(v), mode);
}

void addQuatKey(AnimationTrack& track, double time, const glm::quat& q,
                InterpolationMode mode) {
    track.addKeyframe(time, AnimationValue::fromQuat(q), mode);
}

void addFloatKey(AnimationTrack& track, double time, float v,
                 InterpolationMode mode) {
    track.addKeyframe(time, AnimationValue::fromFloat(v), mode);
}

}  // namespace

void CameraPresetFactory::apply(AnimationSequence& sequence, CameraPreset preset,
                                const glm::vec3& startPosition,
                                const glm::quat& startOrientation,
                                double durationSeconds, bool replaceExisting) {
    if (durationSeconds > 0.0) sequence.durationSeconds = durationSeconds;
    const double duration = std::max(0.1, sequence.durationSeconds);
    if (replaceExisting) clearPresetTracks(sequence);

    const glm::quat q = glm::normalize(startOrientation);
    const glm::vec3 fwd = forwardOf(q);
    const glm::vec3 right = rightOf(q);
    const glm::vec3 up = upOf(q);
    const float scale = std::max(1.0f, sequence.camera.defaultFocalLengthMm * 4.0f);

    // Create every preset-capable track first (reserve avoids reallocation),
    // then bind references so no ensureTrack() invalidates them.
    try {
        sequence.tracks.reserve(sequence.tracks.size() + 8);
    } catch (...) {
    }
    const char* names[] = {"camera.position", "camera.rotation", "camera.target",
                           "camera.fov", "camera.roll", "environment.sunElevation",
                           "environment.sunAzimuth", "environment.timeOfDay"};
    for (const char* name : names) sequence.ensureTrack(name);
    AnimationTrack& pos = *sequence.findTrack("camera.position");
    pos.defaultInterpolation = InterpolationMode::CatmullRom;
    pos.keyframes.clear();
    AnimationTrack& rot = *sequence.findTrack("camera.rotation");
    rot.keyframes.clear();
    AnimationTrack& targetTrack = *sequence.findTrack("camera.target");
    targetTrack.defaultInterpolation = InterpolationMode::CatmullRom;
    targetTrack.keyframes.clear();
    AnimationTrack& fov = *sequence.findTrack("camera.fov");
    fov.keyframes.clear();
    AnimationTrack& roll = *sequence.findTrack("camera.roll");
    roll.keyframes.clear();
    AnimationTrack& elev = *sequence.findTrack("environment.sunElevation");
    elev.keyframes.clear();
    AnimationTrack& az = *sequence.findTrack("environment.sunAzimuth");
    az.keyframes.clear();
    AnimationTrack& tod = *sequence.findTrack("environment.timeOfDay");
    tod.defaultInterpolation = InterpolationMode::Constant;
    tod.keyframes.clear();

    switch (preset) {
        case CameraPreset::CinematicFlythrough: {
            const int keys = 5;
            for (int i = 0; i < keys; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(keys - 1);
                const double time = duration * t;
                const float side = std::sin(t * 6.2831853f * 0.75f) * scale * 0.35f;
                const float rise = std::sin(t * 3.14159f) * scale * 0.25f;
                const glm::vec3 p = startPosition + fwd * (t * scale * 2.0f) +
                                    right * side + up * rise;
                addVec3Key(pos, time, p, InterpolationMode::CatmullRom);
                addVec3Key(targetTrack, time, p + fwd * scale * 1.5f +
                                    right * side * 0.25f, InterpolationMode::CatmullRom);
            }
            addFloatKey(fov, 0.0, 55.0f, InterpolationMode::Linear);
            addFloatKey(fov, duration, 42.0f, InterpolationMode::Linear);
            sequence.camera.lookAtTargetActive = true;
            break;
        }
        case CameraPreset::Orbit: {
            const glm::vec3 center = startPosition + fwd * scale * 1.2f;
            const glm::vec3 radial = glm::normalize(startPosition - center);
            const float radius = glm::length(startPosition - center);
            const int keys = 8;
            for (int i = 0; i < keys; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(keys - 1);
                const float angle = t * 6.2831853f;
                const glm::vec3 r = glm::angleAxis(angle, up) * radial;
                const glm::vec3 p = center + r * radius;
                addVec3Key(pos, duration * t, p, InterpolationMode::CatmullRom);
                addVec3Key(targetTrack, duration * t, center, InterpolationMode::CatmullRom);
            }
            sequence.camera.lookAtTargetActive = true;
            break;
        }
        case CameraPreset::SlowDolly: {
            addVec3Key(pos, 0.0, startPosition, InterpolationMode::Linear);
            addVec3Key(pos, duration, startPosition + fwd * scale, InterpolationMode::Linear);
            addQuatKey(rot, 0.0, q, InterpolationMode::Linear);
            addQuatKey(rot, duration, q, InterpolationMode::Linear);
            addFloatKey(fov, 0.0, 60.0f, InterpolationMode::Linear);
            addFloatKey(fov, duration, 50.0f, InterpolationMode::Linear);
            break;
        }
        case CameraPreset::LandscapeReveal: {
            const glm::vec3 endPos = startPosition - fwd * scale * 0.4f +
                                     up * scale * 0.55f;
            addVec3Key(pos, 0.0, startPosition, InterpolationMode::Smoothstep);
            addVec3Key(pos, duration, endPos, InterpolationMode::Smoothstep);
            addQuatKey(rot, 0.0, q, InterpolationMode::Linear);
            addQuatKey(rot, duration, q, InterpolationMode::Linear);
            addFloatKey(fov, 0.0, 78.0f, InterpolationMode::Smoothstep);
            addFloatKey(fov, duration, 48.0f, InterpolationMode::Smoothstep);
            break;
        }
        case CameraPreset::ForestFlight: {
            const int keys = 6;
            for (int i = 0; i < keys; ++i) {
                const float t = static_cast<float>(i) / static_cast<float>(keys - 1);
                const float weave = std::sin(t * 6.2831853f * 1.5f) * scale * 0.45f;
                const glm::vec3 p = startPosition + fwd * (t * scale * 3.0f) +
                                    right * weave + up * (std::sin(t * 3.14159f) * 4.0f);
                addVec3Key(pos, duration * t, p, InterpolationMode::CatmullRom);
                addVec3Key(targetTrack, duration * t, p + fwd * scale * 1.2f +
                                    right * std::cos(t * 6.2831853f * 1.5f) * scale * 0.15f,
                           InterpolationMode::CatmullRom);
            }
            sequence.camera.lookAtTargetActive = true;
            addFloatKey(roll, 0.0, 0.0f, InterpolationMode::Smoothstep);
            addFloatKey(roll, duration * 0.5, 6.0f, InterpolationMode::Smoothstep);
            addFloatKey(roll, duration, 0.0f, InterpolationMode::Smoothstep);
            break;
        }
        case CameraPreset::SunriseSunset: {
            addVec3Key(pos, 0.0, startPosition, InterpolationMode::Linear);
            addVec3Key(pos, duration, startPosition + fwd * scale * 0.35f,
                       InterpolationMode::Linear);
            addQuatKey(rot, 0.0, q, InterpolationMode::Linear);
            addQuatKey(rot, duration, q, InterpolationMode::Linear);
            addFloatKey(elev, 0.0, 8.0f, InterpolationMode::Smoothstep);
            addFloatKey(elev, duration * 0.5, 0.0f, InterpolationMode::Smoothstep);
            addFloatKey(elev, duration, 6.0f, InterpolationMode::Smoothstep);
            addFloatKey(az, 0.0, 90.0f, InterpolationMode::Linear);
            addFloatKey(az, duration, 110.0f, InterpolationMode::Linear);
            addFloatKey(tod, 0.0, 4.0f, InterpolationMode::Constant); // Sunset
            addFloatKey(tod, duration, 4.0f, InterpolationMode::Constant);
            break;
        }
        case CameraPreset::CloseUp: {
            addVec3Key(pos, 0.0, startPosition, InterpolationMode::Smoothstep);
            addVec3Key(pos, duration, startPosition + fwd * scale * 0.45f,
                       InterpolationMode::Smoothstep);
            addQuatKey(rot, 0.0, q, InterpolationMode::Linear);
            addQuatKey(rot, duration, q, InterpolationMode::Linear);
            addFloatKey(fov, 0.0, 48.0f, InterpolationMode::Smoothstep);
            addFloatKey(fov, duration, 30.0f, InterpolationMode::Smoothstep);
            break;
        }
        case CameraPreset::WideEstablishingShot: {
            const glm::vec3 high = startPosition + up * scale * 1.2f -
                                   fwd * scale * 0.6f;
            addVec3Key(pos, 0.0, high, InterpolationMode::Smoothstep);
            addVec3Key(pos, duration, high + fwd * scale * 0.5f,
                       InterpolationMode::Smoothstep);
            addQuatKey(rot, 0.0, q, InterpolationMode::Linear);
            addQuatKey(rot, duration, q, InterpolationMode::Linear);
            addFloatKey(fov, 0.0, 85.0f, InterpolationMode::Smoothstep);
            addFloatKey(fov, duration, 75.0f, InterpolationMode::Smoothstep);
            break;
        }
        case CameraPreset::Count:
            break;
    }
    sequence.tracks.erase(
        std::remove_if(sequence.tracks.begin(), sequence.tracks.end(),
                       [](const AnimationTrack& t) {
                           return t.keyframes.empty() && t.modifiers.empty();
                       }),
        sequence.tracks.end());
}
