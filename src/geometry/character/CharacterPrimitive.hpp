#pragma once

#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/geometry/character/CharacterMaterialStyle.hpp"
#include "src/geometry/character/CharacterPrimitiveKind.hpp"
#include "src/geometry/character/CharacterSweepSample.hpp"

// One organic SDF primitive in template-local / bone-local space.
// TaperedCapsule: local axis Y from -radii.z to +radii.z, radii.x at -Y,
// radii.y at +Y. Ellipsoid: radii = semi-axes. Sphere: radius = radii.x.
// RoundedBox: radii = half extents, bevel = corner radius.
// SweptTube: ordered CharacterSweepSample stations (relative to center in
// primitive-local space) with variable elliptical cross-sections; center holds
// the sample centroid and radii hold aggregate (mean width, mean thickness,
// half path length) for diagnostics/legacy consumers.
// CurvedPlate: thin doubly-curved plate in local space (X=width, Y=length,
// Z=dorsal normal); radii = (halfWidth, halfLength, halfThickness), curvature
// = (transverseNormalizedDrop, longitudinalNormalizedDrop), profilePower =
// planform superellipse exponent (2..4), sweepCapScale = distal width taper
// factor, bevel = rim rounding radius. Center is the curved mid-surface center.
// Anatomy primitives additionally carry tissue layer, owning bone/region
// (rest-space authoring; legacy templates ignore bone/region and evaluate in
// template-local space) and a per-primitive smooth blend radius.
struct CharacterPrimitive {
    CharacterPrimitiveKind kind = CharacterPrimitiveKind::Ellipsoid;
    glm::vec3 center{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 radii{0.1f, 0.1f, 0.1f};
    CharacterMaterialStyle style = CharacterMaterialStyle::Skin;
    AnatomicalLayer layer = AnatomicalLayer::SkinDermis;
    CharacterBoneId bone = CharacterBoneId::Root;
    CharacterRegion region = CharacterRegion::Head;
    float blendRadius = 0.0f;
    // Explicit geometric surface/connectivity group (0 = legacy layer group;
    // see CharacterSurfaceGroupId). Regions are editing/deformation tags and
    // are intentionally not used as connectivity keys.
    uint32_t surfaceGroup = 0u;
    float bevel = 0.0f;
    // Cross-section exponent for SweptTube: 2 = ellipse, >2 = boxier
    // superellipse (used for ribcage/pelvis/palms/soles).
    float profilePower = 2.0f;
    // SweptTube endpoint cap radius multiplier relative to min(width,thickness).
    // Values < 1 flatten the axial end caps so adjacent region sweeps match
    // without long capsule-cap overlap; 1 = standard rounded capsule caps.
    // For CurvedPlate this stores the distal width taper factor (0.45..1.1).
    float sweepCapScale = 1.0f;
    // CurvedPlate normalized mid-surface curvature drops (x transverse across
    // halfWidth, y longitudinal along halfLength), both convex dorsal.
    glm::vec2 curvature{0.0f, 0.0f};
    uint32_t depthLayer = 0;  // muscle depth: 0 superficial, 1 intermediate, 2 deep
    // Muscle fibre pennation angle (degrees) for fibre-direction inspection.
    float fiberAngleDeg = 0.0f;
    // Connective-tissue inspection metadata (CPU only, not GPU packed).
    uint32_t connectiveClass = 0u;
    glm::vec3 attachmentA{0.0f};
    glm::vec3 attachmentB{0.0f};
    // Compact semantic sub-id within a shared surface group (currently the
    // 0..19 posed nail digit frame for nail plates/cuticles; 0 elsewhere),
    // packed into GPU word 4 .w (`boundsMinGroup.w`) without changing record
    // sizes.
    uint32_t surfaceSubId = 0u;
    // CSG subtraction flag: when true the primitive is evaluated after the
    // additive union of its domain and subtracted with smooth-max. Used for
    // genuine recessed anatomical openings (nostrils, oral cavity, ear
    // canals). The zero surface of cut primitives themselves is never
    // rendered; only the cut boundary carved into the additive surface is.
    bool subtractive = false;
    std::vector<CharacterSweepSample> sweep;
};
