#pragma once

#include <string>

#include <glm/glm.hpp>

namespace tree {

// Descriptive botanical metadata for the Tree Lab and validation catalogue.
// Kept plain-data so profiles stay immutable and copyable.
struct BotanicalProfile {
    std::string family;
    std::string genus;
    std::string habit = "deciduous tree";
    bool evergreen = false;
    float matureHeightMin = 8.0f;  // metres
    float matureHeightMax = 18.0f; // metres
    int lifespanYears = 300;
    bool colourfulAutumn = false;
    glm::vec3 autumnColor{0.62f, 0.36f, 0.08f};
    bool edibleFruit = false;
    bool windPollinated = false;
    std::string notes;

    bool operator==(const BotanicalProfile&) const = default;
};

} // namespace tree
