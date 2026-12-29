#pragma once

#include <span>
#include <string_view>

#include "src/world/botanical/BotanicalLeafOptics.hpp"
#include "src/world/botanical/BotanicalLeafOpticsSample.hpp"

class BotanicalLeafOpticsCatalog {
public:
    static std::span<const BotanicalLeafOptics> profiles();
    static const BotanicalLeafOptics* find(std::string_view speciesId);
    static const BotanicalLeafOptics& profileFor(std::string_view speciesId);
    static bool validateAll(std::string* error = nullptr);
    static BotanicalLeafOpticsSample evaluate(
        const BotanicalLeafOptics& optics, const glm::vec3& lightDirection,
        const glm::vec3& viewDirection, const glm::vec3& lightColor,
        float sunElevation01, float wetness, float seasonalProgress);
};
