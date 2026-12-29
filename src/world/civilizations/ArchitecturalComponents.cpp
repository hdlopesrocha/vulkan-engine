#include "src/world/civilizations/ArchitecturalComponents.hpp"

#include <algorithm>
#include <cmath>

namespace {
void pushPrimitive(ArchitecturalPlan& plan, const ArchitecturalPrimitive& p) {
    ArchitecturalPrimitive copy = p;
    copy.tileSize = std::clamp(copy.tileSize, 0.05f, 4.0f);
    plan.primitives.push_back(std::move(copy));
}
}  // namespace

void ArchitecturalComponents::addBox(ArchitecturalPlan& plan,
                                     ArchitecturalPrimitive::Operation op,
                                     ArchitecturalMaterialRole role,
                                     const glm::vec3& center, const glm::vec3& size,
                                     const std::string& group, const std::string& label,
                                     float tile, float simplifier,
                                     const glm::vec3& rotationDeg) {
    ArchitecturalPrimitive p;
    p.shape = ArchitecturalPrimitive::ShapeKind::Box;
    p.operation = op; p.material = role; p.center = center;
    p.size = glm::max(glm::abs(size), glm::vec3(0.02f));
    p.tileSize = tile; p.simplifier = simplifier;
    p.rotationDeg = rotationDeg; p.group = group; p.label = label;
    pushPrimitive(plan, p);
}
void ArchitecturalComponents::addPrism(ArchitecturalPlan& plan,
                                       ArchitecturalPrimitive::Operation op,
                                       ArchitecturalMaterialRole role,
                                       const glm::vec3& center, const glm::vec3& size,
                                       const std::string& group, const std::string& label,
                                       float tile, const glm::vec3& rotationDeg) {
    ArchitecturalPrimitive p;
    p.shape = ArchitecturalPrimitive::ShapeKind::Prism;
    p.operation = op; p.material = role; p.center = center;
    p.size = glm::max(glm::abs(size), glm::vec3(0.02f));
    p.tileSize = tile; p.rotationDeg = rotationDeg;
    p.group = group; p.label = label;
    pushPrimitive(plan, p);
}
void ArchitecturalComponents::addPyramid(ArchitecturalPlan& plan,
                                         ArchitecturalPrimitive::Operation op,
                                         ArchitecturalMaterialRole role,
                                         const glm::vec3& baseCenter, const glm::vec3& size,
                                         const std::string& group, const std::string& label,
                                         float tile, const glm::vec3& rotationDeg) {
    ArchitecturalPrimitive p;
    p.shape = ArchitecturalPrimitive::ShapeKind::Pyramid;
    p.operation = op; p.material = role; p.center = baseCenter;
    p.size = glm::max(glm::abs(size), glm::vec3(0.02f));
    p.tileSize = tile; p.rotationDeg = rotationDeg;
    p.group = group; p.label = label;
    pushPrimitive(plan, p);
}
void ArchitecturalComponents::addCylinder(ArchitecturalPlan& plan,
                                          ArchitecturalPrimitive::Operation op,
                                          ArchitecturalMaterialRole role,
                                          const glm::vec3& center, float diameter, float height,
                                          const std::string& group, const std::string& label,
                                          float tile) {
    ArchitecturalPrimitive p;
    p.shape = ArchitecturalPrimitive::ShapeKind::Cylinder;
    p.operation = op; p.material = role; p.center = center;
    p.size = glm::vec3(std::max(diameter, 0.05f), std::max(height, 0.05f),
                       std::max(diameter, 0.05f));
    p.tileSize = tile; p.group = group; p.label = label;
    pushPrimitive(plan, p);
}

glm::vec3 ArchitecturalComponents::openingCutSize(const ResidentialOpening& opening,
                                                  const glm::vec3& wallSize) {
    (void)wallSize;
    const bool alongX = opening.wall == ResidentialOpening::WallSide::North ||
                        opening.wall == ResidentialOpening::WallSide::South;
    const float depth = opening.wallThickness + 0.24f;
    return alongX ? glm::vec3(opening.width, opening.height, depth)
                  : glm::vec3(depth, opening.height, opening.width);
}
void ArchitecturalComponents::cutOpening(ArchitecturalPlan& plan,
                                         const ResidentialOpening& opening) {
    const bool alongX = opening.wall == ResidentialOpening::WallSide::North ||
                        opening.wall == ResidentialOpening::WallSide::South ||
                        (opening.wall == ResidentialOpening::WallSide::Interior &&
                         opening.interiorAlongX);
    const glm::vec3 size = openingCutSize(opening, glm::vec3(0.0f));
    const glm::vec3 center(opening.center.x,
                           opening.center.y + 0.5f * opening.height,
                           opening.center.z);
    addBox(plan, ArchitecturalPrimitive::Operation::Cut,
           ArchitecturalMaterialRole::StoneWall, center, size,
           "openings-cut", opening.id, 0.12f, 0.03f);
    (void)alongX;
}
void ArchitecturalComponents::addOpeningDetails(ArchitecturalPlan& plan,
                                                const ResidentialOpening& opening,
                                                const ArchitecturalStyleProfile& profile) {
    const bool alongX = opening.wall == ResidentialOpening::WallSide::North ||
                        opening.wall == ResidentialOpening::WallSide::South ||
                        (opening.wall == ResidentialOpening::WallSide::Interior &&
                         opening.interiorAlongX);
    const float outward = (opening.wall == ResidentialOpening::WallSide::South ||
                           opening.wall == ResidentialOpening::WallSide::East) ? 1.0f : -1.0f;
    const float halfT = 0.5f * opening.wallThickness;
    const float bottom = opening.center.y;
    const float top = opening.center.y + opening.height;
    const float cx = opening.center.x;
    const float cz = opening.center.z;
    if (opening.kind == ResidentialOpening::Kind::Door ||
        opening.kind == ResidentialOpening::Kind::ShopFront ||
        opening.kind == ResidentialOpening::Kind::Archway) {
        // Timber door leaf (slightly inset), stone step, jambs and lintel.
        const float leafThickness = 0.07f;
        if (alongX) {
            addBox(plan, ArchitecturalPrimitive::Operation::Add,
                   profile.timberRole, glm::vec3(cx, bottom + 0.5f * opening.height,
                                                 cz - outward * 0.5f * opening.wallThickness),
                   glm::vec3(opening.width - 0.08f, opening.height - 0.05f, leafThickness),
                   "doors", opening.id + "-leaf", 0.15f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
                   glm::vec3(cx, top + 0.12f, cz), glm::vec3(opening.width + 0.35f, 0.22f, opening.wallThickness + 0.12f),
                   "stone-trim", opening.id + "-lintel", 0.2f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
                   glm::vec3(cx - 0.5f * opening.width - 0.09f, bottom + 0.5f * opening.height, cz),
                   glm::vec3(0.18f, opening.height, opening.wallThickness + 0.08f),
                   "stone-trim", opening.id + "-jamb-l", 0.2f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
                   glm::vec3(cx + 0.5f * opening.width + 0.09f, bottom + 0.5f * opening.height, cz),
                   glm::vec3(0.18f, opening.height, opening.wallThickness + 0.08f),
                   "stone-trim", opening.id + "-jamb-r", 0.2f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
                   glm::vec3(cx, bottom - 0.08f, cz + outward * 0.35f),
                   glm::vec3(opening.width + 0.5f, 0.16f, 0.8f),
                   "steps", opening.id + "-step", 0.25f);
        } else {
            addBox(plan, ArchitecturalPrimitive::Operation::Add,
                   profile.timberRole, glm::vec3(cx - outward * halfT * 0.5f,
                                                 bottom + 0.5f * opening.height, cz),
                   glm::vec3(leafThickness, opening.height - 0.05f, opening.width - 0.08f),
                   "doors", opening.id + "-leaf", 0.15f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
                   glm::vec3(cx, top + 0.12f, cz), glm::vec3(opening.wallThickness + 0.12f, 0.22f, opening.width + 0.35f),
                   "stone-trim", opening.id + "-lintel", 0.2f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
                   glm::vec3(cx, bottom + 0.5f * opening.height, cz - 0.5f * opening.width - 0.09f),
                   glm::vec3(opening.wallThickness + 0.08f, opening.height, 0.18f),
                   "stone-trim", opening.id + "-jamb-l", 0.2f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
                   glm::vec3(cx, bottom + 0.5f * opening.height, cz + 0.5f * opening.width + 0.09f),
                   glm::vec3(opening.wallThickness + 0.08f, opening.height, 0.18f),
                   "stone-trim", opening.id + "-jamb-r", 0.2f);
        }
        return;
    }
    // Windows: glass, sill, lintel, frame and optional shutters.
    const float edge = (opening.wall == ResidentialOpening::WallSide::South) ? 1.0f
                     : (opening.wall == ResidentialOpening::WallSide::North) ? -1.0f
                     : (opening.wall == ResidentialOpening::WallSide::East) ? 1.0f : -1.0f;
    if (alongX) {
        const float glassZ = cz - edge * (halfT - 0.02f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add,
               ArchitecturalMaterialRole::Glass,
               glm::vec3(cx, bottom + 0.5f * opening.height, glassZ),
               glm::vec3(opening.width - 0.12f, opening.height - 0.12f, 0.035f),
               "glazing", opening.id + "-glass", 0.1f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
               glm::vec3(cx, bottom - 0.06f, cz + edge * 0.06f),
               glm::vec3(opening.width + 0.28f, 0.12f, opening.wallThickness + 0.18f),
               "stone-trim", opening.id + "-sill", 0.2f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
               glm::vec3(cx, top + 0.09f, cz + edge * 0.04f),
               glm::vec3(opening.width + 0.3f, 0.18f, opening.wallThickness + 0.12f),
               "stone-trim", opening.id + "-lintel", 0.2f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
               glm::vec3(cx, bottom + 0.5f * opening.height, cz),
               glm::vec3(0.07f, opening.height - 0.08f, 0.09f),
               "window-frames", opening.id + "-mullion", 0.15f);
        if (opening.hasShutters) {
            const float sw = opening.width * 0.5f;
            const float zSh = cz + edge * (halfT + 0.04f);
            const auto shutterRole = profile.timberRole;
            addBox(plan, ArchitecturalPrimitive::Operation::Add, shutterRole,
                   glm::vec3(cx - opening.width * 0.5f - 0.03f - sw * 0.5f,
                             bottom + 0.5f * opening.height, zSh),
                   glm::vec3(sw, opening.height - 0.06f, 0.045f),
                   "shutters", opening.id + "-shutter-l", 0.18f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, shutterRole,
                   glm::vec3(cx + opening.width * 0.5f + 0.03f + sw * 0.5f,
                             bottom + 0.5f * opening.height, zSh),
                   glm::vec3(sw, opening.height - 0.06f, 0.045f),
                   "shutters", opening.id + "-shutter-r", 0.18f);
            if (opening.latticeShutters) {
                for (int i = 0; i < 3; ++i) {
                    const float yy = bottom + opening.height * (0.25f + 0.25f * i);
                    addBox(plan, ArchitecturalPrimitive::Operation::Add, shutterRole,
                           glm::vec3(cx - opening.width * 0.5f - 0.03f - sw * 0.5f, yy,
                                     zSh + edge * 0.035f),
                           glm::vec3(sw * 0.92f, 0.035f, 0.025f),
                           "shutters", opening.id + "-lattice-l", 0.16f);
                    addBox(plan, ArchitecturalPrimitive::Operation::Add, shutterRole,
                           glm::vec3(cx + opening.width * 0.5f + 0.03f + sw * 0.5f, yy,
                                     zSh + edge * 0.035f),
                           glm::vec3(sw * 0.92f, 0.035f, 0.025f),
                           "shutters", opening.id + "-lattice-r", 0.16f);
                }
            }
        }
    } else {
        const float glassX = cx - edge * (halfT - 0.02f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add,
               ArchitecturalMaterialRole::Glass,
               glm::vec3(glassX, bottom + 0.5f * opening.height, cz),
               glm::vec3(0.035f, opening.height - 0.12f, opening.width - 0.12f),
               "glazing", opening.id + "-glass", 0.1f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
               glm::vec3(cx + edge * 0.06f, bottom - 0.06f, cz),
               glm::vec3(opening.wallThickness + 0.18f, 0.12f, opening.width + 0.28f),
               "stone-trim", opening.id + "-sill", 0.2f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
               glm::vec3(cx + edge * 0.04f, top + 0.09f, cz),
               glm::vec3(opening.wallThickness + 0.12f, 0.18f, opening.width + 0.3f),
               "stone-trim", opening.id + "-lintel", 0.2f);
        if (opening.hasShutters) {
            const float sw = opening.width * 0.5f;
            const float xSh = cx + edge * (halfT + 0.04f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
                   glm::vec3(xSh, bottom + 0.5f * opening.height,
                             cz - opening.width * 0.5f - 0.03f - sw * 0.5f),
                   glm::vec3(0.045f, opening.height - 0.06f, sw),
                   "shutters", opening.id + "-shutter-l", 0.18f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
                   glm::vec3(xSh, bottom + 0.5f * opening.height,
                             cz + opening.width * 0.5f + 0.03f + sw * 0.5f),
                   glm::vec3(0.045f, opening.height - 0.06f, sw),
                   "shutters", opening.id + "-shutter-r", 0.18f);
        }
    }
    (void)profile;
}

float ArchitecturalComponents::addRoof(ArchitecturalPlan& plan,
                                       const ArchitecturalStyleProfile& profile,
                                       float width, float depth, float wallTop,
                                       float roofPitchDeg, float eaveOverhang) {
    const float eave = eaveOverhang;
    switch (profile.roofForm) {
        case ArchitecturalStyleProfile::RoofForm::FlatTerrace: {
            addBox(plan, ArchitecturalPrimitive::Operation::Add,
                   profile.wallRole == ArchitecturalMaterialRole::ModernConcrete
                       ? ArchitecturalMaterialRole::ModernConcrete
                       : profile.trimRole,
                   glm::vec3(0.0f, wallTop + 0.12f, 0.0f),
                   glm::vec3(width + 0.35f, 0.24f, depth + 0.35f),
                   "roof", "flat-roof-slab", 0.3f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add,
                   profile.floorRole, glm::vec3(0.0f, wallTop + 0.26f, 0.0f),
                   glm::vec3(width - 0.1f, 0.06f, depth - 0.1f),
                   "roof", "roof-terrace-paving", 0.3f);
            const float ph = 0.55f, pt = 0.16f;
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.wallRole,
                   glm::vec3(0.0f, wallTop + 0.27f + ph * 0.5f, depth * 0.5f - pt * 0.5f),
                   glm::vec3(width + 0.3f, ph, pt), "roof", "parapet-south", 0.25f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.wallRole,
                   glm::vec3(0.0f, wallTop + 0.27f + ph * 0.5f, -depth * 0.5f + pt * 0.5f),
                   glm::vec3(width + 0.3f, ph, pt), "roof", "parapet-north", 0.25f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.wallRole,
                   glm::vec3(-width * 0.5f + pt * 0.5f, wallTop + 0.27f + ph * 0.5f, 0.0f),
                   glm::vec3(pt, ph, depth + 0.3f), "roof", "parapet-west", 0.25f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.wallRole,
                   glm::vec3(width * 0.5f - pt * 0.5f, wallTop + 0.27f + ph * 0.5f, 0.0f),
                   glm::vec3(pt, ph, depth + 0.3f), "roof", "parapet-east", 0.25f);
            // Tile copings on parapet top.
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
                   glm::vec3(0.0f, wallTop + 0.27f + ph + 0.06f, depth * 0.5f - pt * 0.5f),
                   glm::vec3(width + 0.5f, 0.12f, pt + 0.12f), "roof", "coping-south", 0.25f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
                   glm::vec3(0.0f, wallTop + 0.27f + ph + 0.06f, -depth * 0.5f + pt * 0.5f),
                   glm::vec3(width + 0.5f, 0.12f, pt + 0.12f), "roof", "coping-north", 0.25f);
            return 0.4f;
        }
        case ArchitecturalStyleProfile::RoofForm::Hip: {
            const float rise = std::max(0.5f, std::tan(glm::radians(std::clamp(roofPitchDeg, 5.0f, 70.0f))) *
                                                0.5f * std::min(width, depth));
            addPyramid(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
                       glm::vec3(0.0f, wallTop, 0.0f),
                       glm::vec3(width + 2.0f * eave, rise, depth + 2.0f * eave),
                       "roof", "hip-roof", 0.3f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
                   glm::vec3(0.0f, wallTop + 0.06f, 0.0f),
                   glm::vec3(width + 2.0f * eave + 0.12f, 0.12f, depth + 2.0f * eave + 0.12f),
                   "roof", "eave-cornice", 0.3f);
            return rise;
        }
        case ArchitecturalStyleProfile::RoofForm::SteepThatch:
        case ArchitecturalStyleProfile::RoofForm::Gable:
        case ArchitecturalStyleProfile::RoofForm::CrossGable:
        case ArchitecturalStyleProfile::RoofForm::GableWithWing:
        default: {
            const float pitch = std::clamp(roofPitchDeg, 10.0f, 72.0f);
            const float span = depth + 2.0f * eave;
            const float rise = 0.5f * span * std::tan(glm::radians(pitch));
            addPrism(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
                     glm::vec3(0.0f, wallTop + 0.5f * rise, 0.0f),
                     glm::vec3(width + 2.0f * eave, rise, span),
                     "roof", profile.roofForm == ArchitecturalStyleProfile::RoofForm::SteepThatch
                                  ? "thatched-roof" : "gable-roof", 0.3f);
            addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
                   glm::vec3(0.0f, wallTop + 0.05f, 0.0f),
                   glm::vec3(width + 2.0f * eave + 0.1f, 0.1f, span + 0.1f),
                   "roof", "eave-fascia", 0.3f);
            if (profile.roofForm == ArchitecturalStyleProfile::RoofForm::CrossGable &&
                width > 8.0f) {
                const float wingRise = 0.5f * (width * 0.42f) * std::tan(glm::radians(pitch));
                addPrism(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
                         glm::vec3(0.0f, wallTop + 0.5f * wingRise, 0.0f),
                         glm::vec3(depth * 0.45f, wingRise, width * 0.42f),
                         "roof", "cross-gable", 0.3f, glm::vec3(90.0f, 0.0f, 0.0f));
            }
            return rise;
        }
    }
}

void ArchitecturalComponents::addChimney(ArchitecturalPlan& plan,
                                         const ArchitecturalStyleProfile& profile,
                                         const glm::vec3& base, float height) {
    if (profile.chimneyForm == ArchitecturalStyleProfile::ChimneyForm::None) return;
    const auto body = profile.chimneyForm == ArchitecturalStyleProfile::ChimneyForm::Alentejo ||
                              profile.chimneyForm == ArchitecturalStyleProfile::ChimneyForm::Algarve
                          ? ArchitecturalMaterialRole::Whitewash
                          : (profile.chimneyForm == ArchitecturalStyleProfile::ChimneyForm::Madeira
                                 ? ArchitecturalMaterialRole::DarkStone
                                 : profile.wallRole);
    if (profile.chimneyForm == ArchitecturalStyleProfile::ChimneyForm::Algarve) {
        // Openwork Algarve chimney: corner piers, cap, pyramid crown and pot.
        const float w = 0.62f;
        for (int i = 0; i < 4; ++i) {
            const float sx = (i & 1) ? 1.0f : -1.0f;
            const float sz = (i & 2) ? 1.0f : -1.0f;
            addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
                   base + glm::vec3(sx * (w * 0.5f - 0.07f), height * 0.5f, sz * (w * 0.5f - 0.07f)),
                   glm::vec3(0.14f, height, 0.14f), "chimney", "algarve-pier", 0.2f);
        }
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(0.0f, height + 0.08f, 0.0f),
               glm::vec3(w + 0.22f, 0.16f, w + 0.22f), "chimney", "algarve-cap", 0.2f);
        addPyramid(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
                   base + glm::vec3(0.0f, height + 0.16f, 0.0f),
                   glm::vec3(w * 0.8f, 0.35f, w * 0.8f), "chimney", "algarve-crown", 0.2f);
        addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::RoofTile,
                    base + glm::vec3(0.0f, height + 0.62f, 0.0f), 0.18f, 0.5f,
                    "chimney", "chimney-pot", 0.2f);
        return;
    }
    if (profile.chimneyForm == ArchitecturalStyleProfile::ChimneyForm::Alentejo) {
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(0.0f, height * 0.5f, 0.0f),
               glm::vec3(0.56f, height, 0.56f), "chimney", "alentejo-stack", 0.22f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(0.0f, height + 0.12f, 0.0f),
               glm::vec3(0.92f, 0.24f, 0.92f), "chimney", "alentejo-cap", 0.22f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(-0.32f, height + 0.42f, 0.0f),
               glm::vec3(0.14f, 0.4f, 0.72f), "chimney", "alentejo-finial-l", 0.2f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(0.32f, height + 0.42f, 0.0f),
               glm::vec3(0.14f, 0.4f, 0.72f), "chimney", "alentejo-finial-r", 0.2f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(0.0f, height + 0.68f, 0.0f),
               glm::vec3(0.86f, 0.14f, 0.86f), "chimney", "alentejo-top", 0.2f);
        addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::RoofTile,
                    base + glm::vec3(0.0f, height + 0.9f, 0.0f), 0.2f, 0.48f,
                    "chimney", "chimney-pot", 0.2f);
        return;
    }
    addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
           base + glm::vec3(0.0f, height * 0.5f, 0.0f),
           glm::vec3(0.55f, height, 0.55f), "chimney", "chimney-stack", 0.22f);
    if (profile.chimneyForm == ArchitecturalStyleProfile::ChimneyForm::Madeira) {
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
               base + glm::vec3(0.0f, height + 0.1f, 0.0f),
               glm::vec3(0.95f, 0.2f, 0.95f), "chimney", "madeira-thatch-cap", 0.22f);
        addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::RoofTile,
                    base + glm::vec3(0.0f, height + 0.42f, 0.0f), 0.18f, 0.45f,
                    "chimney", "chimney-pot", 0.2f);
    } else {
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
               base + glm::vec3(0.0f, height + 0.08f, 0.0f),
               glm::vec3(0.75f, 0.16f, 0.75f), "chimney", "chimney-cap", 0.22f);
        addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::RoofTile,
                    base + glm::vec3(0.0f, height + 0.36f, 0.0f), 0.18f, 0.42f,
                    "chimney", "chimney-pot", 0.2f);
    }
}

void ArchitecturalComponents::addExternalStoneStair(ArchitecturalPlan& plan,
                                                    const ArchitecturalStyleProfile& profile,
                                                    float wallX, float floorBase,
                                                    float storeyHeight, float depth,
                                                    float zCenter, bool doorOnSouth) {
    (void)doorOnSouth;
    const float topY = floorBase + storeyHeight;
    const float rise = topY - floorBase;
    const int steps = std::max(6, static_cast<int>(std::ceil(storeyHeight / 0.19f)));
    const float stepRise = rise / static_cast<float>(steps);
    const float run = 0.28f;
    const float stairWidth = 1.15f;
    const float direction = wallX < 0.0f ? 1.0f : -1.0f; // ascend toward wall centre
    const float startX = wallX - direction * 0.1f;
    for (int i = 0; i < steps; ++i) {
        const float h = stepRise * static_cast<float>(i + 1);
        const float x = startX + direction * run * (static_cast<float>(i) + 0.5f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
               glm::vec3(x, floorBase + h * 0.5f, zCenter - depth * 0.5f + stairWidth * 0.5f),
               glm::vec3(run, h, stairWidth),
               "external-stair", "stone-step", 0.2f);
    }
    // Landing in front of upper door.
    const float landingX = startX + direction * run * static_cast<float>(steps);
    const glm::vec3 landingCenter(landingX, floorBase + storeyHeight - 0.1f,
                                  zCenter - depth * 0.5f + stairWidth * 0.5f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
           landingCenter, glm::vec3(1.3f, 0.2f, 1.25f),
           "external-stair", "stair-landing", 0.2f);
    const float x0 = std::min(startX, landingX);
    const float x1 = std::max(startX, landingX);
    const float midX = 0.5f * (x0 + x1);
    const float length = std::max(0.8f, x1 - x0 + 0.5f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
           glm::vec3(midX, floorBase + 0.5f * rise - 0.35f, zCenter - depth * 0.5f + 0.08f),
           glm::vec3(length, 0.9f, 0.18f),
           "external-stair", "stair-parapet", 0.22f);
}

void ArchitecturalComponents::addBalcony(ArchitecturalPlan& plan,
                                         const ArchitecturalStyleProfile& profile,
                                         float width, float floorY, float zFront,
                                         float depth, float offsetX) {
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
           glm::vec3(offsetX, floorY - 0.09f, zFront + 0.5f * depth),
           glm::vec3(width, 0.18f, depth), "balcony", "balcony-slab", 0.25f);
    const float railH = 0.95f;
    const float railY = floorY + 0.5f * railH;
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
           glm::vec3(offsetX, railY, zFront + depth),
           glm::vec3(width, 0.07f, 0.09f), "balcony", "balcony-rail-front", 0.18f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
           glm::vec3(offsetX - width * 0.5f + 0.05f, railY, zFront + 0.5f * depth),
           glm::vec3(0.08f, 0.08f, depth), "balcony", "balcony-rail-left", 0.18f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
           glm::vec3(offsetX + width * 0.5f - 0.05f, railY, zFront + 0.5f * depth),
           glm::vec3(0.08f, 0.08f, depth), "balcony", "balcony-rail-right", 0.18f);
    const int balusters = std::max(3, static_cast<int>(width / 0.24f));
    for (int i = 0; i <= balusters; ++i) {
        const float x = offsetX - width * 0.5f + width * static_cast<float>(i) / static_cast<float>(balusters);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
               glm::vec3(x, floorY + 0.45f, zFront + depth),
               glm::vec3(0.05f, 0.85f, 0.05f), "balcony", "baluster", 0.18f);
    }
}

void ArchitecturalComponents::addVeranda(ArchitecturalPlan& plan,
                                         const ArchitecturalStyleProfile& profile,
                                         float width, float floorBase, float storeyHeight,
                                         float zFront, float depth, float offsetX) {
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
           glm::vec3(offsetX, floorBase + 0.04f, zFront + 0.5f * depth),
           glm::vec3(width, 0.12f, depth), "veranda", "veranda-floor", 0.25f);
    const float top = floorBase + storeyHeight;
    const float roofY = top - 0.12f;
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
           glm::vec3(offsetX, roofY, zFront + 0.5f * depth),
           glm::vec3(width + 0.4f, 0.14f, depth + 0.35f), "veranda", "veranda-roof", 0.25f);
    const int posts = std::max(2, static_cast<int>(width / 2.4f) + 1);
    for (int i = 0; i < posts; ++i) {
        const float x = offsetX - width * 0.5f + width * static_cast<float>(i) / static_cast<float>(posts - 1);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
               glm::vec3(x, floorBase + 0.5f * storeyHeight, zFront + depth - 0.1f),
               glm::vec3(0.12f, storeyHeight, 0.12f), "veranda", "veranda-post", 0.2f);
    }
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
           glm::vec3(offsetX, floorBase + 0.95f, zFront + depth - 0.07f),
           glm::vec3(width, 0.07f, 0.07f), "veranda", "veranda-rail", 0.18f);
}

void ArchitecturalComponents::addHearth(ArchitecturalPlan& plan,
                                        const ArchitecturalStyleProfile& profile,
                                        const glm::vec3& center, float width) {
    if (!profile.hearth) return;
    const float h = 1.65f;
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.wallRole,
           center + glm::vec3(0.0f, h * 0.5f, 0.0f),
           glm::vec3(width, h, 0.65f), "hearth", "fireplace", 0.2f);
    addBox(plan, ArchitecturalPrimitive::Operation::Cut,
           ArchitecturalMaterialRole::StoneWall,
           center + glm::vec3(0.0f, 0.48f, 0.18f),
           glm::vec3(width * 0.55f, 0.72f, 0.5f), "hearth", "firebox", 0.16f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
           center + glm::vec3(0.0f, h + 0.06f, 0.02f),
           glm::vec3(width + 0.28f, 0.14f, 0.82f), "hearth", "mantel", 0.2f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::Azulejo,
           center + glm::vec3(0.0f, 0.42f, -0.3f),
           glm::vec3(width * 0.7f, 0.8f, 0.08f), "hearth", "hearth-back", 0.18f);
}

void ArchitecturalComponents::addInteriorStair(ArchitecturalPlan& plan,
                                               ArchitecturalMaterialRole role,
                                               const glm::vec3& start,
                                               float floorRise, float run, float width,
                                               bool alongX) {
    const int steps = std::max(8, static_cast<int>(std::ceil(floorRise / 0.19f)));
    const float rise = floorRise / static_cast<float>(steps);
    const float tread = run / static_cast<float>(steps);
    for (int i = 0; i < steps; ++i) {
        const float h = rise * static_cast<float>(i + 1);
        const glm::vec3 c = alongX
            ? start + glm::vec3(tread * (static_cast<float>(i) + 0.5f), h * 0.5f, 0.0f)
            : start + glm::vec3(0.0f, h * 0.5f, tread * (static_cast<float>(i) + 0.5f));
        addBox(plan, ArchitecturalPrimitive::Operation::Add, role, c,
               alongX ? glm::vec3(tread, h, width) : glm::vec3(width, h, tread),
               "interior-stair", "stair-step", 0.18f);
    }
}

void ArchitecturalComponents::addColumnRow(ArchitecturalPlan& plan,
                                           ArchitecturalMaterialRole role,
                                           const glm::vec3& start, const glm::vec3& end,
                                           int count, float height, float diameter) {
    if (count <= 0) return;
    for (int i = 0; i < count; ++i) {
        const float t = count == 1 ? 0.5f : static_cast<float>(i) / static_cast<float>(count - 1);
        const glm::vec3 p = start + (end - start) * t;
        addCylinder(plan, ArchitecturalPrimitive::Operation::Add, role,
                    glm::vec3(p.x, p.y + height * 0.5f, p.z), diameter, height,
                    "columns", "column", 0.2f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, role,
               glm::vec3(p.x, p.y + height + 0.08f, p.z),
               glm::vec3(diameter * 1.6f, 0.16f, diameter * 1.6f),
               "columns", "capital", 0.2f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, role,
               glm::vec3(p.x, p.y + 0.08f, p.z),
               glm::vec3(diameter * 1.5f, 0.16f, diameter * 1.5f),
               "columns", "base", 0.2f);
    }
}

void ArchitecturalComponents::addEspigueiro(ArchitecturalPlan& plan,
                                            ArchitecturalMaterialRole stoneRole,
                                            ArchitecturalMaterialRole roofRole,
                                            const glm::vec3& center, float size) {
    const float w = size, d = size * 0.72f;
    const float chamberBottom = 0.95f;
    const float chamberHeight = 1.25f;
    // Four mushroom stones / posts.
    const float px = w * 0.32f, pz = d * 0.32f;
    for (int i = 0; i < 4; ++i) {
        const float sx = (i & 1) ? 1.0f : -1.0f;
        const float sz = (i & 2) ? 1.0f : -1.0f;
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(sx * px, 0.42f, sz * pz),
               glm::vec3(0.18f, 0.84f, 0.18f), "espigueiro", "mushroom-stone-post", 0.2f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(sx * px, 0.9f, sz * pz),
               glm::vec3(0.42f, 0.12f, 0.42f), "espigueiro", "mushroom-stone-slab", 0.2f);
    }
    // Slatted chamber: corner posts + slatted sides + base/top slabs.
    addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
           center + glm::vec3(0.0f, chamberBottom, 0.0f),
           glm::vec3(w, 0.12f, d), "espigueiro", "chamber-floor", 0.2f);
    for (int i = 0; i < 5; ++i) {
        const float y = chamberBottom + 0.12f + (chamberHeight - 0.12f) * (static_cast<float>(i) + 0.5f) / 5.0f;
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(0.0f, y, d * 0.5f - 0.06f),
               glm::vec3(w, 0.09f, 0.06f), "espigueiro", "front-slat", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(0.0f, y, -d * 0.5f + 0.06f),
               glm::vec3(w, 0.09f, 0.06f), "espigueiro", "back-slat", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(-w * 0.5f + 0.06f, y, 0.0f),
               glm::vec3(0.06f, 0.09f, d), "espigueiro", "left-slat", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(w * 0.5f - 0.06f, y, 0.0f),
               glm::vec3(0.06f, 0.09f, d), "espigueiro", "right-slat", 0.18f);
    }
    for (int i = 0; i < 4; ++i) {
        const float sx = (i & 1) ? 1.0f : -1.0f;
        const float sz = (i & 2) ? 1.0f : -1.0f;
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(sx * (w * 0.5f - 0.08f),
                                  chamberBottom + chamberHeight * 0.5f,
                                  sz * (d * 0.5f - 0.08f)),
               glm::vec3(0.14f, chamberHeight, 0.14f), "espigueiro", "corner-post", 0.18f);
    }
    const float roofTop = chamberBottom + chamberHeight;
    addPrism(plan, ArchitecturalPrimitive::Operation::Add, roofRole,
             center + glm::vec3(0.0f, roofTop + 0.22f, 0.0f),
             glm::vec3(w + 0.5f, 0.44f, d + 0.5f), "espigueiro", "stone-slab-roof", 0.22f);
}

void ArchitecturalComponents::addOutbuildingWing(ArchitecturalPlan& plan,
                                                 const ArchitecturalStyleProfile& profile,
                                                 const glm::vec3& center, float width,
                                                 float depth, float height,
                                                 float roofPitchDeg) {
    const float t = std::max(0.35f, profile.wallThicknessMin * 0.8f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.wallRole,
           center + glm::vec3(0.0f, 0.12f, 0.0f),
           glm::vec3(width + 0.25f, 0.24f, depth + 0.25f), "outbuilding", "wing-floor", 0.3f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.wallRole,
           center + glm::vec3(0.0f, height * 0.5f, depth * 0.5f - t * 0.5f),
           glm::vec3(width, height, t), "outbuilding", "wing-wall-south", 0.28f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.wallRole,
           center + glm::vec3(0.0f, height * 0.5f, -depth * 0.5f + t * 0.5f),
           glm::vec3(width, height, t), "outbuilding", "wing-wall-north", 0.28f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.wallRole,
           center + glm::vec3(-width * 0.5f + t * 0.5f, height * 0.5f, 0.0f),
           glm::vec3(t, height, depth), "outbuilding", "wing-wall-west", 0.28f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.wallRole,
           center + glm::vec3(width * 0.5f - t * 0.5f, height * 0.5f, 0.0f),
           glm::vec3(t, height, depth), "outbuilding", "wing-wall-east", 0.28f);
    // Door cut + timber door.
    addBox(plan, ArchitecturalPrimitive::Operation::Cut, profile.wallRole,
           center + glm::vec3(0.0f, 1.05f, depth * 0.5f),
           glm::vec3(1.25f, 2.05f, t + 0.25f), "outbuilding", "wing-door-cut", 0.18f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
           center + glm::vec3(0.0f, 1.02f, depth * 0.5f - 0.05f),
           glm::vec3(1.15f, 1.95f, 0.08f), "outbuilding", "wing-door", 0.18f);
    const float roofTop = height;
    const float rise = 0.5f * (depth + 0.5f) * std::tan(glm::radians(std::clamp(roofPitchDeg, 12.0f, 55.0f)));
    addPrism(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
             center + glm::vec3(0.0f, roofTop + rise * 0.5f, 0.0f),
             glm::vec3(width + 0.5f, rise, depth + 0.5f),
             "outbuilding", "wing-roof", 0.3f);
}

void ArchitecturalComponents::addEira(ArchitecturalPlan& plan, const glm::vec3& center,
                                      float width, float depth, ArchitecturalMaterialRole role) {
    addBox(plan, ArchitecturalPrimitive::Operation::Add, role,
           center + glm::vec3(0.0f, 0.04f, 0.0f), glm::vec3(width, 0.08f, depth),
           "eira", "threshing-floor", 0.35f);
}
void ArchitecturalComponents::addCistern(ArchitecturalPlan& plan, const glm::vec3& center,
                                         float radius, float height,
                                         ArchitecturalMaterialRole role) {
    addCylinder(plan, ArchitecturalPrimitive::Operation::Add, role,
                center + glm::vec3(0.0f, height * 0.5f, 0.0f), radius * 2.0f, height,
                "cistern", "cistern-wall", 0.25f);
    addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::Glass,
                center + glm::vec3(0.0f, height + 0.02f, 0.0f), radius * 1.75f, 0.08f,
                "cistern", "cistern-water", 0.25f);
}
void ArchitecturalComponents::addAzulejoBench(ArchitecturalPlan& plan,
                                              const glm::vec3& center, float width,
                                              float height, float depth) {
    addBox(plan, ArchitecturalPrimitive::Operation::Add,
           ArchitecturalMaterialRole::Azulejo,
           center + glm::vec3(0.0f, height * 0.5f, 0.0f),
           glm::vec3(width, height, depth), "azulejo-bench", "azulejo-seat", 0.2f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add,
           ArchitecturalMaterialRole::Azulejo,
           center + glm::vec3(0.0f, height + 0.45f, -depth * 0.5f + 0.05f),
           glm::vec3(width, 0.9f, 0.1f), "azulejo-bench", "azulejo-back", 0.2f);
}
void ArchitecturalComponents::addFountainBasin(ArchitecturalPlan& plan,
                                               const glm::vec3& center, float radius,
                                               float height, ArchitecturalMaterialRole stoneRole) {
    addCylinder(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
                center + glm::vec3(0.0f, height * 0.5f, 0.0f), radius * 2.0f, height,
                "fountain", "basin", 0.2f);
    addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::Glass,
                center + glm::vec3(0.0f, height + 0.015f, 0.0f), radius * 1.65f, 0.05f,
                "fountain", "water", 0.2f);
    addCylinder(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
                center + glm::vec3(0.0f, height + 0.35f, 0.0f), 0.22f, 0.7f,
                "fountain", "spout-pillar", 0.2f);
}
void ArchitecturalComponents::addHalfTimbering(ArchitecturalPlan& plan,
                                               float width, float depth, float floorY,
                                               float storeyHeight, float wallThickness,
                                               ArchitecturalMaterialRole timberRole) {
    const float beam = 0.14f;
    const float out = 0.03f;
    // Sill and head beams around perimeter.
    for (int level = 0; level < 2; ++level) {
        const float y = floorY + (level == 0 ? 0.12f : storeyHeight - 0.12f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(0.0f, y, depth * 0.5f + out),
               glm::vec3(width + 0.2f, beam, 0.1f), "timber-frame", "sill-beam-south", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(0.0f, y, -depth * 0.5f - out),
               glm::vec3(width + 0.2f, beam, 0.1f), "timber-frame", "sill-beam-north", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(-width * 0.5f - out, y, 0.0f),
               glm::vec3(0.1f, beam, depth + 0.2f), "timber-frame", "sill-beam-west", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(width * 0.5f + out, y, 0.0f),
               glm::vec3(0.1f, beam, depth + 0.2f), "timber-frame", "sill-beam-east", 0.18f);
    }
    const int postsX = std::max(3, static_cast<int>(width / 1.25f) + 1);
    for (int i = 0; i < postsX; ++i) {
        const float x = -width * 0.5f + width * static_cast<float>(i) / static_cast<float>(postsX - 1);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(x, floorY + storeyHeight * 0.5f, depth * 0.5f + out),
               glm::vec3(beam, storeyHeight, 0.1f), "timber-frame", "post-south", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(x, floorY + storeyHeight * 0.5f, -depth * 0.5f - out),
               glm::vec3(beam, storeyHeight, 0.1f), "timber-frame", "post-north", 0.18f);
    }
    const int postsZ = std::max(3, static_cast<int>(depth / 1.25f) + 1);
    for (int i = 0; i < postsZ; ++i) {
        const float z = -depth * 0.5f + depth * static_cast<float>(i) / static_cast<float>(postsZ - 1);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(-width * 0.5f - out, floorY + storeyHeight * 0.5f, z),
               glm::vec3(0.1f, storeyHeight, beam), "timber-frame", "post-west", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(width * 0.5f + out, floorY + storeyHeight * 0.5f, z),
               glm::vec3(0.1f, storeyHeight, beam), "timber-frame", "post-east", 0.18f);
    }
    (void)wallThickness;
}
