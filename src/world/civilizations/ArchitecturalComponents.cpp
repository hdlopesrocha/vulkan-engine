#include "src/world/civilizations/ArchitecturalComponents.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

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
    ArchitecturalComponentStyle style;
    (void)addOpeningCut(plan, opening, style);
}
void ArchitecturalComponents::addOpeningDetails(ArchitecturalPlan& plan,
                                                const ResidentialOpening& opening,
                                                const ArchitecturalStyleProfile& profile) {
    OpeningParams params;
    params.archKind = opening.arched ? profile.componentStyle.arch
                                     : ArchitecturalComponentStyle::ArchKind::Flat;
    params.doubleDoor = profile.componentStyle.doubleDoors;
    params.ornamentDensity = profile.componentStyle.ornamentDensity;
    params.deepReveal = profile.componentStyle.deepReveals;
    params.frame = profile.componentStyle.framedWindows;
    params.revealDepth = profile.componentStyle.revealDepth;
    (void)addOpeningDetailsEx(plan, opening, profile, params);
}

float ArchitecturalComponents::addRoof(ArchitecturalPlan& plan,
                                       const ArchitecturalStyleProfile& profile,
                                       float width, float depth, float wallTop,
                                       float roofPitchDeg, float eaveOverhang) {
    RoofParams rp;
    rp.center = {0.0f, wallTop, 0.0f};
    rp.length = width;
    rp.span = depth;
    rp.ridgeAlongX = true;
    rp.pitchDeg = roofPitchDeg;
    rp.eaveOverhang = eaveOverhang;
    rp.form = profile.roofForm;
    rp.roofRole = profile.roofRole;
    rp.trimRole = profile.trimRole;
    rp.wallRole = profile.wallRole;
    rp.terraceRole = profile.floorRole;
    rp.id = "roof";
    rp.group = "roof";
    rp.tile = 0.3f;
    if (rp.form == ArchitecturalStyleProfile::RoofForm::CrossGable) {
        if (width > 8.0f) {
            rp.crossGable = true;
            rp.crossWingSpan = width * 0.42f;
            rp.crossWingLength = depth * 0.45f;
        }
    }
    float rise = 0.0f;
    (void)addRoofAssembly(plan, rp, &rise);
    return rise;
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
    const std::string id = "chimney/main";
    if (profile.chimneyForm == ArchitecturalStyleProfile::ChimneyForm::Algarve) {
        const float w = 0.62f;
        for (int i = 0; i < 4; ++i) {
            const float sx = (i & 1) ? 1.0f : -1.0f;
            const float sz = (i & 2) ? 1.0f : -1.0f;
            addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
                   base + glm::vec3(sx * (w * 0.5f - 0.07f), height * 0.5f, sz * (w * 0.5f - 0.07f)),
                   glm::vec3(0.14f, height, 0.14f), "chimney",
                   id + "/algarve-pier-" + std::to_string(i), 0.2f);
        }
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(0.0f, height + 0.08f, 0.0f),
               glm::vec3(w + 0.22f, 0.16f, w + 0.22f), "chimney",
               id + "/algarve-cap", 0.2f);
        addPyramid(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
                   base + glm::vec3(0.0f, height + 0.16f, 0.0f),
                   glm::vec3(w * 0.8f, 0.35f, w * 0.8f), "chimney",
                   id + "/algarve-crown", 0.2f);
        addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::RoofTile,
                    base + glm::vec3(0.0f, height + 0.62f, 0.0f), 0.18f, 0.5f,
                    "chimney", id + "/chimney-pot", 0.2f);
        return;
    }
    if (profile.chimneyForm == ArchitecturalStyleProfile::ChimneyForm::Alentejo) {
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(0.0f, height * 0.5f, 0.0f),
               glm::vec3(0.56f, height, 0.56f), "chimney", id + "/alentejo-stack", 0.22f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(0.0f, height + 0.12f, 0.0f),
               glm::vec3(0.92f, 0.24f, 0.92f), "chimney", id + "/alentejo-cap", 0.22f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(-0.32f, height + 0.42f, 0.0f),
               glm::vec3(0.14f, 0.4f, 0.72f), "chimney", id + "/alentejo-finial-l", 0.2f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(0.32f, height + 0.42f, 0.0f),
               glm::vec3(0.14f, 0.4f, 0.72f), "chimney", id + "/alentejo-finial-r", 0.2f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
               base + glm::vec3(0.0f, height + 0.68f, 0.0f),
               glm::vec3(0.86f, 0.14f, 0.86f), "chimney", id + "/alentejo-top", 0.2f);
        addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::RoofTile,
                    base + glm::vec3(0.0f, height + 0.9f, 0.0f), 0.2f, 0.48f,
                    "chimney", id + "/chimney-pot", 0.2f);
        return;
    }
    addBox(plan, ArchitecturalPrimitive::Operation::Add, body,
           base + glm::vec3(0.0f, height * 0.5f, 0.0f),
           glm::vec3(0.55f, height, 0.55f), "chimney", id + "/chimney-stack", 0.22f);
    if (profile.chimneyForm == ArchitecturalStyleProfile::ChimneyForm::Madeira) {
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
               base + glm::vec3(0.0f, height + 0.1f, 0.0f),
               glm::vec3(0.95f, 0.2f, 0.95f), "chimney", id + "/madeira-thatch-cap", 0.22f);
        addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::RoofTile,
                    base + glm::vec3(0.0f, height + 0.42f, 0.0f), 0.18f, 0.45f,
                    "chimney", id + "/chimney-pot", 0.2f);
    } else {
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
               base + glm::vec3(0.0f, height + 0.08f, 0.0f),
               glm::vec3(0.75f, 0.16f, 0.75f), "chimney", id + "/chimney-cap", 0.22f);
        addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::RoofTile,
                    base + glm::vec3(0.0f, height + 0.36f, 0.0f), 0.18f, 0.42f,
                    "chimney", id + "/chimney-pot", 0.2f);
    }
}

void ArchitecturalComponents::addExternalStoneStair(ArchitecturalPlan& plan,
                                                    const ArchitecturalStyleProfile& profile,
                                                    float wallX, float floorBase,
                                                    float storeyHeight, float depth,
                                                    float zCenter, bool doorOnSouth) {
    (void)doorOnSouth;
    const float direction = wallX < 0.0f ? 1.0f : -1.0f;
    const float startX = wallX - direction * 0.1f;
    const float stairWidth = 1.15f;
    const float zStair = zCenter - depth * 0.5f + stairWidth * 0.5f;
    StairParams sp;
    sp.start = {startX, floorBase, zStair};
    sp.direction = {direction, 0.0f, 0.0f};
    sp.width = stairWidth;
    sp.floorRise = storeyHeight;
    sp.maxRiser = 0.19f;
    sp.treadDepth = 0.28f;
    sp.landing = true;
    sp.landingLength = 1.3f;
    sp.landingThickness = 0.20f;
    sp.stepRole = profile.trimRole;
    sp.railRole = profile.timberRole;
    sp.id = "external-stair/main";
    sp.group = "external-stair";
    sp.tile = 0.2f;
    const Emission emission = addStair(plan, sp);
    if (!emission.valid()) return;
    // Low stone stair parapet along the outer edge (existing Minho sobrado
    // detail, consolidated through the stair component's deterministic dims).
    const int steps = std::max(1, static_cast<int>(std::ceil(storeyHeight / 0.19f)));
    const float run = 0.28f * static_cast<float>(steps);
    const float landingEdge = startX + direction * run;
    const float x0 = std::min(startX, landingEdge);
    const float x1 = std::max(startX, landingEdge);
    const float midX = 0.5f * (x0 + x1);
    const float length = std::max(0.8f, x1 - x0 + 0.5f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
           glm::vec3(midX, floorBase + 0.5f * storeyHeight - 0.35f, zCenter - depth * 0.5f + 0.08f),
           glm::vec3(length, 0.9f, 0.18f), "external-stair", "external-stair/main/parapet", 0.22f);
}

void ArchitecturalComponents::addBalcony(ArchitecturalPlan& plan,
                                         const ArchitecturalStyleProfile& profile,
                                         float width, float floorY, float zFront,
                                         float depth, float offsetX) {
    const std::string id = "balcony/main";
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
           glm::vec3(offsetX, floorY - 0.09f, zFront + 0.5f * depth),
           glm::vec3(width, 0.18f, depth), "balcony", id + "/slab", 0.25f);
    const float railH = 0.95f;
    const float railY = floorY + 0.5f * railH;
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
           glm::vec3(offsetX, railY, zFront + depth),
           glm::vec3(width, 0.07f, 0.09f), "balcony", id + "/rail-front", 0.18f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
           glm::vec3(offsetX - width * 0.5f + 0.05f, railY, zFront + 0.5f * depth),
           glm::vec3(0.08f, 0.08f, depth), "balcony", id + "/rail-left", 0.18f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
           glm::vec3(offsetX + width * 0.5f - 0.05f, railY, zFront + 0.5f * depth),
           glm::vec3(0.08f, 0.08f, depth), "balcony", id + "/rail-right", 0.18f);
    const int balusters = std::max(3, static_cast<int>(width / 0.24f));
    for (int i = 0; i <= balusters; ++i) {
        const float x = offsetX - width * 0.5f + width * static_cast<float>(i) / static_cast<float>(balusters);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
               glm::vec3(x, floorY + 0.45f, zFront + depth),
               glm::vec3(0.05f, 0.85f, 0.05f), "balcony",
               id + "/baluster-" + std::to_string(i), 0.18f);
    }
}

void ArchitecturalComponents::addVeranda(ArchitecturalPlan& plan,
                                         const ArchitecturalStyleProfile& profile,
                                         float width, float floorBase, float storeyHeight,
                                         float zFront, float depth, float offsetX) {
    const std::string id = "veranda/main";
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
           glm::vec3(offsetX, floorBase + 0.04f, zFront + 0.5f * depth),
           glm::vec3(width, 0.12f, depth), "veranda", id + "/floor", 0.25f);
    const float top = floorBase + storeyHeight;
    const float roofY = top - 0.12f;
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.roofRole,
           glm::vec3(offsetX, roofY, zFront + 0.5f * depth),
           glm::vec3(width + 0.4f, 0.14f, depth + 0.35f), "veranda", id + "/roof", 0.25f);
    const int posts = std::max(2, static_cast<int>(width / 2.4f) + 1);
    for (int i = 0; i < posts; ++i) {
        const float x = offsetX - width * 0.5f + width * static_cast<float>(i) / static_cast<float>(posts - 1);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
               glm::vec3(x, floorBase + 0.5f * storeyHeight, zFront + depth - 0.1f),
               glm::vec3(0.12f, storeyHeight, 0.12f), "veranda", id + "/post", 0.2f);
    }
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
           glm::vec3(offsetX, floorBase + 0.95f, zFront + depth - 0.07f),
           glm::vec3(width, 0.07f, 0.07f), "veranda", id + "/rail", 0.18f);
}

void ArchitecturalComponents::addHearth(ArchitecturalPlan& plan,
                                        const ArchitecturalStyleProfile& profile,
                                        const glm::vec3& center, float width) {
    if (!profile.hearth) return;
    const float h = 1.65f;
    const std::string id = "hearth/main";
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.wallRole,
           center + glm::vec3(0.0f, h * 0.5f, 0.0f),
           glm::vec3(width, h, 0.65f), "hearth", id + "/fireplace", 0.2f);
    addBox(plan, ArchitecturalPrimitive::Operation::Cut,
           ArchitecturalMaterialRole::StoneWall,
           center + glm::vec3(0.0f, 0.48f, 0.18f),
           glm::vec3(width * 0.55f, 0.72f, 0.5f), "hearth", id + "/firebox", 0.16f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.trimRole,
           center + glm::vec3(0.0f, h + 0.06f, 0.02f),
           glm::vec3(width + 0.28f, 0.14f, 0.82f), "hearth", id + "/mantel", 0.2f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::Azulejo,
           center + glm::vec3(0.0f, 0.42f, -0.3f),
           glm::vec3(width * 0.7f, 0.8f, 0.08f), "hearth", id + "/back", 0.18f);
}

void ArchitecturalComponents::addInteriorStair(ArchitecturalPlan& plan,
                                               ArchitecturalMaterialRole role,
                                               const glm::vec3& start,
                                               float floorRise, float run, float width,
                                               bool alongX) {
    StairParams sp;
    sp.start = start;
    sp.direction = alongX ? glm::vec3(1.0f, 0.0f, 0.0f)
                          : glm::vec3(0.0f, 0.0f, 1.0f);
    sp.width = width;
    sp.floorRise = floorRise;
    sp.run = run;
    sp.maxRiser = 0.19f;
    sp.treadDepth = 0.28f;
    sp.stepRole = role;
    sp.railRole = role;
    sp.landing = false;
    sp.id = "interior-stair/main";
    sp.group = "interior-stair";
    sp.tile = 0.18f;
    (void)addStair(plan, sp);
}

void ArchitecturalComponents::addColumnRow(ArchitecturalPlan& plan,
                                           ArchitecturalMaterialRole role,
                                           const glm::vec3& start, const glm::vec3& end,
                                           int count, float height, float diameter) {
    addColumnRow(plan, role, start, end, count, height, diameter,
                 ArchitecturalComponentStyle::ColumnOrder::Tuscan, role, "columns");
}

void ArchitecturalComponents::addColumnRow(ArchitecturalPlan& plan,
                                           ArchitecturalMaterialRole role,
                                           const glm::vec3& start, const glm::vec3& end,
                                           int count, float height, float diameter,
                                           ArchitecturalComponentStyle::ColumnOrder order,
                                           ArchitecturalMaterialRole capitalRole,
                                           const std::string& id) {
    if (count <= 0 || count > 128 || height <= 0.2f || diameter <= 0.03f) return;
    for (int i = 0; i < count; ++i) {
        const float t = count == 1 ? 0.5f : static_cast<float>(i) / static_cast<float>(count - 1);
        const glm::vec3 p = start + (end - start) * t;
        ColumnParams cp;
        cp.base = p;
        cp.height = height;
        cp.diameter = diameter;
        cp.depth = diameter;
        cp.order = order;
        cp.shaftRole = role;
        cp.baseRole = role;
        cp.capitalRole = capitalRole;
        char buffer[24];
        std::snprintf(buffer, sizeof(buffer), "%02d", i);
        cp.id = count == 1 ? id : id + "/column-" + buffer;
        cp.group = "columns";
        cp.tile = 0.2f;
        (void)addColumn(plan, cp);
    }
}

void ArchitecturalComponents::addEspigueiro(ArchitecturalPlan& plan,
                                            ArchitecturalMaterialRole stoneRole,
                                            ArchitecturalMaterialRole roofRole,
                                            const glm::vec3& center, float size) {
    if (size <= 0.2f) return;
    const std::string id = "espigueiro/main";
    const float w = size, d = size * 0.72f;
    const float chamberBottom = 0.95f;
    const float chamberHeight = 1.25f;
    const float px = w * 0.32f, pz = d * 0.32f;
    for (int i = 0; i < 4; ++i) {
        const float sx = (i & 1) ? 1.0f : -1.0f;
        const float sz = (i & 2) ? 1.0f : -1.0f;
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(sx * px, 0.42f, sz * pz),
               glm::vec3(0.18f, 0.84f, 0.18f), "espigueiro",
               id + "/mushroom-stone-post-" + std::to_string(i), 0.2f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(sx * px, 0.9f, sz * pz),
               glm::vec3(0.42f, 0.12f, 0.42f), "espigueiro",
               id + "/mushroom-stone-slab-" + std::to_string(i), 0.2f);
    }
    addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
           center + glm::vec3(0.0f, chamberBottom, 0.0f),
           glm::vec3(w, 0.12f, d), "espigueiro", id + "/chamber-floor", 0.2f);
    for (int i = 0; i < 5; ++i) {
        const float y = chamberBottom + 0.12f + (chamberHeight - 0.12f) * (static_cast<float>(i) + 0.5f) / 5.0f;
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(0.0f, y, d * 0.5f - 0.06f),
               glm::vec3(w, 0.09f, 0.06f), "espigueiro", id + "/front-slat", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(0.0f, y, -d * 0.5f + 0.06f),
               glm::vec3(w, 0.09f, 0.06f), "espigueiro", id + "/back-slat", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(-w * 0.5f + 0.06f, y, 0.0f),
               glm::vec3(0.06f, 0.09f, d), "espigueiro", id + "/left-slat", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(w * 0.5f - 0.06f, y, 0.0f),
               glm::vec3(0.06f, 0.09f, d), "espigueiro", id + "/right-slat", 0.18f);
    }
    for (int i = 0; i < 4; ++i) {
        const float sx = (i & 1) ? 1.0f : -1.0f;
        const float sz = (i & 2) ? 1.0f : -1.0f;
        addBox(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
               center + glm::vec3(sx * (w * 0.5f - 0.08f),
                                  chamberBottom + chamberHeight * 0.5f,
                                  sz * (d * 0.5f - 0.08f)),
               glm::vec3(0.14f, chamberHeight, 0.14f), "espigueiro", id + "/corner-post", 0.18f);
    }
    const float roofTop = chamberBottom + chamberHeight;
    addPrism(plan, ArchitecturalPrimitive::Operation::Add, roofRole,
             center + glm::vec3(0.0f, roofTop + 0.22f, 0.0f),
             glm::vec3(w + 0.5f, 0.44f, d + 0.5f), "espigueiro", id + "/stone-slab-roof", 0.22f);
}

void ArchitecturalComponents::addOutbuildingWing(ArchitecturalPlan& plan,
                                                 const ArchitecturalStyleProfile& profile,
                                                 const glm::vec3& center, float width,
                                                 float depth, float height,
                                                 float roofPitchDeg) {
    if (width <= 0.2f || depth <= 0.2f || height <= 0.4f) return;
    const float t = std::max(0.25f, std::min(0.60f, profile.wallThicknessMin * 0.8f));
    if (width <= 2.0f * t + 0.2f || depth <= 2.0f * t + 0.2f) return;
    const float floorBase = center.y;
    const float floorTop = center.y + 0.24f;
    FoundationParams fp;
    fp.center = {center.x, floorBase, center.z};
    fp.width = width;
    fp.depth = depth;
    fp.wallThickness = t;
    fp.floorY = floorTop;
    fp.footingThickness = 0.22f;
    fp.plinthOverhang = 0.03f;
    fp.footingOverhang = 0.15f;
    fp.floorThickness = 0.16f;
    fp.plinthCourses = 1;
    fp.steppedFooting = false;
    fp.floorSlab = true;
    fp.footingRole = profile.wallRole;
    fp.plinthRole = profile.wallRole;
    fp.floorRole = profile.floorRole;
    fp.id = "outbuilding/wing/foundation";
    fp.group = "outbuilding";
    fp.tile = 0.3f;
    (void)addFoundation(plan, fp);
    const float wallHeight = height - 0.24f;
    WallParams wp;
    wp.center = {center.x, floorBase, center.z};
    wp.length = width;
    wp.height = wallHeight;
    wp.thickness = t;
    wp.alongX = true;
    wp.wallRole = profile.wallRole;
    wp.group = "outbuilding";
    wp.tile = 0.28f;
    wp.center = {center.x, floorTop, center.z + depth * 0.5f - t * 0.5f};
    wp.id = "outbuilding/wing/wall-south";
    (void)addWall(plan, wp);
    wp.center = {center.x, floorTop, center.z - depth * 0.5f + t * 0.5f};
    wp.id = "outbuilding/wing/wall-north";
    (void)addWall(plan, wp);
    wp.length = depth;
    wp.alongX = false;
    wp.center = {center.x - width * 0.5f + t * 0.5f, floorTop, center.z};
    wp.id = "outbuilding/wing/wall-west";
    (void)addWall(plan, wp);
    wp.center = {center.x + width * 0.5f - t * 0.5f, floorTop, center.z};
    wp.id = "outbuilding/wing/wall-east";
    (void)addWall(plan, wp);
    // Door cut + timber leaf on the south wall.
    addBox(plan, ArchitecturalPrimitive::Operation::Cut, profile.wallRole,
           center + glm::vec3(0.0f, 1.05f, depth * 0.5f),
           glm::vec3(1.25f, 2.05f, t + 0.25f), "outbuilding", "outbuilding/wing/door-cut", 0.18f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add, profile.timberRole,
           center + glm::vec3(0.0f, 1.02f, depth * 0.5f - 0.05f),
           glm::vec3(1.15f, 1.95f, 0.08f), "outbuilding", "outbuilding/wing/door", 0.18f);
    RoofParams rp;
    rp.center = {center.x, center.y + height, center.z};
    rp.length = width;
    rp.span = depth;
    rp.ridgeAlongX = true;
    rp.pitchDeg = roofPitchDeg;
    rp.eaveOverhang = 0.25f;
    rp.form = ArchitecturalStyleProfile::RoofForm::Gable;
    rp.roofRole = profile.roofRole;
    rp.trimRole = profile.trimRole;
    rp.wallRole = profile.wallRole;
    rp.terraceRole = profile.floorRole;
    rp.gableVerge = false;
    rp.id = "outbuilding/wing/roof";
    rp.group = "outbuilding";
    rp.tile = 0.3f;
    (void)addRoofAssembly(plan, rp, nullptr);
}

void ArchitecturalComponents::addEira(ArchitecturalPlan& plan, const glm::vec3& center,
                                      float width, float depth, ArchitecturalMaterialRole role) {
    addBox(plan, ArchitecturalPrimitive::Operation::Add, role,
           center + glm::vec3(0.0f, 0.04f, 0.0f), glm::vec3(width, 0.08f, depth),
           "eira", "eira/main/threshing-floor", 0.35f);
}
void ArchitecturalComponents::addCistern(ArchitecturalPlan& plan, const glm::vec3& center,
                                         float radius, float height,
                                         ArchitecturalMaterialRole role) {
    addCylinder(plan, ArchitecturalPrimitive::Operation::Add, role,
                center + glm::vec3(0.0f, height * 0.5f, 0.0f), radius * 2.0f, height,
                "cistern", "cistern/main/wall", 0.25f);
    addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::Glass,
                center + glm::vec3(0.0f, height + 0.02f, 0.0f), radius * 1.75f, 0.08f,
                "cistern", "cistern/main/water", 0.25f);
}
void ArchitecturalComponents::addAzulejoBench(ArchitecturalPlan& plan,
                                              const glm::vec3& center, float width,
                                              float height, float depth) {
    addBox(plan, ArchitecturalPrimitive::Operation::Add,
           ArchitecturalMaterialRole::Azulejo,
           center + glm::vec3(0.0f, height * 0.5f, 0.0f),
           glm::vec3(width, height, depth), "azulejo-bench", "azulejo-bench/seat", 0.2f);
    addBox(plan, ArchitecturalPrimitive::Operation::Add,
           ArchitecturalMaterialRole::Azulejo,
           center + glm::vec3(0.0f, height + 0.45f, -depth * 0.5f + 0.05f),
           glm::vec3(width, 0.9f, 0.1f), "azulejo-bench", "azulejo-bench/back", 0.2f);
}
void ArchitecturalComponents::addFountainBasin(ArchitecturalPlan& plan,
                                               const glm::vec3& center, float radius,
                                               float height, ArchitecturalMaterialRole stoneRole) {
    addCylinder(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
                center + glm::vec3(0.0f, height * 0.5f, 0.0f), radius * 2.0f, height,
                "fountain", "fountain/basin", 0.2f);
    addCylinder(plan, ArchitecturalPrimitive::Operation::Add, ArchitecturalMaterialRole::Glass,
                center + glm::vec3(0.0f, height + 0.015f, 0.0f), radius * 1.65f, 0.05f,
                "fountain", "fountain/water", 0.2f);
    addCylinder(plan, ArchitecturalPrimitive::Operation::Add, stoneRole,
                center + glm::vec3(0.0f, height + 0.35f, 0.0f), 0.22f, 0.7f,
                "fountain", "fountain/spout-pillar", 0.2f);
}
void ArchitecturalComponents::addHalfTimbering(ArchitecturalPlan& plan,
                                               float width, float depth, float floorY,
                                               float storeyHeight, float wallThickness,
                                               ArchitecturalMaterialRole timberRole) {
    const float beam = 0.14f;
    const float out = 0.03f;
    for (int level = 0; level < 2; ++level) {
        const float y = floorY + (level == 0 ? 0.12f : storeyHeight - 0.12f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(0.0f, y, depth * 0.5f + out),
               glm::vec3(width + 0.2f, beam, 0.1f), "timber-frame", "timber-frame/sill-beam-south", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(0.0f, y, -depth * 0.5f - out),
               glm::vec3(width + 0.2f, beam, 0.1f), "timber-frame", "timber-frame/sill-beam-north", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(-width * 0.5f - out, y, 0.0f),
               glm::vec3(0.1f, beam, depth + 0.2f), "timber-frame", "timber-frame/sill-beam-west", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(width * 0.5f + out, y, 0.0f),
               glm::vec3(0.1f, beam, depth + 0.2f), "timber-frame", "timber-frame/sill-beam-east", 0.18f);
    }
    const int postsX = std::max(3, static_cast<int>(width / 1.25f) + 1);
    for (int i = 0; i < postsX; ++i) {
        const float x = -width * 0.5f + width * static_cast<float>(i) / static_cast<float>(postsX - 1);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(x, floorY + storeyHeight * 0.5f, depth * 0.5f + out),
               glm::vec3(beam, storeyHeight, 0.1f), "timber-frame", "timber-frame/post-south", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(x, floorY + storeyHeight * 0.5f, -depth * 0.5f - out),
               glm::vec3(beam, storeyHeight, 0.1f), "timber-frame", "timber-frame/post-north", 0.18f);
    }
    const int postsZ = std::max(3, static_cast<int>(depth / 1.25f) + 1);
    for (int i = 0; i < postsZ; ++i) {
        const float z = -depth * 0.5f + depth * static_cast<float>(i) / static_cast<float>(postsZ - 1);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(-width * 0.5f - out, floorY + storeyHeight * 0.5f, z),
               glm::vec3(0.1f, storeyHeight, beam), "timber-frame", "timber-frame/post-west", 0.18f);
        addBox(plan, ArchitecturalPrimitive::Operation::Add, timberRole,
               glm::vec3(width * 0.5f + out, floorY + storeyHeight * 0.5f, z),
               glm::vec3(0.1f, storeyHeight, beam), "timber-frame", "timber-frame/post-east", 0.18f);
    }
    (void)wallThickness;
}
