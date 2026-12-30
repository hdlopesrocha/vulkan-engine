#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/ConnectiveTissueClass.hpp"

// Tendon cord/bundle connecting a muscle belly to a bone insertion. restPath
// is a multi-point trajectory in skeleton rest space so the tendon can wrap
// around joints (elbow, wrist, ankle, knee, digits). Anatomical metadata
// carries side, attachment regions, associated bones/muscles, fibre
// orientation, geometry representation, anatomical passage and deterministic
// articulation/slack behavior.
struct TendonDefinition {
    std::string id;
    std::string displayName;
    std::string relatedMuscle;
    CharacterRegion region = CharacterRegion::LeftFoot;
    AnatomicalLayer layer = AnatomicalLayer::Tendon;
    CharacterBoneId originBone = CharacterBoneId::Root;
    CharacterBoneId insertionBone = CharacterBoneId::Root;
    glm::vec3 originLocal{0.0f};
    glm::vec3 insertionLocal{0.0f};
    std::vector<glm::vec3> restPath;
    float radius = 0.006f;
    float restTension = 0.2f;
    float stretchStiffness = 1.0f;
    bool wrapsJoint = false;

    // Task 12 connective-tissue metadata and geometry controls.
    ConnectiveTissueClass classification = ConnectiveTissueClass::Tendon;
    std::string side = "midline";
    std::string attachmentDescription;
    std::vector<CharacterBoneId> associatedBones;
    std::vector<std::string> associatedMuscles;
    std::string fiberOrientation;
    std::string geometryKind = "cord";
    std::string passage;
    std::string deformationBehavior;
    float flattening = 0.72f;       // radial thickness/width ratio
    float proximalScale = 1.12f;    // proximal cross-section multiplier
    float distalScale = 0.82f;      // distal cross-section multiplier

    bool valid() const;
};
