#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/MuscleArchitecture.hpp"
#include "src/core/character/MuscleAttachmentType.hpp"
#include "src/core/character/MuscleCompartment.hpp"

// One anatomical skeletal muscle. Origins/insertions are stored in the local
// frame of their owning bones; restPath is a multi-point anatomical trajectory
// in the skeleton rest space (metres, root at origin) routed through explicit
// muscle-specific intermediate waypoints and bellyProfile gives the relative
// cross-section along that trajectory. Attachment extents describe broad
// origins/insertions (bone, fascia or aponeurotic footprints) in rest space;
// tendon fractions separate the stiff myotendinous transitions from the
// contractile belly. Contraction and stretch are kinematic approximation
// parameters, not simulated force output.
struct MuscleDefinition {
    std::string id;
    std::string displayName;
    CharacterRegion region = CharacterRegion::Thorax;
    AnatomicalLayer layer = AnatomicalLayer::Muscle;
    uint32_t depthLayer = 0;  // 0 superficial, 1 intermediate, 2 deep
    CharacterBoneId originBone = CharacterBoneId::Root;
    CharacterBoneId insertionBone = CharacterBoneId::Root;
    glm::vec3 originLocal{0.0f};
    glm::vec3 insertionLocal{0.0f};
    std::vector<glm::vec3> restPath;
    std::vector<float> bellyProfile;
    glm::vec3 fiberDirection{0.0f, 1.0f, 0.0f};
    float baseRadius = 0.02f;
    float volumeM3 = 0.0002f;
    float contractionRange = 0.32f;  // max shortening fraction at a = 1
    float stretchRange = 0.18f;      // max passive lengthening fraction
    float relaxBulge = 0.12f;        // radial bulge when relaxed
    float restingActivation = 0.06f;
    float fiberAngleDeg = 0.0f;      // 0 parallel, >0 pennation angle
    MuscleArchitecture architecture = MuscleArchitecture::Fusiform;
    // Rest-space half-extents of the attachment footprints (metres): a broad
    // origin such as the sternum/costal margin or iliac crest is a region,
    // not a single point. Zero/default is a compact tendinous attachment.
    glm::vec3 originAttachmentExtent{0.004f, 0.004f, 0.004f};
    glm::vec3 insertionAttachmentExtent{0.004f, 0.004f, 0.004f};
    // Fraction of arc length occupied by proximal/distal tendon transitions
    // and the relative central aponeurosis coverage for flat pennate sheets.
    float proximalTendonFraction = 0.08f;
    float distalTendonFraction = 0.10f;
    float aponeurosisFraction = 0.0f;
    // Anatomical organization: finer compartment than region, attachment
    // tissue types, contiguous neighbours, associated bones/joints, function
    // and the kinematic deformation model used by the posed builder.
    MuscleCompartment compartment = MuscleCompartment::Scalp;
    MuscleAttachmentType originAttachment =
        MuscleAttachmentType::DirectMuscular;
    MuscleAttachmentType insertionAttachment =
        MuscleAttachmentType::DirectMuscular;
    std::vector<std::string> neighboringMuscles;
    std::vector<CharacterBoneId> associatedBones;
    std::vector<std::string> associatedJoints;
    std::string functionalRole;
    std::string deformationBehavior;

    bool valid() const;
};
