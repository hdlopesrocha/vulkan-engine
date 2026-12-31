#pragma once

#include <array>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"

class CharacterSkeleton;
class CharacterAnatomyProfile;

// Rest-space anatomical landmarks shared by the analytical thoracic-cage
// geometry builder and the connective-tissue catalogue. All positions are in
// the calibrated character rest space (+x anatomical left, +y superior,
// +z anterior, metres). The layout is deterministic and profile-aware
// (stature, thoracic width/depth, ribcage length, robusticity, bounded
// left/right asymmetry and deterministic variation seed).
class CharacterThoracicCageLandmarks {
public:
    struct Level {
        CharacterBoneId vertebra = CharacterBoneId::Thoracic1;
        glm::vec3 center{0.0f};
        glm::vec3 x{1.0f, 0.0f, 0.0f};
        glm::vec3 y{0.0f, 1.0f, 0.0f};
        glm::vec3 z{0.0f, 0.0f, 1.0f};
        glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
        float bodyW = 0.0f;
        float bodyD = 0.0f;
        float bodyH = 0.0f;
        glm::vec3 facetLeft{0.0f};
        glm::vec3 transverseTipLeft{0.0f};
        glm::vec3 transverseFacetLeft{0.0f};
    };

    struct RibShape {
        CharacterBoneId bone = CharacterBoneId::LeftRib1;
        int level = 1;       // 1..12
        int side = 1;        // +1 left, -1 right
        bool left = true;
        bool articulatesTransverse = false;
        bool hasCostalGroove = false;
        float height = 0.0045f;
        float thickness = 0.0020f;
        glm::vec3 headCenter{0.0f};
        glm::vec3 headRest{0.0f};
        glm::vec3 facetContact{0.0f};
        glm::vec3 tubercle{0.0f};
        glm::vec3 pivot{0.0f};
        glm::vec3 anteriorEnd{0.0f};
        // Six Catmull-Rom control points from posterior tubercle/angle to the
        // anterior osseous extremity (costochondral junction or free tip).
        std::array<glm::vec3, 6> shaft{};
        // Cubic Bezier controls [start, c1, c2, end] for the costal
        // cartilage; count is 0 for floating ribs 11-12.
        std::array<glm::vec3, 4> cartilage{};
        int cartilageCount = 0;
        int parentLevel = 0; // 7/8/9 for false cartilages joining the level above
        glm::vec3 cartilageAttach{0.0f};
    };

    struct Layout {
        float base = 1.0f;
        float lengthScale = 1.0f;
        float ribScale = 1.0f;
        float ribWidthScale = 1.0f;
        float thorW = 0.30f;
        float thorD = 0.21f;
        float depthScale = 1.0f;
        float asymmetry = 0.0f;
        uint32_t variationSeed = 1u;
        glm::vec3 sternumRest{0.0f};
        float sternumZ = 0.099f;
        float manubriumTop = 1.394f;
        float manubriumBottom = 1.350f;
        float bodyTop = 1.346f;
        float bodyBottom = 1.236f;
        float xiphoidTipY = 1.192f;
        float manubriumHalfW = 0.026f;
        float bodyHalfW = 0.0225f;
        glm::vec3 xiphoidTipPoint{0.0f};
        std::array<float, 7> notchY{};
        std::array<glm::vec3, 7> notchLeft{};
        std::array<Level, 12> levels{};
        std::array<RibShape, 24> ribs{};
    };

    static Layout build(const CharacterSkeleton& skeleton,
                        const CharacterAnatomyProfile& profile);
    static RibShape ribShape(const Layout& layout, int level, bool left);
    static glm::vec3 sampleCartilage(const RibShape& rib, float t);
    static glm::vec3 sampleShaft(const RibShape& rib, float t);
};
