#include "src/core/character/PosePreset.hpp"

#include <cstring>

const char* posePresetKey(PosePreset preset) {
    switch (preset) {
        case PosePreset::Neutral: return "neutral";
        case PosePreset::ArmsRaised: return "arms-raised";
        case PosePreset::ElbowFlexion: return "elbow-flexion";
        case PosePreset::ClosedFist: return "closed-fist";
        case PosePreset::OpenHand: return "open-hand";
        case PosePreset::Squatting: return "squatting";
        case PosePreset::Sitting: return "sitting";
        case PosePreset::ForwardBending: return "forward-bending";
        case PosePreset::HeadRotation: return "head-rotation";
        case PosePreset::Smile: return "smile";
        case PosePreset::Frown: return "frown";
        case PosePreset::Surprise: return "surprise";
        case PosePreset::Angry: return "angry";
        case PosePreset::Sadness: return "sadness";
        case PosePreset::Count: break;
    }
    return "unknown";
}

const char* posePresetDisplayName(PosePreset preset) {
    switch (preset) {
        case PosePreset::Neutral: return "Neutral";
        case PosePreset::ArmsRaised: return "Arms Raised";
        case PosePreset::ElbowFlexion: return "Elbow Flexion";
        case PosePreset::ClosedFist: return "Closed Fist";
        case PosePreset::OpenHand: return "Open Hand";
        case PosePreset::Squatting: return "Squatting";
        case PosePreset::Sitting: return "Sitting";
        case PosePreset::ForwardBending: return "Forward Bending";
        case PosePreset::HeadRotation: return "Head Rotation";
        case PosePreset::Smile: return "Smile";
        case PosePreset::Frown: return "Frown";
        case PosePreset::Surprise: return "Surprise";
        case PosePreset::Angry: return "Angry";
        case PosePreset::Sadness: return "Sadness";
        case PosePreset::Count: break;
    }
    return "Unknown";
}

bool posePresetFromKey(const char* key, PosePreset& out) {
    if (!key) return false;
    for (size_t i = 0; i < kPosePresetCount; ++i) {
        const auto preset = static_cast<PosePreset>(i);
        if (std::strcmp(key, posePresetKey(preset)) == 0) {
            out = preset;
            return true;
        }
    }
    return false;
}
