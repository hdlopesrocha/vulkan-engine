#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/world/botanical/BotanicalWindNodeDeformation.hpp"

struct BotanicalWindDeformation {
    std::vector<BotanicalWindNodeDeformation> nodes;

    const BotanicalWindNodeDeformation* find(std::uint32_t id) const;
    BotanicalWindNodeDeformation* find(std::uint32_t id);
    glm::vec3 offsetOf(std::uint32_t id) const;
    bool valid(std::string* error = nullptr) const;
};
