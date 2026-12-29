#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/character/BodyProportions.hpp"
#include "src/core/character/CharacterSkeleton.hpp"

// Body-relative anatomical measurements used for garment fitting. Joint
// positions/lengths come from the existing character skeleton rest pose
// (scaled to the requested body height and regional limb proportions) while
// girths/depths come from BodyProportions. Left/right fields stay independent
// so asymmetric proportions are representable; no uniform scaling is applied.
struct GarmentBodyMeasurements {
    BodyProportions proportions;
    float height = 1.75f;
    float torsoLength = 0.52f;
    glm::vec3 pelvis{0.0f, 0.97f, 0.0f};
    glm::vec3 spine{0.0f, 1.09f, 0.0f};
    glm::vec3 chest{0.0f, 1.29f, 0.0f};
    glm::vec3 neck{0.0f, 1.55f, 0.0f};
    glm::vec3 head{0.0f, 1.64f, 0.0f};
    std::array<glm::vec3, 2> shoulder{};
    std::array<glm::vec3, 2> elbow{};
    std::array<glm::vec3, 2> wrist{};
    std::array<glm::vec3, 2> hip{};
    std::array<glm::vec3, 2> knee{};
    std::array<glm::vec3, 2> ankle{};
    std::array<float, 2> upperArmLength{};
    std::array<float, 2> forearmLength{};
    std::array<float, 2> armLength{};
    std::array<float, 2> thighLength{};
    std::array<float, 2> lowerLegLength{};
    std::array<float, 2> legLength{};
    std::array<float, 2> footLength{};
    std::array<float, 2> footWidth{};

    float shoulderWidth = 0.41f;
    float chestWidth = 0.30f;
    float chestDepth = 0.21f;
    float waistWidth = 0.27f;
    float waistDepth = 0.19f;
    float hipWidth = 0.32f;
    float hipDepth = 0.22f;
    std::array<float, 2> muscleVolume{1.0f, 1.0f};

    static GarmentBodyMeasurements fromRestPose(
        const CharacterSkeleton& skeleton, const BodyProportions& proportions,
        const std::array<float, 2>& footLengthScale = {1.0f, 1.0f},
        const std::array<float, 2>& footWidthScale = {1.0f, 1.0f});

    void sanitize();
    bool validate(std::string* error = nullptr) const;
    float waistY() const;
    uint64_t contentHash() const;
};
