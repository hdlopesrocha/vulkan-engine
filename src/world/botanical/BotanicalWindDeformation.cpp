#include "src/world/botanical/BotanicalWindDeformation.hpp"

#include <cmath>

const BotanicalWindNodeDeformation* BotanicalWindDeformation::find(
    std::uint32_t id) const {
    for (const auto& n : nodes)
        if (n.id == id) return &n;
    return nullptr;
}

BotanicalWindNodeDeformation* BotanicalWindDeformation::find(std::uint32_t id) {
    for (auto& n : nodes)
        if (n.id == id) return &n;
    return nullptr;
}

glm::vec3 BotanicalWindDeformation::offsetOf(std::uint32_t id) const {
    const auto* n = find(id);
    return n ? n->offset : glm::vec3(0.0f);
}

bool BotanicalWindDeformation::valid(std::string* error) const {
    for (const auto& n : nodes) {
        if (!std::isfinite(n.offset.x) || !std::isfinite(n.offset.y) ||
            !std::isfinite(n.offset.z) || !std::isfinite(n.localOffset.x) ||
            !std::isfinite(n.localOffset.y) || !std::isfinite(n.localOffset.z) ||
            !std::isfinite(n.bendAngle) || !std::isfinite(n.leafOffset) ||
            !std::isfinite(n.flutterPhase) ||
            !std::isfinite(n.flutterAmplitude)) {
            if (error) *error = "wind deformation contains non-finite values";
            return false;
        }
    }
    return true;
}
