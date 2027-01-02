#include "src/core/animation/AnimationSequence.hpp"

AnimationSequence::AnimationSequence()
    : overlayLayers(OverlayLayer::brandingDefaults()) {}

AnimationTrack* AnimationSequence::findTrack(const std::string& propertyId) {
    for (AnimationTrack& track : tracks) {
        if (track.propertyId == propertyId) return &track;
    }
    return nullptr;
}

const AnimationTrack* AnimationSequence::findTrack(const std::string& propertyId) const {
    for (const AnimationTrack& track : tracks) {
        if (track.propertyId == propertyId) return &track;
    }
    return nullptr;
}

AnimationTrack& AnimationSequence::ensureTrack(const std::string& propertyId,
                                               InterpolationMode defaultInterpolation) {
    if (AnimationTrack* existing = findTrack(propertyId)) return *existing;
    AnimationTrack track;
    track.propertyId = propertyId;
    track.defaultInterpolation = defaultInterpolation;
    tracks.push_back(std::move(track));
    return tracks.back();
}

bool AnimationSequence::removeTrack(const std::string& propertyId) {
    for (auto it = tracks.begin(); it != tracks.end(); ++it) {
        if (it->propertyId == propertyId) {
            tracks.erase(it);
            return true;
        }
    }
    return false;
}

void AnimationSequence::evaluate(double localTimeSeconds,
                                 std::unordered_map<std::string, AnimationValue>& out) const {
    out.clear();
    for (const AnimationTrack& track : tracks) {
        if (!track.enabled || track.propertyId.empty()) continue;
        AnimationValue value;
        if (track.evaluate(localTimeSeconds, value)) {
            out[track.propertyId] = value;
        }
    }
}

bool AnimationSequence::evaluateTrack(const std::string& propertyId,
                                      double localTimeSeconds,
                                      AnimationValue& out) const {
    const AnimationTrack* track = findTrack(propertyId);
    if (!track) return false;
    return track->evaluate(localTimeSeconds, out);
}

bool AnimationSequence::evaluatePlanetaryTrajectory(
    double localTimeSeconds, const PlanetaryFrameSystem& frames,
    PlanetaryCameraPose& out, const PlanetaryRenderOrigin* renderOrigin) const {
    return planetaryTrajectory.evaluate(localTimeSeconds, frames, out,
                                        renderOrigin);
}
