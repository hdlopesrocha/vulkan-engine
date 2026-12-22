#pragma once

#include <string>

#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/RenderSettings.hpp"
#include "src/core/character/CharacterGaitParameters.hpp"

// Builds the native Animation Studio four-second walking demonstration project
// (30 FPS, 120 frames, 4.0 s) with stable character property tracks, a single
// continuous oblique tracking camera and daylight environment tracks.
class HumanWalkAnimation {
public:
    static constexpr double kDurationSeconds = 4.0;
    static constexpr int kFrameCount = 120;
    static constexpr double kFrameRate = 30.0;

    static AnimationProject buildProject(
        const std::string& scenePath,
        const CharacterGaitParameters& gait,
        bool inPlace,
        const RenderSettings& renderSettings);

    static AnimationProject buildProject(
        const std::string& scenePath,
        const CharacterGaitParameters& gait = CharacterGaitParameters{});
};
