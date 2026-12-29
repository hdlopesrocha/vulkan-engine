#include "src/world/civilizations/ReligiousComponents.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/civilizations/ArchitecturalComponents.hpp"

namespace {
using Role = ArchitecturalMaterialRole;
using Op = ArchitecturalPrimitive::Operation;
void box(ArchitecturalPlan& p, Op op, Role role, const glm::vec3& c, const glm::vec3& s,
         const std::string& g, const std::string& l, float tile = 0.25f,
         const glm::vec3& rot = glm::vec3(0.0f)) {
    ArchitecturalComponents::addBox(p, op, role, c, s, g, l, tile, 0.05f, rot);
}
}  // namespace

void ReligiousComponents::addPortal(ArchitecturalPlan& plan,
                                    const ReligiousArchitectureProfile& profile,
                                    float x, float y, float z, float width, float height,
                                    float wallThickness, bool westFacing) {
    const float s = westFacing ? -1.0f : 1.0f;
    box(plan, Op::Cut, Role::StoneWall, {x, y + 0.5f * height, z},
        {width, height, wallThickness + 0.4f}, "openings-cut", "main-portal-cut", 0.18f);
    box(plan, Op::Add, profile.trimRole, {x, y + height + 0.28f, z - s * 0.05f},
        {width + 0.9f, 0.42f, wallThickness + 0.35f}, "portal", "portal-lintel-archivolt", 0.2f);
    box(plan, Op::Add, profile.trimRole, {x - width * 0.5f - 0.24f, y + 0.5f * height, z - s * 0.04f},
        {0.36f, height + 0.2f, wallThickness + 0.3f}, "portal", "portal-jamb-l", 0.2f);
    box(plan, Op::Add, profile.trimRole, {x + width * 0.5f + 0.24f, y + 0.5f * height, z - s * 0.04f},
        {0.36f, height + 0.2f, wallThickness + 0.3f}, "portal", "portal-jamb-r", 0.2f);
    // Tympanum/relief panel.
    box(plan, Op::Add, profile.trimRole, {x, y + height + 0.02f, z - s * 0.08f},
        {width * 0.86f, 0.54f, 0.18f}, "portal", "tympanum", 0.18f);
    if (profile.manualineOrnament || profile.decorationDensity > 0.6f) {
        for (int i = 0; i < 3; ++i) {
            const float off = (static_cast<float>(i) - 1.0f) * width * 0.26f;
            box(plan, Op::Add, profile.trimRole,
                {x + off, y + height + 0.62f + 0.1f * i, z - s * 0.06f},
                {0.24f, 0.9f + 0.25f * i, 0.18f}, "portal", "portal-finial", 0.18f);
        }
    }
    // Timber double door leaves inset.
    box(plan, Op::Add, Role::Timber, {x, y + 0.5f * height, z + s * 0.05f},
        {width - 0.12f, height - 0.08f, 0.09f}, "doors", "portal-door", 0.18f);
    // Steps.
    box(plan, Op::Add, profile.trimRole, {x, y - 0.09f, z - s * 0.55f},
        {width + 1.1f, 0.18f, 1.0f}, "steps", "portal-step", 0.25f);
}

void ReligiousComponents::addRoseWindow(ArchitecturalPlan& plan,
                                        const ReligiousArchitectureProfile& profile,
                                        float x, float y, float z, float radius,
                                        float wallThickness) {
    ArchitecturalPrimitive roseCut;
    roseCut.shape = ArchitecturalPrimitive::ShapeKind::Cylinder;
    roseCut.operation = Op::Cut; roseCut.material = Role::StoneWall;
    roseCut.center = {x, y, z};
    roseCut.size = {radius * 2.0f, wallThickness + 0.5f, radius * 2.0f};
    roseCut.rotationDeg = {0.0f, 90.0f, 0.0f};
    roseCut.tileSize = 0.16f; roseCut.group = "openings-cut"; roseCut.label = "rose-window-cut";
    plan.primitives.push_back(roseCut);
    // Glass disc (thin cylinder through wall).
    ArchitecturalPrimitive glass;
    glass.shape = ArchitecturalPrimitive::ShapeKind::Cylinder;
    glass.operation = Op::Add; glass.material = Role::Glass;
    glass.center = {x, y, z};
    glass.size = {radius * 1.86f, 0.08f, radius * 1.86f};
    glass.rotationDeg = {0.0f, 90.0f, 0.0f}; // cylinder axis along Z (pitch 90)
    glass.tileSize = 0.12f; glass.group = "rose-window"; glass.label = "rose-glass";
    plan.primitives.push_back(glass);
    // Stone ring/trim segments and tracery spokes.
    for (int i = 0; i < 8; ++i) {
        const float a = 2.0f * 3.14159265f * static_cast<float>(i) / 8.0f;
        const float r = radius * 0.56f;
        box(plan, Op::Add, profile.trimRole,
            {x + std::cos(a) * r, y + std::sin(a) * r, z},
            {radius * 0.12f, radius * 0.9f, 0.14f}, "rose-window", "rose-spoke", 0.16f,
            {0.0f, 0.0f, a * 57.2958f});
    }
    ArchitecturalComponents::addCylinder(plan, Op::Add, profile.trimRole,
        {x, y, z - 0.02f}, radius * 0.4f, 0.1f, "rose-window", "rose-hub", 0.15f);
}

void ReligiousComponents::addStainedWindow(ArchitecturalPlan& plan,
                                           const ReligiousArchitectureProfile& profile,
                                           ResidentialOpening::WallSide side,
                                           float alongPos, int bay, float sill,
                                           float width, float height,
                                           float W, float D, float t, bool pointed) {
    (void)bay;
    ResidentialOpening op;
    op.id = "church-window-" + std::to_string(plan.openings.size());
    op.kind = ResidentialOpening::Kind::Window;
    op.wall = side; op.width = width; op.height = height; op.wallThickness = t;
    op.sillHeight = sill; op.floorIndex = 0;
    const float y = 0.35f + sill;
    if (side == ResidentialOpening::WallSide::South)
        op.center = {alongPos, y, D * 0.5f - t * 0.5f};
    else if (side == ResidentialOpening::WallSide::North)
        op.center = {alongPos, y, -D * 0.5f + t * 0.5f};
    else if (side == ResidentialOpening::WallSide::East)
        op.center = {W * 0.5f - t * 0.5f, y, alongPos};
    else
        op.center = {-W * 0.5f + t * 0.5f, y, alongPos};
    plan.openings.push_back(op);
    ArchitecturalComponents::cutOpening(plan, op);
    ArchitecturalStyleProfile styleProxy;
    styleProxy.wallRole = profile.wallRole;
    styleProxy.trimRole = profile.trimRole;
    styleProxy.timberRole = Role::Timber;
    styleProxy.shutterForm = ArchitecturalStyleProfile::ShutterForm::None;
    styleProxy.regionId = profile.regionId;
    ArchitecturalComponents::addOpeningDetails(plan, op, styleProxy);
    if (pointed) {
        // Pointed arch head approximated with two angled trim blocks above the opening.
        const bool alongX = side == ResidentialOpening::WallSide::North ||
                            side == ResidentialOpening::WallSide::South;
        const float topY = op.center.y + height;
        const float sign = (side == ResidentialOpening::WallSide::South ||
                            side == ResidentialOpening::WallSide::East) ? 1.0f : -1.0f;
        for (int k = 0; k < 2; ++k) {
            const float dir = k == 0 ? -1.0f : 1.0f;
            const glm::vec3 c = alongX
                ? glm::vec3(op.center.x + dir * width * 0.25f, topY + 0.22f, op.center.z)
                : glm::vec3(op.center.x, topY + 0.22f, op.center.z + dir * width * 0.25f);
            const glm::vec3 s = alongX ? glm::vec3(width * 0.62f, 0.14f, t + 0.12f)
                                       : glm::vec3(t + 0.12f, 0.14f, width * 0.62f);
            box(plan, Op::Add, profile.trimRole, c, s, "pointed-arches",
                "pointed-arch-head", 0.2f,
                alongX ? glm::vec3(0.0f, 0.0f, dir * 32.0f) : glm::vec3(dir * 32.0f, 0.0f, 0.0f));
        }
        (void)sign;
    }
}

void ReligiousComponents::addButtress(ArchitecturalPlan& plan, Role role,
                                      const glm::vec3& center, float height, float width,
                                      float depth) {
    box(plan, Op::Add, role, center, {width, height, depth}, "buttresses", "buttress", 0.3f);
    box(plan, Op::Add, role, center + glm::vec3(0.0f, height + 0.35f, 0.0f),
        {width * 0.55f, 0.7f, depth * 0.55f}, "buttresses", "buttress-pinnacle", 0.25f);
}

void ReligiousComponents::addFlyingButtress(ArchitecturalPlan& plan, Role role,
                                            const glm::vec3& wallTop,
                                            const glm::vec3& pierTop, float height) {
    const glm::vec3 mid = 0.5f * (wallTop + pierTop);
    const glm::vec3 d = wallTop - pierTop;
    const float len = std::max(0.5f, glm::length(d));
    // Horizontal-ish flyer as a thin box between pier and clerestory.
    box(plan, Op::Add, role, mid + glm::vec3(0.0f, -0.15f * height, 0.0f),
        {len, 0.34f, 0.45f}, "flying-buttresses", "flyer", 0.3f);
    box(plan, Op::Add, role, pierTop + glm::vec3(0.0f, 0.6f * height, 0.0f),
        {0.75f, 1.2f * height, 0.75f}, "flying-buttresses", "pier", 0.3f);
}

void ReligiousComponents::addTower(ArchitecturalPlan& plan,
                                   const ReligiousArchitectureProfile& profile,
                                   const glm::vec3& base, float width, float depth,
                                   float height, bool belfryOpenings) {
    const float t = 0.55f;
    // Closed square tower shaft: 4 walls + intermediate stone bands.
    const Role role = profile.wallRole;
    box(plan, Op::Add, role, base + glm::vec3(0.0f, height * 0.5f, depth * 0.5f - t * 0.5f),
        {width, height, t}, "tower", "tower-wall-south", 0.32f);
    box(plan, Op::Add, role, base + glm::vec3(0.0f, height * 0.5f, -depth * 0.5f + t * 0.5f),
        {width, height, t}, "tower", "tower-wall-north", 0.32f);
    box(plan, Op::Add, role, base + glm::vec3(-width * 0.5f + t * 0.5f, height * 0.5f, 0.0f),
        {t, height, depth}, "tower", "tower-wall-west", 0.32f);
    box(plan, Op::Add, role, base + glm::vec3(width * 0.5f - t * 0.5f, height * 0.5f, 0.0f),
        {t, height, depth}, "tower", "tower-wall-east", 0.32f);
    const int bands = std::max(2, static_cast<int>(height / 7.0f));
    for (int i = 1; i < bands; ++i) {
        const float y = base.y + height * static_cast<float>(i) / static_cast<float>(bands);
        box(plan, Op::Add, profile.trimRole, {base.x, y, base.z},
            {width + 0.22f, 0.18f, depth + 0.22f}, "tower", "tower-stringcourse", 0.28f);
    }
    if (belfryOpenings) {
        const float belfryY = base.y + height * 0.78f;
        for (int side = 0; side < 4; ++side) {
            const bool alongX = side < 2;
            const float sign = (side % 2 == 0) ? 1.0f : -1.0f;
            const glm::vec3 c = alongX
                ? glm::vec3(base.x, belfryY, base.z + sign * (depth * 0.5f))
                : glm::vec3(base.x + sign * (width * 0.5f), belfryY, base.z);
            const glm::vec3 s = alongX ? glm::vec3(1.05f, 2.4f, t + 0.3f)
                                       : glm::vec3(t + 0.3f, 2.4f, 1.05f);
            box(plan, Op::Cut, Role::StoneWall, c, s, "openings-cut", "belfry-opening", 0.18f);
            box(plan, Op::Add, Role::Timber, c, alongX ? glm::vec3(0.9f, 0.16f, 0.35f)
                                                       : glm::vec3(0.35f, 0.16f, 0.9f),
                "tower", "belfry-louver", 0.18f);
        }
    }
    // Cap: pyramidal tile/slate spire or flat crenellated top.
    const float topY = base.y + height;
    if (profile.styleId == "portuguese-baroque" || profile.styleId == "italian-renaissance" ||
        profile.styleId == "byzantine") {
        box(plan, Op::Add, profile.trimRole, {base.x, topY + 0.15f, base.z},
            {width + 0.35f, 0.3f, depth + 0.35f}, "tower", "tower-cornice", 0.28f);
        ArchitecturalComponents::addPyramid(plan, Op::Add, profile.roofRole,
            {base.x, topY + 0.3f, base.z}, {width * 0.82f, std::min(5.5f, width * 1.3f), depth * 0.82f},
            "tower", "tower-spire", 0.28f);
        box(plan, Op::Add, profile.trimRole, {base.x, topY + 0.3f + std::min(5.5f, width * 1.3f) + 0.5f, base.z},
            {0.12f, 1.1f, 0.12f}, "tower", "tower-cross-v", 0.2f);
        box(plan, Op::Add, profile.trimRole, {base.x, topY + 0.3f + std::min(5.5f, width * 1.3f) + 0.65f, base.z},
            {0.55f, 0.12f, 0.12f}, "tower", "tower-cross-h", 0.2f);
    } else {
        ArchitecturalComponents::addPyramid(plan, Op::Add, profile.roofRole,
            {base.x, topY, base.z}, {width + 0.45f, std::max(2.5f, width * 0.9f), depth + 0.45f},
            "tower", "tower-spire", 0.3f);
    }
    // Add room metadata for tower base.
    ResidentialRoom room;
    room.id = "tower-" + std::to_string(plan.rooms.size());
    room.name = "Bell tower"; room.function = ResidentialRoom::Function::BellTower;
    room.min = {base.x - width * 0.5f + t, base.y, base.z - depth * 0.5f + t};
    room.max = {base.x + width * 0.5f - t, topY, base.z + depth * 0.5f - t};
    room.floorIndex = 0; room.accessible = false;
    plan.rooms.push_back(room);
}

void ReligiousComponents::addBellGable(ArchitecturalPlan& plan,
                                       const ReligiousArchitectureProfile& profile,
                                       const glm::vec3& base, float width, float height,
                                       float thickness) {
    const float y = base.y + height * 0.5f;
    box(plan, Op::Add, profile.wallRole, {base.x, y, base.z},
        {width, height, thickness}, "tower", "bell-gable", 0.28f);
    // Arch opening through gable.
    box(plan, Op::Cut, Role::StoneWall, {base.x, base.y + height * 0.68f, base.z},
        {width * 0.28f, height * 0.36f, thickness + 0.25f}, "openings-cut", "bell-gable-arch", 0.18f);
    // Bell.
    ArchitecturalComponents::addCylinder(plan, Op::Add, Role::Metal,
        {base.x, base.y + height * 0.64f, base.z}, width * 0.12f, width * 0.16f,
        "tower", "bell", 0.18f);
    // Cross on top.
    box(plan, Op::Add, profile.trimRole, {base.x, base.y + height + 0.45f, base.z},
        {0.13f, 1.0f, 0.13f}, "tower", "bell-gable-cross-v", 0.2f);
    box(plan, Op::Add, profile.trimRole, {base.x, base.y + height + 0.55f, base.z},
        {0.55f, 0.12f, 0.12f}, "tower", "bell-gable-cross-h", 0.2f);
}

void ReligiousComponents::addDome(ArchitecturalPlan& plan,
                                  const ReligiousArchitectureProfile& profile,
                                  const glm::vec3& center, float diameter,
                                  float drumHeight, float domeHeight) {
    ArchitecturalComponents::addCylinder(plan, Op::Add, profile.wallRole,
        {center.x, center.y + drumHeight * 0.5f, center.z}, diameter, drumHeight,
        "dome", "dome-drum", 0.3f);
    // Ring of drum windows (simple tall inset boxes represented by dark trim).
    const int windowCount = 8;
    for (int i = 0; i < windowCount; ++i) {
        const float a = 2.0f * 3.14159265f * static_cast<float>(i) / static_cast<float>(windowCount);
        const float r = diameter * 0.5f + 0.02f;
        box(plan, Op::Add, Role::Timber,
            {center.x + std::cos(a) * r, center.y + drumHeight * 0.55f,
             center.z + std::sin(a) * r},
            {0.55f, drumHeight * 0.42f, 0.12f}, "dome", "drum-window", 0.2f,
            {0.0f, 90.0f - a * 57.2958f, 0.0f});
    }
    ArchitecturalComponents::addBox(plan, Op::Add, profile.trimRole,
        {center.x, center.y + drumHeight + 0.05f, center.z},
        {diameter + 0.35f, 0.18f, diameter + 0.35f}, "dome", "dome-cornice", 0.3f);
    // Dome shell (ellipsoid half above cornice).
    ArchitecturalPrimitive dome;
    dome.shape = ArchitecturalPrimitive::ShapeKind::Ellipsoid;
    dome.operation = Op::Add; dome.material = profile.roofRole;
    dome.center = {center.x, center.y + drumHeight, center.z};
    dome.size = {diameter * 0.96f, domeHeight * 2.0f, diameter * 0.96f};
    dome.tileSize = 0.35f; dome.group = "dome"; dome.label = "dome-shell";
    plan.primitives.push_back(dome);
    // Lantern/cross.
    ArchitecturalComponents::addCylinder(plan, Op::Add, profile.wallRole,
        {center.x, center.y + drumHeight + domeHeight + 0.55f, center.z},
        diameter * 0.14f, 1.1f, "dome", "lantern", 0.2f);
    box(plan, Op::Add, profile.trimRole,
        {center.x, center.y + drumHeight + domeHeight + 1.65f, center.z},
        {0.12f, 1.1f, 0.12f}, "dome", "dome-cross-v", 0.2f);
    box(plan, Op::Add, profile.trimRole,
        {center.x, center.y + drumHeight + domeHeight + 1.85f, center.z},
        {0.55f, 0.12f, 0.12f}, "dome", "dome-cross-h", 0.2f);
}

void ReligiousComponents::addVaultRibs(ArchitecturalPlan& plan,
                                       const ReligiousArchitectureProfile& profile,
                                       float bayLength, int bays, float naveWidth,
                                       float eaveY, float zStart, bool transverseOnly) {
    const Role role = profile.vaultRole;
    for (int i = 0; i <= bays; ++i) {
        const float z = zStart + bayLength * static_cast<float>(i);
        // Transverse arch across nave.
        box(plan, Op::Add, role, {0.0f, eaveY - 0.25f, z},
            {naveWidth, 0.34f, 0.42f}, "vault-ribs", "transverse-arch", 0.28f);
        if (!transverseOnly && i < bays) {
            const float zc = z + bayLength * 0.5f;
            const float diag = std::sqrt(bayLength * bayLength + naveWidth * naveWidth);
            const float angle = std::atan2(naveWidth, bayLength) * 57.2958f;
            box(plan, Op::Add, role, {0.0f, eaveY - 0.18f, zc},
                {diag, 0.26f, 0.3f}, "vault-ribs", "diagonal-rib", 0.28f,
                {angle, 0.0f, 0.0f});
            box(plan, Op::Add, role, {0.0f, eaveY - 0.18f, zc},
                {diag, 0.26f, 0.3f}, "vault-ribs", "diagonal-rib", 0.28f,
                {-angle, 0.0f, 0.0f});
            if (profile.vaultKind == ReligiousArchitectureProfile::VaultKind::StarVault) {
                box(plan, Op::Add, role, {0.0f, eaveY - 0.12f, zc},
                    {bayLength * 0.95f, 0.18f, 0.22f}, "vault-ribs", "lierne-rib", 0.26f);
            }
        }
    }
}

void ReligiousComponents::addAltar(ArchitecturalPlan& plan,
                                   const ReligiousArchitectureProfile& profile,
                                   const glm::vec3& center, float width, float depth,
                                   float dais) {
    box(plan, Op::Add, profile.trimRole,
        {center.x, center.y + dais * 0.5f, center.z},
        {width + 1.4f, dais, depth + 1.2f}, "altar", "sanctuary-dais", 0.28f);
    const float altarY = center.y + dais;
    box(plan, Op::Add, profile.trimRole,
        {center.x, altarY + 0.5f, center.z},
        {width, 1.0f, depth * 0.6f}, "altar", "altar-table", 0.24f);
    box(plan, Op::Add, profile.trimRole,
        {center.x, altarY + 0.56f, center.z},
        {width + 0.25f, 0.1f, depth * 0.68f}, "altar", "altar-mensa", 0.24f);
    // Retable/reredos panel with columns.
    const float retH = profile.gildedRetable ? 4.2f : 3.0f;
    box(plan, Op::Add, profile.gildedRetable ? Role::Azulejo : profile.trimRole,
        {center.x, altarY + 0.6f + retH * 0.5f, center.z + depth * 0.75f},
        {width * 1.15f, retH, 0.26f}, "altar", "retable", 0.24f);
    for (int i = 0; i < 4; ++i) {
        const float x = center.x + (static_cast<float>(i) - 1.5f) * width * 0.3f;
        box(plan, Op::Add, profile.gildedRetable ? Role::Timber : profile.trimRole,
            {x, altarY + 0.6f + retH * 0.5f, center.z + depth * 0.88f},
            {0.16f, retH * 0.85f, 0.14f}, "altar", "retable-column", 0.2f);
    }
    box(plan, Op::Add, profile.trimRole,
        {center.x, altarY + 0.6f + retH + 0.25f, center.z + depth * 0.75f},
        {width * 1.3f, 0.35f, 0.4f}, "altar", "retable-pediment", 0.22f);
    // Crucifix/statue.
    box(plan, Op::Add, profile.trimRole,
        {center.x, altarY + 0.6f + retH * 0.6f, center.z + depth * 0.92f},
        {0.14f, 1.2f, 0.12f}, "altar", "altar-cross-v", 0.2f);
    box(plan, Op::Add, profile.trimRole,
        {center.x, altarY + 0.6f + retH * 0.72f, center.z + depth * 0.92f},
        {0.6f, 0.12f, 0.12f}, "altar", "altar-cross-h", 0.2f);
    if (profile.gildedRetable) {
        // Azulejo wainscot along sanctuary walls.
        box(plan, Op::Add, Role::Azulejo,
            {center.x, altarY + 0.75f, center.z - depth * 1.2f},
            {width * 2.2f, 1.3f, 0.1f}, "azulejo", "sanctuary-azulejo", 0.22f);
    }
}

void ReligiousComponents::addChoirStalls(ArchitecturalPlan& plan,
                                         const ReligiousArchitectureProfile& profile,
                                         float xCenter, float floorY, float z, float width,
                                         int rows) {
    (void)profile;
    for (int r = 0; r < rows; ++r) {
        const float zz = z + static_cast<float>(r) * 0.75f;
        box(plan, Op::Add, Role::Timber, {xCenter - width * 0.25f, floorY + 0.45f, zz},
            {width * 0.48f, 0.9f, 0.48f}, "choir-stalls", "choir-stall-l", 0.22f);
        box(plan, Op::Add, Role::Timber, {xCenter + width * 0.25f, floorY + 0.45f, zz},
            {width * 0.48f, 0.9f, 0.48f}, "choir-stalls", "choir-stall-r", 0.22f);
        box(plan, Op::Add, Role::Timber, {xCenter, floorY + 1.15f, zz - 0.32f},
            {width, 1.4f, 0.12f}, "choir-stalls", "choir-stall-back", 0.22f);
    }
}

void ReligiousComponents::addPulpit(ArchitecturalPlan& plan,
                                    const ReligiousArchitectureProfile& profile,
                                    const glm::vec3& base, float height) {
    ArchitecturalComponents::addCylinder(plan, Op::Add, profile.trimRole,
        {base.x, base.y + height * 0.4f, base.z}, 0.45f, height * 0.8f,
        "pulpit", "pulpit-stem", 0.2f);
    box(plan, Op::Add, Role::Timber, {base.x, base.y + height, base.z},
        {1.15f, 0.8f, 0.85f}, "pulpit", "pulpit-box", 0.2f);
    box(plan, Op::Add, Role::Timber, {base.x, base.y + height + 0.4f, base.z},
        {1.25f, 0.14f, 1.2f}, "pulpit", "pulpit-canopy", 0.2f);
}

void ReligiousComponents::addPews(ArchitecturalPlan& plan,
                                  const ReligiousArchitectureProfile& profile,
                                  float xCenter, float floorY, float zStart, float zEnd,
                                  float aisleClearWidth) {
    (void)profile;
    const float benchWidth = std::max(2.0f, aisleClearWidth - 2.4f);
    const float len = zEnd - zStart;
    if (len <= 1.0f) return;
    const int rows = std::clamp(static_cast<int>(len / 1.35f), 2, 16);
    for (int i = 0; i < rows; ++i) {
        const float z = zStart + (static_cast<float>(i) + 0.5f) * len / static_cast<float>(rows);
        box(plan, Op::Add, Role::Timber, {xCenter, floorY + 0.45f, z},
            {benchWidth, 0.55f, 0.42f}, "pews", "pew-bench", 0.24f);
        box(plan, Op::Add, Role::Timber, {xCenter, floorY + 0.75f, z - 0.26f},
            {benchWidth, 0.65f, 0.08f}, "pews", "pew-back", 0.24f);
    }
}

void ReligiousComponents::addCloister(ArchitecturalPlan& plan,
                                      const ReligiousArchitectureProfile& profile,
                                      const glm::vec3& origin, float size, float wallHeight,
                                      ArchitecturalMaterialRole roofRole) {
    const float t = 0.45f;
    const float walk = std::max(2.6f, size * 0.2f);
    const float half = size * 0.5f;
    // Cloister walkway floor (paved) around open garth.
    box(plan, Op::Add, profile.floorRole, {origin.x, origin.y + 0.1f, origin.z},
        {size, 0.2f, size}, "cloister", "cloister-floor", 0.35f);
    // Open garth soil/garden bed.
    box(plan, Op::Add, Role::Thatch, {origin.x, origin.y + 0.24f, origin.z},
        {size - 2.0f * walk, 0.18f, size - 2.0f * walk}, "cloister-garden", "garth-soil", 0.35f);
    // Garden quadrants with paths.
    const float g = size - 2.0f * walk;
    for (int i = 0; i < 4; ++i) {
        const float sx = (i & 1) ? 1.0f : -1.0f;
        const float sz = (i & 2) ? 1.0f : -1.0f;
        box(plan, Op::Add, Role::Plaster,
            {origin.x + sx * g * 0.24f, origin.y + 0.36f, origin.z + sz * g * 0.24f},
            {g * 0.36f, 0.14f, g * 0.36f}, "cloister-garden", "herb-bed", 0.3f);
        box(plan, Op::Add, Role::Thatch,
            {origin.x + sx * g * 0.24f, origin.y + 0.48f, origin.z + sz * g * 0.24f},
            {g * 0.26f, 0.18f, g * 0.26f}, "cloister-garden", "planting-bed", 0.3f);
    }
    // Central well/fountain.
    ArchitecturalComponents::addFountainBasin(plan, {origin.x, origin.y + 0.2f, origin.z},
        std::max(0.55f, size * 0.045f), 0.55f, profile.trimRole);
    // Cloister ambulatory roof (four lean-to slabs) and outer walls.
    const float roofY = origin.y + wallHeight;
    // Outer walls on 4 sides with t thickness.
    box(plan, Op::Add, profile.wallRole, {origin.x, origin.y + wallHeight * 0.5f, origin.z + half - t * 0.5f},
        {size, wallHeight, t}, "cloister", "cloister-wall-south", 0.3f);
    box(plan, Op::Add, profile.wallRole, {origin.x, origin.y + wallHeight * 0.5f, origin.z - half + t * 0.5f},
        {size, wallHeight, t}, "cloister", "cloister-wall-north", 0.3f);
    box(plan, Op::Add, profile.wallRole, {origin.x - half + t * 0.5f, origin.y + wallHeight * 0.5f, origin.z},
        {t, wallHeight, size}, "cloister", "cloister-wall-west", 0.3f);
    // East side open toward church/range: low wall arcade columns.
    // Cloister arcade: rows of columns facing garth on four sides.
    const float gh = g * 0.5f;
    const int cols = std::max(3, static_cast<int>(size / 3.2f));
    for (int side = 0; side < 4; ++side) {
        for (int i = 0; i < cols; ++i) {
            const float f = -gh + 2.0f * gh * (static_cast<float>(i) + 0.5f) / static_cast<float>(cols);
            glm::vec3 c = origin + glm::vec3(0.0f, 0.2f, 0.0f);
            if (side == 0) c += glm::vec3(f, 0.0f, gh);
            else if (side == 1) c += glm::vec3(f, 0.0f, -gh);
            else if (side == 2) c += glm::vec3(gh, 0.0f, f);
            else c += glm::vec3(-gh, 0.0f, f);
            ArchitecturalComponents::addColumnRow(plan, profile.trimRole, c, c, 1,
                wallHeight - 0.6f, 0.3f);
        }
    }
    // Cloister roofs (lean-to slabs with slight tilt) over walkway.
    for (int side = 0; side < 4; ++side) {
        const bool northSouth = side < 2;
        const float sign = (side % 2 == 0) ? 1.0f : -1.0f;
        const glm::vec3 c = northSouth
            ? origin + glm::vec3(0.0f, roofY + 0.2f, sign * (half - walk * 0.5f))
            : origin + glm::vec3(sign * (half - walk * 0.5f), roofY + 0.2f, 0.0f);
        const glm::vec3 s = northSouth ? glm::vec3(size + 0.5f, 0.2f, walk + 0.5f)
                                       : glm::vec3(walk + 0.5f, 0.2f, size + 0.5f);
        box(plan, Op::Add, roofRole, c, s, "cloister", "cloister-roof", 0.3f,
            northSouth ? glm::vec3(0.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 0.0f));
    }
    ResidentialRoom garth;
    garth.id = "cloister-garth"; garth.name = "Cloister garth";
    garth.function = ResidentialRoom::Function::Cloister;
    garth.min = {origin.x - g * 0.5f, origin.y + 0.2f, origin.z - g * 0.5f};
    garth.max = {origin.x + g * 0.5f, origin.y + 3.0f, origin.z + g * 0.5f};
    garth.floorIndex = 0; garth.openToSky = true; garth.accessible = true;
    plan.rooms.push_back(garth);
}

void ReligiousComponents::addMonasticRange(ArchitecturalPlan& plan,
                                           const ReligiousArchitectureProfile& profile,
                                           const glm::vec3& center, float width, float depth,
                                           float height, const std::string& label) {
    const float t = 0.42f;
    box(plan, Op::Add, profile.wallRole, {center.x, center.y + 0.12f, center.z},
        {width, 0.24f, depth}, "monastery", label + "-floor", 0.32f);
    box(plan, Op::Add, profile.wallRole, {center.x, center.y + height * 0.5f, center.z + depth * 0.5f - t * 0.5f},
        {width, height, t}, "monastery", label + "-wall-south", 0.28f);
    box(plan, Op::Add, profile.wallRole, {center.x, center.y + height * 0.5f, center.z - depth * 0.5f + t * 0.5f},
        {width, height, t}, "monastery", label + "-wall-north", 0.28f);
    box(plan, Op::Add, profile.wallRole, {center.x - width * 0.5f + t * 0.5f, center.y + height * 0.5f, center.z},
        {t, height, depth}, "monastery", label + "-wall-west", 0.28f);
    box(plan, Op::Add, profile.wallRole, {center.x + width * 0.5f - t * 0.5f, center.y + height * 0.5f, center.z},
        {t, height, depth}, "monastery", label + "-wall-east", 0.28f);
    box(plan, Op::Cut, Role::StoneWall, {center.x, center.y + 1.2f, center.z + depth * 0.5f},
        {1.2f, 2.2f, t + 0.3f}, "openings-cut", label + "-door-cut", 0.18f);
    box(plan, Op::Add, Role::Timber, {center.x, center.y + 1.15f, center.z + depth * 0.5f - 0.05f},
        {1.1f, 2.1f, 0.08f}, "doors", label + "-door", 0.18f);
    const float roofTop = center.y + height;
    const float rise = 0.5f * (depth + 0.5f) * std::tan(glm::radians(26.0f));
    ArchitecturalComponents::addPrism(plan, Op::Add, profile.roofRole,
        {center.x, roofTop + rise * 0.5f, center.z}, {width + 0.5f, rise, depth + 0.5f},
        "monastery", label + "-roof", 0.32f);
    // Windows on long sides.
    for (int i = 0; i < 2; ++i) {
        const float x = center.x + (static_cast<float>(i) - 0.5f) * width * 0.45f;
        box(plan, Op::Cut, Role::StoneWall, {x, center.y + 1.9f, center.z + depth * 0.5f},
            {0.8f, 1.35f, t + 0.3f}, "openings-cut", label + "-window-cut", 0.18f);
        box(plan, Op::Add, Role::Glass, {x, center.y + 1.9f, center.z + depth * 0.5f - 0.12f},
            {0.68f, 1.2f, 0.05f}, "glazing", label + "-window-glass", 0.16f);
    }
}
