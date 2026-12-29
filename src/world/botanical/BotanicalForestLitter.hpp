#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/botanical/BotanicalGroundEnvironment.hpp"
#include "src/world/botanical/BotanicalRootTerrain.hpp"

// Deterministic forest-floor organic material (fallen leaves, needles, twigs,
// bark fragments, cones). Generates sparse procedural debris pieces on the
// terrain surface using the same world-cell hashing as ground cover.
class BotanicalForestLitter {
public:
    enum class Kind : std::uint8_t {
        Leaf = 0,
        Needle,
        Twig,
        BarkFragment,
        Cone,
        Count
    };

    struct Spec {
        Kind kind = Kind::Leaf;
        std::string name;
        float lengthMin = 0.04f;
        float lengthMax = 0.12f;
        float width = 0.02f;
        glm::vec3 dryColor{0.34f, 0.24f, 0.12f};
        glm::vec3 freshColor{0.40f, 0.30f, 0.14f};
        float decayRate = 0.35f;
    };

    struct Piece {
        std::uint64_t id = 0u;
        Kind kind = Kind::Leaf;
        glm::vec3 position{0.0f};
        glm::vec3 normal{0.0f, 1.0f, 0.0f};
        float length = 0.08f;
        float width = 0.02f;
        float yaw = 0.0f;
        float decay = 0.0f;
        glm::vec3 color{0.34f, 0.24f, 0.12f};
    };

    static std::vector<Spec> specs();
    static std::vector<Piece> generateRegion(
        float minX, float minZ, float maxX, float maxZ,
        const BotanicalGroundEnvironment& environment,
        const BotanicalRootTerrain& terrain = BotanicalRootTerrain{},
        std::uint64_t seed = 1u, float density = 1.0f, float cellSize = 0.75f);
};
