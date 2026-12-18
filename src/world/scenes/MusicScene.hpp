#pragma once

#include <array>

#include <glm/glm.hpp>

#include "src/world/scenes/SceneCameraPose.hpp"

// Layout of the music-reactive capsule scene. The material range that makes
// the capsules directional is configured by MyApp (main thread) before the
// background build; this descriptor is shared by the loader and the camera
// selection code.
class MusicScene {
public:
    static constexpr int kCapsuleCount = 7;
    static constexpr int kPatternCount = 9;

    struct Capsule {
        glm::vec3 a{0.0f};
        glm::vec3 b{0.0f};
        float radius = 24.0f;
        int pattern = 1; // 1..9 (secondary-SDF pattern type)
    };

    static const std::array<Capsule, kCapsuleCount>& capsules();

    static SceneCameraPose cameraPose();
};
