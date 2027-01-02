#include "src/world/civilizations/ReligiousComponents.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "src/world/civilizations/ArchitecturalComponents.hpp"

namespace {
using Role = ArchitecturalMaterialRole;
using Op = ArchitecturalPrimitive::Operation;
using ArchKind = ArchitecturalComponentStyle::ArchKind;
using Order = ArchitecturalComponentStyle::ColumnOrder;

void box(ArchitecturalPlan& p, Op op, Role role, const glm::vec3& c, const glm::vec3& s,
         const std::string& g, const std::string& l, float tile = 0.25f,
         const glm::vec3& rot = glm::vec3(0.0f)) {
    ArchitecturalComponents::addBox(p, op, role, c, s, g, l, tile, 0.05f, rot);
}
std::string twoDigits(int value) {
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%02d", value);
    return buffer;
}
ArchitecturalStyleProfile styleProxyFor(const ReligiousArchitectureProfile& profile) {
    ArchitecturalStyleProfile s;
    s.styleId = profile.styleId;
    s.regionId = profile.regionId;
    s.wallRole = profile.wallRole;
    s.upperWallRole = profile.wallRole;
    s.roofRole = profile.roofRole;
    s.floorRole = profile.floorRole;
    s.trimRole = profile.trimRole;
    s.timberRole = Role::Timber;
    s.accentRole = profile.accentRole;
    s.shutterForm = ArchitecturalStyleProfile::ShutterForm::None;
    s.componentStyle = profile.componentStyle;
    s.ornamentDensity = profile.decorationDensity;
    return s;
}
ArchKind archKindFor(const ReligiousArchitectureProfile& profile) {
    if (profile.componentStyle.arch != ArchKind::Flat)
        return profile.componentStyle.arch;
    if (profile.pointedArches) return ArchKind::Pointed;
    if (profile.horseshoeArches) return ArchKind::Horseshoe;
    if (profile.roundArches) return ArchKind::Semicircular;
    return ArchKind::Flat;
}
std::string nextUniqueId(const ArchitecturalPlan& plan, const std::string& group,
                         const std::string& prefix, const std::string& suffix) {
    int count = 0;
    for (const auto& p : plan.primitives) {
        if (p.group == group && p.label.rfind(prefix, 0) == 0) ++count;
    }
    return prefix + std::to_string(count) + suffix;
}
}  // namespace

void ReligiousComponents::addPortal(ArchitecturalPlan& plan,
                                    const ReligiousArchitectureProfile& profile,
                                    float x, float y, float z, float width, float height,
                                    float wallThickness, bool westFacing) {
    ArchitecturalComponents::PortalParams pp;
    pp.center = {x, y, z};
    pp.width = width;
    pp.height = height;
    pp.wallThickness = wallThickness;
    pp.westFacing = westFacing;
    pp.style = profile.componentStyle;
    pp.style.arch = archKindFor(profile);
    pp.trimRole = profile.trimRole;
    pp.timberRole = Role::Timber;
    pp.stepRole = profile.trimRole;
    pp.withDoor = true;
    pp.doubleDoor = profile.componentStyle.doubleDoors || profile.manualineOrnament ||
                    profile.styleId == "portuguese-baroque" || profile.styleId == "baroque";
    pp.tympanum = true;
    pp.steps = 1;
    pp.stepDepth = 1.0f;
    pp.ornament = profile.manualineOrnament || profile.decorationDensity > 0.3f;
    pp.ornamentDensity = profile.manualineOrnament ? 0.95f
                                                   : std::clamp(profile.decorationDensity, 0.2f, 1.0f);
    pp.addOpeningRecord = true;
    pp.id = "portal/main";
    pp.cutLabel = "main-portal";
    pp.group = "portal";
    pp.tile = 0.2f;
    (void)ArchitecturalComponents::addPortal(plan, pp);
}

void ReligiousComponents::addRoseWindow(ArchitecturalPlan& plan,
                                        const ReligiousArchitectureProfile& profile,
                                        float x, float y, float z, float radius,
                                        float wallThickness) {
    if (radius <= 0.05f || wallThickness <= 0.05f) return;
    const std::string id = "rose-window/main";
    ArchitecturalPrimitive roseCut;
    roseCut.shape = ArchitecturalPrimitive::ShapeKind::Cylinder;
    roseCut.operation = Op::Cut; roseCut.material = Role::StoneWall;
    roseCut.center = {x, y, z};
    roseCut.size = {radius * 2.0f, wallThickness + 0.5f, radius * 2.0f};
    roseCut.rotationDeg = {0.0f, 90.0f, 0.0f};
    roseCut.tileSize = 0.16f; roseCut.group = "openings-cut";
    roseCut.label = "rose-window-cut";
    plan.primitives.push_back(roseCut);
    ArchitecturalPrimitive glass;
    glass.shape = ArchitecturalPrimitive::ShapeKind::Cylinder;
    glass.operation = Op::Add; glass.material = Role::Glass;
    glass.center = {x, y, z};
    glass.size = {radius * 1.86f, 0.08f, radius * 1.86f};
    glass.rotationDeg = {0.0f, 90.0f, 0.0f};
    glass.tileSize = 0.12f; glass.group = "rose-window"; glass.label = id + "/glass";
    plan.primitives.push_back(glass);
    for (int i = 0; i < 8; ++i) {
        const float a = 2.0f * 3.14159265f * static_cast<float>(i) / 8.0f;
        const float r = radius * 0.56f;
        box(plan, Op::Add, profile.trimRole,
            {x + std::cos(a) * r, y + std::sin(a) * r, z},
            {radius * 0.12f, radius * 0.9f, 0.14f}, "rose-window",
            id + "/spoke-" + twoDigits(i), 0.16f,
            {0.0f, 0.0f, a * 57.2958f});
        // Outer stone ring segment (tangent box around the perimeter).
        const float ra = radius * 0.96f;
        box(plan, Op::Add, profile.trimRole,
            {x + std::cos(a) * ra, y + std::sin(a) * ra, z},
            {0.15f, radius * 0.22f, 0.20f}, "rose-window",
            id + "/ring-" + twoDigits(i), 0.16f,
            {0.0f, 0.0f, a * 57.2958f + 90.0f});
    }
    ArchitecturalComponents::addCylinder(plan, Op::Add, profile.trimRole,
        {x, y, z - 0.02f}, radius * 0.4f, 0.1f, "rose-window", id + "/hub", 0.15f);
}

void ReligiousComponents::addStainedWindow(ArchitecturalPlan& plan,
                                           const ReligiousArchitectureProfile& profile,
                                           ResidentialOpening::WallSide side,
                                           float alongPos, int bay, float sill,
                                           float width, float height,
                                           float W, float D, float t, bool pointed) {
    if (width <= 0.2f || height <= 0.6f || t <= 0.05f) return;
    std::string prefix = "nave";
    int effectiveBay = bay;
    if (bay >= 200) { prefix = "transept"; effectiveBay = bay - 200; }
    else if (bay >= 100) { prefix = "clerestory"; effectiveBay = bay - 100; }
    const std::string sideName = residentialWallSideName(side);
    ResidentialOpening op;
    op.id = prefix + "/" + sideName + "-wall/window-bay-" + twoDigits(effectiveBay);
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
    const ArchKind kind = archKindFor(profile);
    op.arched = (pointed || kind != ArchKind::Flat) &&
                ArchitecturalComponents::archFits(kind, width, height);
    op.hasShutters = false;
    op.latticeShutters = false;
    plan.openings.push_back(op);
    ArchitecturalComponents::addOpeningCut(plan, op, profile.componentStyle);
    ArchitecturalStyleProfile proxy = styleProxyFor(profile);
    ArchitecturalComponents::OpeningParams params;
    params.archKind = op.arched ? kind : ArchKind::Flat;
    params.deepReveal = true;
    params.surround = true;
    params.frame = true;
    params.mullions = width >= 0.55f;
    params.shuttersFollowOpening = false;
    params.threshold = false;
    params.ornament = profile.stainedGlass || profile.decorationDensity > 0.25f;
    params.ornamentDensity = profile.componentStyle.ornamentDensity;
    (void)ArchitecturalComponents::addOpeningDetailsEx(plan, op, proxy, params);
}

void ReligiousComponents::addButtress(ArchitecturalPlan& plan, Role role,
                                      const glm::vec3& center, float height, float width,
                                      float depth, const std::string& id) {
    if (height <= 0.1f || width <= 0.05f || depth <= 0.05f) return;
    const std::string bid = id.empty()
        ? nextUniqueId(plan, "buttresses", "buttresses/buttress-", "")
        : id;
    ArchitecturalComponents::ColumnParams cp;
    cp.base = {center.x, center.y - 0.5f * height, center.z};
    cp.height = height;
    cp.diameter = width;
    cp.depth = depth;
    cp.order = Order::Romanesque;
    cp.square = true;
    cp.shaftRole = role;
    cp.baseRole = role;
    cp.capitalRole = role;
    cp.id = bid;
    cp.group = "buttresses";
    cp.tile = 0.3f;
    (void)ArchitecturalComponents::addColumn(plan, cp);
    box(plan, Op::Add, role, center + glm::vec3(0.0f, height * 0.5f + 0.35f, 0.0f),
        {width * 0.55f, 0.7f, depth * 0.55f}, "buttresses", bid + "/pinnacle", 0.25f);
}

void ReligiousComponents::addFlyingButtress(ArchitecturalPlan& plan, Role role,
                                            const glm::vec3& wallTop,
                                            const glm::vec3& pierTop, float height,
                                            const std::string& id) {
    if (height <= 0.1f) return;
    const std::string bid = id.empty()
        ? nextUniqueId(plan, "flying-buttresses", "flying-buttresses/flyer-", "")
        : id;
    const glm::vec3 mid = 0.5f * (wallTop + pierTop);
    const glm::vec3 d = wallTop - pierTop;
    const float len = std::max(0.5f, glm::length(d));
    box(plan, Op::Add, role, mid + glm::vec3(0.0f, -0.15f * height, 0.0f),
        {len, 0.34f, 0.45f}, "flying-buttresses", bid + "/flyer", 0.3f);
    box(plan, Op::Add, role, pierTop + glm::vec3(0.0f, 0.6f * height, 0.0f),
        {0.75f, 1.2f * height, 0.75f}, "flying-buttresses", bid + "/pier", 0.3f);
}

void ReligiousComponents::addTower(ArchitecturalPlan& plan,
                                   const ReligiousArchitectureProfile& profile,
                                   const glm::vec3& base, float width, float depth,
                                   float height, bool belfryOpenings,
                                   const std::string& id) {
    if (width <= 0.2f || depth <= 0.2f || height <= 0.5f) return;
    const std::string tid = id.empty() ? "tower/main" : id;
    const float t = 0.55f;
    const Role role = profile.wallRole;
    ArchitecturalComponents::WallParams wp;
    wp.height = height;
    wp.thickness = t;
    wp.wallRole = role;
    wp.baseRole = profile.trimRole;
    wp.baseCourse = true;
    wp.baseHeight = 0.45f;
    wp.baseProjection = 0.03f;
    wp.group = "tower";
    wp.tile = 0.32f;
    wp.center = {base.x, base.y, base.z + depth * 0.5f - t * 0.5f};
    wp.length = width; wp.alongX = true;
    wp.id = tid + "/wall-south";
    ArchitecturalComponents::addWall(plan, wp);
    wp.center = {base.x, base.y, base.z - depth * 0.5f + t * 0.5f};
    wp.id = tid + "/wall-north";
    ArchitecturalComponents::addWall(plan, wp);
    wp.center = {base.x - width * 0.5f + t * 0.5f, base.y, base.z};
    wp.length = depth; wp.alongX = false;
    wp.id = tid + "/wall-west";
    ArchitecturalComponents::addWall(plan, wp);
    wp.center = {base.x + width * 0.5f - t * 0.5f, base.y, base.z};
    wp.id = tid + "/wall-east";
    ArchitecturalComponents::addWall(plan, wp);
    const int bands = std::max(2, static_cast<int>(height / 7.0f));
    for (int i = 1; i < bands; ++i) {
        const float y = base.y + height * static_cast<float>(i) / static_cast<float>(bands);
        ArchitecturalComponents::OrnamentParams op;
        op.kind = ArchitecturalComponents::OrnamentParams::Kind::StringCourse;
        op.center = {base.x, y, base.z};
        op.length = width + 0.22f;
        op.height = 0.18f;
        op.depth = depth + 0.22f;
        op.alongX = true;
        op.primaryRole = profile.trimRole;
        op.secondaryRole = profile.trimRole;
        op.id = tid + "/string-course-" + twoDigits(i);
        op.group = "tower";
        op.tile = 0.28f;
        (void)ArchitecturalComponents::addOrnament(plan, op);
    }
    if (belfryOpenings) {
        const float belfryY = base.y + height * 0.78f;
        const ArchKind kind = archKindFor(profile);
        for (int side = 0; side < 4; ++side) {
            const bool alongX = side < 2;
            const float sign = (side % 2 == 0) ? 1.0f : -1.0f;
            const glm::vec3 c = alongX
                ? glm::vec3(base.x, belfryY, base.z + sign * (depth * 0.5f))
                : glm::vec3(base.x + sign * (width * 0.5f), belfryY, base.z);
            const float span = 1.05f;
            const float h = 2.4f;
            if (ArchitecturalComponents::archFits(kind, span, h)) {
                ArchitecturalComponents::ArchParams ap;
                ap.center = {c.x, belfryY - 0.5f * h, c.z};
                ap.width = span;
                ap.height = h;
                ap.depth = t;
                ap.alongX = alongX;
                ap.kind = kind;
                ap.wallRole = Role::StoneWall;
                ap.trimRole = profile.trimRole;
                ap.cutOpening = true;
                ap.ring = true;
                ap.ringThickness = 0.16f;
                ap.ringProjection = 0.04f;
                ap.imposts = true;
                ap.keystone = true;
                ap.id = tid + "/belfry-" + std::to_string(side);
                ap.group = "tower";
                ap.cutLabel = tid + "/belfry-" + std::to_string(side) + "/cut";
                ap.tile = 0.18f;
                (void)ArchitecturalComponents::addArch(plan, ap);
            } else {
                box(plan, Op::Cut, Role::StoneWall, c,
                    alongX ? glm::vec3(span, h, t + 0.3f)
                           : glm::vec3(t + 0.3f, h, span),
                    "openings-cut", tid + "/belfry-" + std::to_string(side) + "/cut", 0.18f);
            }
            box(plan, Op::Add, Role::Timber, c,
                alongX ? glm::vec3(0.9f, 0.16f, 0.35f)
                       : glm::vec3(0.35f, 0.16f, 0.9f),
                "tower", tid + "/belfry-louver-" + std::to_string(side), 0.18f);
        }
    }
    const float topY = base.y + height;
    if (profile.styleId == "portuguese-baroque" || profile.styleId == "italian-renaissance" ||
        profile.styleId == "byzantine") {
        ArchitecturalComponents::OrnamentParams op;
        op.kind = ArchitecturalComponents::OrnamentParams::Kind::Cornice;
        op.center = {base.x, topY + 0.15f, base.z};
        op.length = width + 0.35f;
        op.height = 0.30f;
        op.depth = depth + 0.35f;
        op.alongX = true;
        op.primaryRole = profile.trimRole;
        op.secondaryRole = profile.trimRole;
        op.id = tid + "/cornice";
        op.group = "tower";
        op.tile = 0.28f;
        (void)ArchitecturalComponents::addOrnament(plan, op);
        const float spireH = std::min(5.5f, width * 1.3f);
        ArchitecturalComponents::addPyramid(plan, Op::Add, profile.roofRole,
            {base.x, topY + 0.3f, base.z}, {width * 0.82f, spireH, depth * 0.82f},
            "tower", tid + "/spire", 0.28f);
        box(plan, Op::Add, profile.trimRole,
            {base.x, topY + 0.3f + spireH + 0.5f, base.z},
            {0.12f, 1.1f, 0.12f}, "tower", tid + "/cross-v", 0.2f);
        box(plan, Op::Add, profile.trimRole,
            {base.x, topY + 0.3f + spireH + 0.65f, base.z},
            {0.55f, 0.12f, 0.12f}, "tower", tid + "/cross-h", 0.2f);
    } else {
        ArchitecturalComponents::addPyramid(plan, Op::Add, profile.roofRole,
            {base.x, topY, base.z},
            {width + 0.45f, std::max(2.5f, width * 0.9f), depth + 0.45f},
            "tower", tid + "/spire", 0.3f);
    }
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
                                       float thickness, const std::string& id) {
    if (width <= 0.1f || height <= 0.2f || thickness <= 0.05f) return;
    const std::string bid = id.empty() ? "tower/bell-gable" : id;
    ArchitecturalComponents::WallParams wp;
    wp.center = {base.x, base.y, base.z};
    wp.length = width; wp.height = height; wp.thickness = thickness;
    wp.alongX = true;
    wp.wallRole = profile.wallRole;
    wp.baseRole = profile.trimRole;
    wp.group = "tower";
    wp.id = bid + "/wall";
    wp.tile = 0.28f;
    (void)ArchitecturalComponents::addWall(plan, wp);
    const float archW = width * 0.28f;
    const float archH = height * 0.36f;
    const float archBottom = base.y + height * 0.68f - 0.5f * archH;
    ArchitecturalComponents::ArchParams ap;
    ap.center = {base.x, archBottom, base.z};
    ap.width = archW;
    ap.height = archH;
    ap.depth = thickness;
    ap.alongX = true;
    ap.kind = ArchKind::Semicircular;
    ap.wallRole = Role::StoneWall;
    ap.trimRole = profile.trimRole;
    ap.cutOpening = true;
    ap.ring = true;
    ap.ringThickness = 0.12f;
    ap.keystone = true;
    ap.imposts = true;
    ap.id = bid + "/arch";
    ap.group = "tower";
    ap.cutLabel = bid + "/arch-cut";
    ap.tile = 0.18f;
    (void)ArchitecturalComponents::addArch(plan, ap);
    ArchitecturalComponents::addCylinder(plan, Op::Add, Role::Metal,
        {base.x, base.y + height * 0.64f, base.z}, width * 0.12f, width * 0.16f,
        "tower", bid + "/bell", 0.18f);
    box(plan, Op::Add, profile.trimRole, {base.x, base.y + height + 0.45f, base.z},
        {0.13f, 1.0f, 0.13f}, "tower", bid + "/cross-v", 0.2f);
    box(plan, Op::Add, profile.trimRole, {base.x, base.y + height + 0.55f, base.z},
        {0.55f, 0.12f, 0.12f}, "tower", bid + "/cross-h", 0.2f);
}

void ReligiousComponents::addDome(ArchitecturalPlan& plan,
                                  const ReligiousArchitectureProfile& profile,
                                  const glm::vec3& center, float diameter,
                                  float drumHeight, float domeHeight,
                                  const std::string& id) {
    if (diameter <= 0.2f || drumHeight <= 0.1f || domeHeight <= 0.1f) return;
    const std::string did = id.empty() ? "dome/main" : id;
    ArchitecturalComponents::addCylinder(plan, Op::Add, profile.wallRole,
        {center.x, center.y + drumHeight * 0.5f, center.z}, diameter, drumHeight,
        "dome", did + "/drum", 0.3f);
    const int windowCount = 8;
    for (int i = 0; i < windowCount; ++i) {
        const float a = 2.0f * 3.14159265f * static_cast<float>(i) /
                        static_cast<float>(windowCount);
        const float r = diameter * 0.5f + 0.02f;
        box(plan, Op::Add, Role::Timber,
            {center.x + std::cos(a) * r, center.y + drumHeight * 0.55f,
             center.z + std::sin(a) * r},
            {0.55f, drumHeight * 0.42f, 0.12f}, "dome",
            did + "/drum-window-" + twoDigits(i), 0.2f,
            {0.0f, 90.0f - a * 57.2958f, 0.0f});
    }
    ArchitecturalComponents::OrnamentParams cp;
    cp.kind = ArchitecturalComponents::OrnamentParams::Kind::Cornice;
    cp.center = {center.x, center.y + drumHeight + 0.05f, center.z};
    cp.length = diameter + 0.35f;
    cp.height = 0.18f;
    cp.depth = diameter + 0.35f;
    cp.alongX = true;
    cp.primaryRole = profile.trimRole;
    cp.secondaryRole = profile.trimRole;
    cp.density = 0.25f;
    cp.id = did + "/cornice";
    cp.group = "dome";
    cp.tile = 0.3f;
    (void)ArchitecturalComponents::addOrnament(plan, cp);
    ArchitecturalPrimitive dome;
    dome.shape = ArchitecturalPrimitive::ShapeKind::Ellipsoid;
    dome.operation = Op::Add; dome.material = profile.roofRole;
    dome.center = {center.x, center.y + drumHeight, center.z};
    dome.size = {diameter * 0.96f, domeHeight * 2.0f, diameter * 0.96f};
    dome.tileSize = 0.35f; dome.group = "dome"; dome.label = did + "/shell";
    plan.primitives.push_back(dome);
    ArchitecturalComponents::addCylinder(plan, Op::Add, profile.wallRole,
        {center.x, center.y + drumHeight + domeHeight + 0.55f, center.z},
        diameter * 0.14f, 1.1f, "dome", did + "/lantern", 0.2f);
    box(plan, Op::Add, profile.trimRole,
        {center.x, center.y + drumHeight + domeHeight + 1.65f, center.z},
        {0.12f, 1.1f, 0.12f}, "dome", did + "/cross-v", 0.2f);
    box(plan, Op::Add, profile.trimRole,
        {center.x, center.y + drumHeight + domeHeight + 1.85f, center.z},
        {0.55f, 0.12f, 0.12f}, "dome", did + "/cross-h", 0.2f);
}

void ReligiousComponents::addVaultRibs(ArchitecturalPlan& plan,
                                       const ReligiousArchitectureProfile& profile,
                                       float bayLength, int bays, float naveWidth,
                                       float eaveY, float zStart, bool transverseOnly) {
    const Role role = profile.vaultRole;
    if (bayLength <= 0.1f || bays < 0 || naveWidth <= 0.1f) return;
    for (int i = 0; i <= bays; ++i) {
        const float z = zStart + bayLength * static_cast<float>(i);
        box(plan, Op::Add, role, {0.0f, eaveY - 0.25f, z},
            {naveWidth, 0.34f, 0.42f}, "vault-ribs",
            "vault-ribs/transverse-" + twoDigits(i), 0.28f);
        if (!transverseOnly && i < bays) {
            const float zc = z + bayLength * 0.5f;
            const float diag = std::sqrt(bayLength * bayLength + naveWidth * naveWidth);
            const float angle = std::atan2(naveWidth, bayLength) * 57.2958f;
            box(plan, Op::Add, role, {0.0f, eaveY - 0.18f, zc},
                {diag, 0.26f, 0.3f}, "vault-ribs",
                "vault-ribs/diagonal-" + twoDigits(i) + "-a", 0.28f,
                {angle, 0.0f, 0.0f});
            box(plan, Op::Add, role, {0.0f, eaveY - 0.18f, zc},
                {diag, 0.26f, 0.3f}, "vault-ribs",
                "vault-ribs/diagonal-" + twoDigits(i) + "-b", 0.28f,
                {-angle, 0.0f, 0.0f});
            if (profile.vaultKind == ReligiousArchitectureProfile::VaultKind::StarVault) {
                box(plan, Op::Add, role, {0.0f, eaveY - 0.12f, zc},
                    {bayLength * 0.95f, 0.18f, 0.22f}, "vault-ribs",
                    "vault-ribs/lierne-" + twoDigits(i), 0.26f);
            }
        }
    }
}

void ReligiousComponents::addAltar(ArchitecturalPlan& plan,
                                   const ReligiousArchitectureProfile& profile,
                                   const glm::vec3& center, float width, float depth,
                                   float dais) {
    if (width <= 0.2f || depth <= 0.1f) return;
    ArchitecturalComponents::FloorParams dp;
    dp.center = {center.x, center.y + 0.5f * dais, center.z};
    dp.width = width + 1.4f; dp.depth = depth + 1.2f; dp.thickness = dais;
    dp.role = profile.trimRole; dp.id = "altar/dais"; dp.group = "altar";
    dp.tile = 0.28f;
    (void)ArchitecturalComponents::addFloorSlab(plan, dp);
    const float altarY = center.y + dais;
    box(plan, Op::Add, profile.trimRole,
        {center.x, altarY + 0.5f, center.z},
        {width, 1.0f, depth * 0.6f}, "altar", "altar/table", 0.24f);
    box(plan, Op::Add, profile.trimRole,
        {center.x, altarY + 0.56f, center.z},
        {width + 0.25f, 0.1f, depth * 0.68f}, "altar", "altar/mensa", 0.24f);
    const float retH = profile.gildedRetable ? 4.2f : 3.0f;
    box(plan, Op::Add, profile.gildedRetable ? Role::Azulejo : profile.trimRole,
        {center.x, altarY + 0.6f + retH * 0.5f, center.z + depth * 0.75f},
        {width * 1.15f, retH, 0.26f}, "altar", "altar/retable", 0.24f);
    for (int i = 0; i < 4; ++i) {
        const float x = center.x + (static_cast<float>(i) - 1.5f) * width * 0.3f;
        ArchitecturalComponents::ColumnParams cp;
        cp.base = {x, altarY + 0.6f, center.z + depth * 0.88f};
        cp.height = retH * 0.85f;
        cp.diameter = 0.16f;
        cp.depth = 0.14f;
        cp.order = profile.componentStyle.column == Order::None
                       ? Order::Tuscan
                       : profile.componentStyle.column;
        cp.shaftRole = profile.gildedRetable ? Role::Timber : profile.trimRole;
        cp.baseRole = cp.shaftRole;
        cp.capitalRole = cp.shaftRole;
        cp.square = true;
        cp.id = "altar/retable-column-" + twoDigits(i);
        cp.group = "altar";
        cp.tile = 0.2f;
        (void)ArchitecturalComponents::addPilaster(plan, cp);
    }
    ArchitecturalComponents::OrnamentParams ped;
    ped.kind = ArchitecturalComponents::OrnamentParams::Kind::Cornice;
    ped.center = {center.x, altarY + 0.6f + retH + 0.25f, center.z + depth * 0.75f};
    ped.length = width * 1.3f;
    ped.height = 0.35f;
    ped.depth = 0.40f;
    ped.alongX = true;
    ped.primaryRole = profile.trimRole;
    ped.secondaryRole = profile.trimRole;
    ped.id = "altar/pediment";
    ped.group = "altar";
    ped.tile = 0.22f;
    (void)ArchitecturalComponents::addOrnament(plan, ped);
    box(plan, Op::Add, profile.trimRole,
        {center.x, altarY + 0.6f + retH * 0.6f, center.z + depth * 0.92f},
        {0.14f, 1.2f, 0.12f}, "altar", "altar/cross-v", 0.2f);
    box(plan, Op::Add, profile.trimRole,
        {center.x, altarY + 0.6f + retH * 0.72f, center.z + depth * 0.92f},
        {0.6f, 0.12f, 0.12f}, "altar", "altar/cross-h", 0.2f);
    if (profile.gildedRetable) {
        ArchitecturalComponents::OrnamentParams az;
        az.kind = ArchitecturalComponents::OrnamentParams::Kind::AzulejoPanel;
        az.center = {center.x, altarY + 0.75f, center.z - depth * 1.2f};
        az.length = width * 2.2f;
        az.height = 1.3f;
        az.depth = 0.10f;
        az.alongX = true;
        az.primaryRole = Role::Azulejo;
        az.secondaryRole = profile.trimRole;
        az.density = 0.55f;
        az.id = "azulejo/sanctuary";
        az.group = "azulejo";
        az.tile = 0.22f;
        (void)ArchitecturalComponents::addAzulejoPanel(plan, az);
    }
}

void ReligiousComponents::addChoirStalls(ArchitecturalPlan& plan,
                                         const ReligiousArchitectureProfile& profile,
                                         float xCenter, float floorY, float z, float width,
                                         int rows) {
    (void)profile;
    for (int r = 0; r < rows; ++r) {
        const float zz = z + static_cast<float>(r) * 0.75f;
        const std::string row = twoDigits(r);
        box(plan, Op::Add, Role::Timber, {xCenter - width * 0.25f, floorY + 0.45f, zz},
            {width * 0.48f, 0.9f, 0.48f}, "choir-stalls",
            "choir-stalls/row-" + row + "/seat-left", 0.22f);
        box(plan, Op::Add, Role::Timber, {xCenter + width * 0.25f, floorY + 0.45f, zz},
            {width * 0.48f, 0.9f, 0.48f}, "choir-stalls",
            "choir-stalls/row-" + row + "/seat-right", 0.22f);
        box(plan, Op::Add, Role::Timber, {xCenter, floorY + 1.15f, zz - 0.32f},
            {width, 1.4f, 0.12f}, "choir-stalls",
            "choir-stalls/row-" + row + "/back", 0.22f);
    }
}

void ReligiousComponents::addPulpit(ArchitecturalPlan& plan,
                                    const ReligiousArchitectureProfile& profile,
                                    const glm::vec3& base, float height) {
    if (height <= 0.2f) return;
    ArchitecturalComponents::addCylinder(plan, Op::Add, profile.trimRole,
        {base.x, base.y + height * 0.4f, base.z}, 0.45f, height * 0.8f,
        "pulpit", "pulpit/main/stem", 0.2f);
    box(plan, Op::Add, Role::Timber, {base.x, base.y + height, base.z},
        {1.15f, 0.8f, 0.85f}, "pulpit", "pulpit/main/box", 0.2f);
    box(plan, Op::Add, Role::Timber, {base.x, base.y + height + 0.4f, base.z},
        {1.25f, 0.14f, 1.2f}, "pulpit", "pulpit/main/canopy", 0.2f);
    // Sounding board support bracket / panel.
    box(plan, Op::Add, profile.trimRole, {base.x, base.y + height * 0.85f, base.z},
        {0.62f, 0.12f, 0.62f}, "pulpit", "pulpit/main/cornice", 0.2f);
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
        const std::string row = twoDigits(i);
        box(plan, Op::Add, Role::Timber, {xCenter, floorY + 0.45f, z},
            {benchWidth, 0.55f, 0.42f}, "pews", "pews/row-" + row + "/bench", 0.24f);
        box(plan, Op::Add, Role::Timber, {xCenter, floorY + 0.75f, z - 0.26f},
            {benchWidth, 0.65f, 0.08f}, "pews", "pews/row-" + row + "/back", 0.24f);
    }
}

void ReligiousComponents::addCloister(ArchitecturalPlan& plan,
                                      const ReligiousArchitectureProfile& profile,
                                      const glm::vec3& origin, float size, float wallHeight,
                                      ArchitecturalMaterialRole roofRole) {
    if (size <= 2.0f || wallHeight <= 0.5f) return;
    const float t = 0.45f;
    const float walk = std::max(2.6f, size * 0.2f);
    const float half = size * 0.5f;
    ArchitecturalComponents::FloorParams fp;
    fp.center = {origin.x, origin.y + 0.1f, origin.z};
    fp.width = size; fp.depth = size; fp.thickness = 0.2f;
    fp.role = profile.floorRole; fp.id = "cloister/floor"; fp.group = "cloister";
    fp.tile = 0.35f;
    (void)ArchitecturalComponents::addFloorSlab(plan, fp);
    box(plan, Op::Add, Role::Thatch, {origin.x, origin.y + 0.24f, origin.z},
        {size - 2.0f * walk, 0.18f, size - 2.0f * walk}, "cloister-garden",
        "cloister/garden/garth-soil", 0.35f);
    const float g = size - 2.0f * walk;
    for (int i = 0; i < 4; ++i) {
        const float sx = (i & 1) ? 1.0f : -1.0f;
        const float sz = (i & 2) ? 1.0f : -1.0f;
        const std::string q = twoDigits(i);
        box(plan, Op::Add, Role::Plaster,
            {origin.x + sx * g * 0.24f, origin.y + 0.36f, origin.z + sz * g * 0.24f},
            {g * 0.36f, 0.14f, g * 0.36f}, "cloister-garden",
            "cloister/garden/quadrant-" + q + "/path", 0.3f);
        box(plan, Op::Add, Role::Thatch,
            {origin.x + sx * g * 0.24f, origin.y + 0.48f, origin.z + sz * g * 0.24f},
            {g * 0.26f, 0.18f, g * 0.26f}, "cloister-garden",
            "cloister/garden/quadrant-" + q + "/planting-bed", 0.3f);
    }
    ArchitecturalComponents::addFountainBasin(plan, {origin.x, origin.y + 0.2f, origin.z},
        std::max(0.55f, size * 0.045f), 0.55f, profile.trimRole);
    // Outer ambulatory walls through the shared wall component.
    ArchitecturalComponents::WallParams wp;
    wp.height = wallHeight; wp.thickness = t;
    wp.wallRole = profile.wallRole;
    wp.baseRole = profile.trimRole;
    wp.baseCourse = true; wp.baseHeight = 0.35f; wp.baseProjection = 0.02f;
    wp.group = "cloister"; wp.tile = 0.3f;
    wp.center = {origin.x, origin.y, origin.z + half - 0.5f * t};
    wp.length = size; wp.alongX = true; wp.id = "cloister/wall-south";
    ArchitecturalComponents::addWall(plan, wp);
    wp.center = {origin.x, origin.y, origin.z - half + 0.5f * t};
    wp.id = "cloister/wall-north";
    ArchitecturalComponents::addWall(plan, wp);
    wp.center = {origin.x - half + 0.5f * t, origin.y, origin.z};
    wp.length = size; wp.alongX = false; wp.id = "cloister/wall-west";
    ArchitecturalComponents::addWall(plan, wp);
    // Cloister arcades: repeated bays on four sides facing the garth.
    const float gh = g * 0.5f;
    const int cols = std::max(3, static_cast<int>(size / 3.2f));
    const int bays = std::max(2, cols - 1);
    const float spacing = 2.0f * gh / static_cast<float>(bays);
    const Role arcRole = profile.trimRole;
    const float ring = 0.18f;
    const float entab = 0.24f;
    const float rise = 0.5f * spacing;
    const float baseY = origin.y + 0.2f;
    const float colH = std::max(1.2f, wallHeight - 0.25f - rise - ring - entab);
    const auto emitArcade = [&](const glm::vec3& start, const glm::vec3& end,
                                bool alongX, const std::string& side) {
        ArchitecturalComponents::ArcadeParams ap;
        ap.start = start; ap.end = end;
        ap.bays = bays;
        ap.columnHeight = colH;
        ap.columnDiameter = 0.30f;
        ap.depth = 0.30f;
        ap.archKind = archKindFor(profile);
        ap.columnOrder = profile.componentStyle.column == Order::None
                             ? Order::Romanesque
                             : profile.componentStyle.column;
        ap.columnRole = arcRole;
        ap.capitalRole = arcRole;
        ap.archRole = arcRole;
        ap.entablature = true;
        ap.entablatureHeight = entab;
        ap.id = "cloister/arcade/" + side;
        ap.archGroup = "arcade";
        ap.tile = 0.24f;
        (void)alongX;
        (void)ArchitecturalComponents::addArcade(plan, ap);
    };
    emitArcade({origin.x - gh, baseY, origin.z + gh}, {origin.x + gh, baseY, origin.z + gh},
               true, "south");
    emitArcade({origin.x - gh, baseY, origin.z - gh}, {origin.x + gh, baseY, origin.z - gh},
               true, "north");
    emitArcade({origin.x - gh, baseY, origin.z - gh}, {origin.x - gh, baseY, origin.z + gh},
               false, "west");
    emitArcade({origin.x + gh, baseY, origin.z - gh}, {origin.x + gh, baseY, origin.z + gh},
               false, "east");
    // Ambulatory lean-to roofs (low gable roof assemblies over the walkway).
    for (int side = 0; side < 4; ++side) {
        const bool northSouth = side < 2;
        const float sign = (side % 2 == 0) ? 1.0f : -1.0f;
        ArchitecturalComponents::RoofParams rp;
        rp.center = northSouth
            ? glm::vec3(origin.x, origin.y + wallHeight - 0.18f,
                        origin.z + sign * (half - walk * 0.5f))
            : glm::vec3(origin.x + sign * (half - walk * 0.5f),
                        origin.y + wallHeight - 0.18f, origin.z);
        rp.length = size;
        rp.span = walk + 0.35f;
        rp.ridgeAlongX = northSouth;
        rp.pitchDeg = 18.0f;
        rp.eaveOverhang = 0.20f;
        rp.form = ArchitecturalStyleProfile::RoofForm::Gable;
        rp.roofRole = roofRole;
        rp.trimRole = profile.trimRole;
        rp.wallRole = profile.wallRole;
        rp.terraceRole = profile.floorRole;
        rp.gableVerge = false;
        rp.id = "cloister/roof/" + std::string(northSouth ? "ew-" : "ns-") +
                 std::to_string(side);
        rp.group = "cloister";
        rp.tile = 0.3f;
        (void)ArchitecturalComponents::addRoofAssembly(plan, rp, nullptr);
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
    if (width <= 0.3f || depth <= 0.3f || height <= 0.6f) return;
    const float t = 0.42f;
    const std::string id = "monastery/" + label;
    const float floorBase = center.y;
    const float floorTop = center.y + 0.24f;
    ArchitecturalComponents::FoundationParams fp;
    fp.center = {center.x, floorBase, center.z};
    fp.width = width; fp.depth = depth; fp.wallThickness = t;
    fp.floorY = floorTop;
    fp.footingThickness = 0.22f;
    fp.plinthOverhang = 0.03f;
    fp.footingOverhang = 0.15f;
    fp.floorThickness = 0.16f;
    fp.steppedFooting = false;
    fp.floorSlab = true;
    fp.footingRole = profile.wallRole;
    fp.plinthRole = profile.wallRole;
    fp.floorRole = profile.floorRole;
    fp.id = id + "/foundation";
    fp.group = "monastery";
    fp.tile = 0.32f;
    (void)ArchitecturalComponents::addFoundation(plan, fp);
    const float wallH = height - 0.24f;
    ArchitecturalComponents::WallParams wp;
    wp.height = wallH; wp.thickness = t;
    wp.wallRole = profile.wallRole;
    wp.baseRole = profile.trimRole;
    wp.baseCourse = true; wp.baseHeight = 0.30f; wp.baseProjection = 0.02f;
    wp.group = "monastery"; wp.tile = 0.28f;
    wp.center = {center.x, floorTop, center.z + depth * 0.5f - t * 0.5f};
    wp.length = width; wp.alongX = true; wp.id = id + "/wall-south";
    ArchitecturalComponents::addWall(plan, wp);
    wp.center = {center.x, floorTop, center.z - depth * 0.5f + t * 0.5f};
    wp.id = id + "/wall-north";
    ArchitecturalComponents::addWall(plan, wp);
    wp.center = {center.x - width * 0.5f + t * 0.5f, floorTop, center.z};
    wp.length = depth; wp.alongX = false; wp.id = id + "/wall-west";
    ArchitecturalComponents::addWall(plan, wp);
    wp.center = {center.x + width * 0.5f - t * 0.5f, floorTop, center.z};
    wp.id = id + "/wall-east";
    ArchitecturalComponents::addWall(plan, wp);
    ArchitecturalStyleProfile proxy = styleProxyFor(profile);
    // Door on the south wall through the shared opening component.
    ResidentialOpening door;
    door.id = id + "/door";
    door.kind = ResidentialOpening::Kind::Door;
    door.wall = ResidentialOpening::WallSide::South;
    door.center = {center.x, floorTop, center.z + depth * 0.5f - t * 0.5f};
    door.width = 1.10f; door.height = 2.05f; door.wallThickness = t;
    door.floorIndex = 0;
    plan.openings.push_back(door);
    ArchitecturalComponents::addOpeningCut(plan, door, profile.componentStyle);
    ArchitecturalComponents::OpeningParams opParams;
    opParams.archKind = ArchKind::Flat;
    opParams.deepReveal = true;
    opParams.surround = true;
    opParams.frame = true;
    opParams.mullions = false;
    opParams.shuttersFollowOpening = false;
    opParams.threshold = true;
    opParams.doubleDoor = false;
    (void)ArchitecturalComponents::addOpeningDetailsEx(plan, door, proxy, opParams);
    // Two windows on the south lane frontage.
    for (int i = 0; i < 2; ++i) {
        ResidentialOpening win;
        win.id = id + "/window-" + twoDigits(i);
        win.kind = ResidentialOpening::Kind::Window;
        win.wall = ResidentialOpening::WallSide::South;
        const float wx = center.x + (static_cast<float>(i) - 0.5f) * width * 0.45f;
        win.center = {wx, floorTop + 0.9f, center.z + depth * 0.5f - t * 0.5f};
        win.width = 0.8f; win.height = 1.35f; win.wallThickness = t;
        win.sillHeight = 0.9f; win.floorIndex = 0;
        win.arched = ArchitecturalComponents::archFits(
                         archKindFor(profile), win.width, win.height) &&
                     archKindFor(profile) != ArchKind::Flat;
        plan.openings.push_back(win);
        ArchitecturalComponents::addOpeningCut(plan, win, profile.componentStyle);
        ArchitecturalComponents::OpeningParams wpParams;
        wpParams.archKind = win.arched ? archKindFor(profile) : ArchKind::Flat;
        wpParams.deepReveal = true;
        wpParams.surround = true;
        wpParams.frame = true;
        wpParams.mullions = true;
        wpParams.shuttersFollowOpening = false;
        wpParams.threshold = false;
        (void)ArchitecturalComponents::addOpeningDetailsEx(plan, win, proxy, wpParams);
    }
    ArchitecturalComponents::RoofParams rp;
    rp.center = {center.x, center.y + height, center.z};
    rp.length = width;
    rp.span = depth;
    rp.ridgeAlongX = true;
    rp.pitchDeg = 26.0f;
    rp.eaveOverhang = 0.25f;
    rp.form = ArchitecturalStyleProfile::RoofForm::Gable;
    rp.roofRole = profile.roofRole;
    rp.trimRole = profile.trimRole;
    rp.wallRole = profile.wallRole;
    rp.terraceRole = profile.floorRole;
    rp.gableVerge = false;
    rp.id = id + "/roof";
    rp.group = "monastery";
    rp.tile = 0.32f;
    (void)ArchitecturalComponents::addRoofAssembly(plan, rp, nullptr);
}
