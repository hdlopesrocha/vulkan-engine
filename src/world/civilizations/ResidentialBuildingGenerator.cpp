#include "src/world/civilizations/ResidentialBuildingGenerator.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/civilizations/ArchitecturalComponents.hpp"
#include "src/world/civilizations/ArchitecturalStyleCatalog.hpp"
#include "src/world/civilizations/ArchitecturalValidator.hpp"
#include "src/world/civilizations/ArchitecturalVariation.hpp"

namespace {

using Role = ArchitecturalMaterialRole;
using Op = ArchitecturalPrimitive::Operation;
using PlanForm = ArchitecturalStyleProfile::PlanForm;
using RoofForm = ArchitecturalStyleProfile::RoofForm;

float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

void addOpeningToPlan(ResidentialBuilding& b, ResidentialOpening op) {
    b.plan.openings.push_back(std::move(op));
}

struct Emitter {
    ResidentialBuilding& b;
    ArchitecturalVariation rng;
    float W = 8.0f, D = 6.5f, t = 0.55f;
    float floorBase = 0.35f, storeyH = 2.8f, wallTop = 3.15f;
    int floors = 1;
    bool jetty = false;
    float topW = 8.0f, topD = 6.5f;
    float roofRise = 0.0f;
    float pitchDeg = 30.0f;

    Emitter(ResidentialBuilding& building, uint64_t seed)
        : b(building), rng(seed) {}

    ArchitecturalPlan& plan() { return b.plan; }
    ArchitecturalStyleProfile& profile() { return b.profile; }

    void box(Op op, Role role, const glm::vec3& c, const glm::vec3& s,
             const std::string& group, const std::string& label, float tile = 0.25f) {
        ArchitecturalComponents::addBox(plan(), op, role, c, s, group, label, tile);
    }
    void prism(Op op, Role role, const glm::vec3& c, const glm::vec3& s,
               const std::string& group, const std::string& label,
               const glm::vec3& rot = glm::vec3(0.0f)) {
        ArchitecturalComponents::addPrism(plan(), op, role, c, s, group, label, 0.3f, rot);
    }
    void pyramid(Op op, Role role, const glm::vec3& base, const glm::vec3& s,
                 const std::string& group, const std::string& label) {
        ArchitecturalComponents::addPyramid(plan(), op, role, base, s, group, label, 0.3f);
    }
    ResidentialRoom& room(const std::string& id, const std::string& name,
                          ResidentialRoom::Function fn, const glm::vec3& mn,
                          const glm::vec3& mx, int floorIndex, bool openToSky = false) {
        ResidentialRoom r;
        r.id = id; r.name = name; r.function = fn;
        r.min = mn; r.max = mx; r.floorIndex = floorIndex;
        r.openToSky = openToSky; r.accessible = !openToSky;
        plan().rooms.push_back(r);
        return plan().rooms.back();
    }
    // Exterior openings with wall-plane centers (alongPos = x for N/S, z for E/W).
    ResidentialOpening& opening(ResidentialOpening::Kind kind,
                                ResidentialOpening::WallSide side,
                                int floorIndex, float alongPos, float width,
                                float height, float sill = 0.0f) {
        const float grow = (jetty && floorIndex > 0) ? 0.28f : 0.0f;
        const float fw = W + 2.0f * grow, fd = D + 2.0f * grow;
        const float floorY = floorBase + static_cast<float>(floorIndex) * storeyH;
        ResidentialOpening op;
        op.id = std::string(kind == ResidentialOpening::Kind::Door ||
                            kind == ResidentialOpening::Kind::ShopFront ||
                            kind == ResidentialOpening::Kind::Archway ? "door-" : "window-") +
                std::to_string(plan().openings.size());
        op.kind = kind; op.wall = side; op.floorIndex = floorIndex;
        op.width = width; op.height = height; op.wallThickness = t;
        op.sillHeight = sill;
        const auto archKind = profile().componentStyle.arch;
        if (archKind != ArchitecturalComponentStyle::ArchKind::Flat &&
            kind != ResidentialOpening::Kind::Shutter) {
            op.arched = ArchitecturalComponents::archFits(archKind, width, height);
        }
        if (kind == ResidentialOpening::Kind::Window) {
            op.hasShutters = profile().shutterForm != ArchitecturalStyleProfile::ShutterForm::None;
            op.latticeShutters = profile().shutterForm == ArchitecturalStyleProfile::ShutterForm::Lattice;
        }
        const float y = floorY + sill;
        switch (side) {
            case ResidentialOpening::WallSide::South:
                op.center = {alongPos, y, fd * 0.5f - t * 0.5f}; break;
            case ResidentialOpening::WallSide::North:
                op.center = {alongPos, y, -fd * 0.5f + t * 0.5f}; break;
            case ResidentialOpening::WallSide::East:
                op.center = {fw * 0.5f - t * 0.5f, y, alongPos}; break;
            case ResidentialOpening::WallSide::West:
                op.center = {-fw * 0.5f + t * 0.5f, y, alongPos}; break;
            default: break;
        }
        // Clamp alongPos away from corners.
        const float halfSpan = (side == ResidentialOpening::WallSide::North ||
                                side == ResidentialOpening::WallSide::South)
                                   ? fw * 0.5f : fd * 0.5f;
        const float maxPos = std::max(0.0f, halfSpan - width * 0.5f - t - 0.15f);
        if (side == ResidentialOpening::WallSide::South)
            op.center.x = clampf(op.center.x, -maxPos, maxPos);
        else if (side == ResidentialOpening::WallSide::North)
            op.center.x = clampf(op.center.x, -maxPos, maxPos);
        else
            op.center.z = clampf(op.center.z, -maxPos, maxPos);
        addOpeningToPlan(b, op);
        return plan().openings.back();
    }
    ResidentialOpening& window(ResidentialOpening::WallSide side, int floorIndex,
                               float alongPos, float width = -1.0f,
                               float height = -1.0f, float sill = -1.0f) {
        const auto& p = profile();
        if (width <= 0.0f) width = rng.range(p.windowWidthMin, p.windowWidthMax);
        if (height <= 0.0f) height = rng.range(p.windowHeightMin, p.windowHeightMax);
        if (sill < 0.0f) sill = p.smallWindows ? rng.range(1.0f, 1.15f) : rng.range(0.75f, 0.95f);
        return opening(ResidentialOpening::Kind::Window, side, floorIndex, alongPos,
                       width, height, sill);
    }
    ResidentialOpening& door(ResidentialOpening::WallSide side, int floorIndex,
                             float alongPos, float width = -1.0f,
                             float height = -1.0f, float sill = 0.0f,
                             ResidentialOpening::Kind kind = ResidentialOpening::Kind::Door) {
        const auto& p = profile();
        if (width <= 0.0f) width = rng.range(p.doorWidthMin, p.doorWidthMax);
        if (height <= 0.0f) height = rng.range(p.doorHeightMin, p.doorHeightMax);
        return opening(kind, side, floorIndex, alongPos, width, height, sill);
    }
    void interiorDoor(float x, float floorY, float z, bool alongX) {
        const float pt = 0.14f;
        box(Op::Cut, Role::StoneWall,
            {x, floorY + 0.99f, z},
            alongX ? glm::vec3(0.82f, 1.98f, pt + 0.18f)
                   : glm::vec3(pt + 0.18f, 1.98f, 0.82f),
            "openings-cut", "interior-door-cut", 0.16f);
        ResidentialOpening op;
        op.id = "interior-door-" + std::to_string(plan().openings.size());
        op.kind = ResidentialOpening::Kind::Door;
        op.wall = ResidentialOpening::WallSide::Interior;
        op.center = {x, floorY, z};
        op.width = 0.82f; op.height = 1.98f; op.wallThickness = pt;
        op.floorIndex = floorY > floorBase + storeyH * 0.5f ? 1 : 0;
        op.interiorAlongX = alongX;
        addOpeningToPlan(b, op);
        box(Op::Add, profile().timberRole,
            alongX ? glm::vec3(x, floorY + 0.98f, z + 0.03f)
                   : glm::vec3(x + 0.03f, floorY + 0.98f, z),
            alongX ? glm::vec3(0.72f, 1.88f, 0.05f)
                   : glm::vec3(0.05f, 1.88f, 0.72f),
            "interior-doors", "interior-door-leaf", 0.16f);
    }
    void partition(float centerX, float centerZ, float length, bool alongX,
                   float floorY, int floorIndex) {
        const float h = storeyH - 0.12f;
        box(Op::Add, profile().wallRole,
            {centerX, floorY + h * 0.5f, centerZ},
            alongX ? glm::vec3(length, h, 0.14f) : glm::vec3(0.14f, h, length),
            "interior-walls", "partition", 0.24f);
        (void)floorIndex;
    }
    void shell() {
        const auto& p = profile();
        const bool modernStyle = p.componentStyle.cornice ==
                                 ArchitecturalComponentStyle::CorniceStyle::Modern;
        ArchitecturalComponents::FoundationParams fp;
        fp.center = {0.0f, -0.45f, 0.0f};
        fp.width = W;
        fp.depth = D;
        fp.wallThickness = t;
        fp.floorY = floorBase;
        fp.footingThickness = 0.45f;
        fp.plinthOverhang = 0.06f;
        fp.footingOverhang = 0.275f;
        fp.floorThickness = 0.16f;
        fp.plinthCourses = 1;
        fp.steppedFooting = true;
        fp.floorSlab = true;
        fp.footingRole = p.wallRole == Role::ModernConcrete ? Role::ModernConcrete : Role::StoneTrim;
        fp.plinthRole = (p.exposedStone || p.whitewashed) ? Role::StoneTrim : p.wallRole;
        fp.floorRole = p.floorRole;
        fp.id = "foundation/main";
        fp.group = "foundation";
        fp.tile = 0.35f;
        ArchitecturalComponents::addFoundation(plan(), fp);
        for (int f = 1; f < floors; ++f) {
            const float y = floorBase + static_cast<float>(f) * storeyH;
            const float grow = (jetty && f > 0) ? 0.28f : 0.0f;
            ArchitecturalComponents::FloorParams sp;
            sp.center = {0.0f, y - 0.12f, 0.0f};
            sp.width = W + 2.0f * grow - 2.0f * t;
            sp.depth = D + 2.0f * grow - 2.0f * t;
            sp.thickness = 0.24f;
            sp.role = p.floorRole;
            sp.id = "floors/upper-" + std::to_string(f);
            sp.group = "floors";
            sp.tile = 0.3f;
            ArchitecturalComponents::addFloorSlab(plan(), sp);
        }
        for (int f = 0; f < floors; ++f) {
            const float grow = (jetty && f > 0) ? 0.28f : 0.0f;
            const float fw = W + 2.0f * grow, fd = D + 2.0f * grow;
            const float y0 = floorBase + static_cast<float>(f) * storeyH;
            Role wallRole = p.wallRole;
            if (p.halfTimbered && f > 0) wallRole = Role::Plaster;
            else if (f > 0) wallRole = p.upperWallRole;
            const std::string storey = "storey-" + std::to_string(f);
            ArchitecturalComponents::WallParams wp;
            wp.height = storeyH;
            wp.thickness = t;
            wp.wallRole = wallRole;
            wp.baseRole = p.trimRole;
            wp.baseCourse = (!modernStyle && f == 0);
            wp.baseHeight = 0.28f;
            wp.baseProjection = 0.02f;
            wp.group = "walls";
            wp.tile = 0.28f;
            wp.center = {0.0f, y0, fd * 0.5f - t * 0.5f};
            wp.length = fw; wp.alongX = true;
            wp.id = storey + "/wall-south";
            ArchitecturalComponents::addWall(plan(), wp);
            wp.center = {0.0f, y0, -fd * 0.5f + t * 0.5f};
            wp.id = storey + "/wall-north";
            ArchitecturalComponents::addWall(plan(), wp);
            wp.center = {-fw * 0.5f + t * 0.5f, y0, 0.0f};
            wp.length = fd; wp.alongX = false;
            wp.id = storey + "/wall-west";
            ArchitecturalComponents::addWall(plan(), wp);
            wp.center = {fw * 0.5f - t * 0.5f, y0, 0.0f};
            wp.id = storey + "/wall-east";
            ArchitecturalComponents::addWall(plan(), wp);
        }
        wallTop = floorBase + static_cast<float>(floors) * storeyH;
        topW = W + (jetty && floors > 1 ? 0.56f : 0.0f);
        topD = D + (jetty && floors > 1 ? 0.56f : 0.0f);
        if (!modernStyle && p.componentStyle.quoins) {
            const int courses = std::clamp(static_cast<int>(storeyH / 0.55f), 3, 5);
            for (int ix = 0; ix < 2; ++ix) {
                for (int iz = 0; iz < 2; ++iz) {
                    const float xs = ix == 0 ? -1.0f : 1.0f;
                    const float zs = iz == 0 ? -1.0f : 1.0f;
                    ArchitecturalComponents::WallCornerParams cp;
                    cp.center = {xs * W * 0.5f, floorBase, zs * D * 0.5f};
                    cp.wallThickness = t;
                    cp.height = storeyH;
                    cp.signX = xs > 0.0f ? 1 : -1;
                    cp.signZ = zs > 0.0f ? 1 : -1;
                    cp.courses = courses;
                    cp.role = p.trimRole;
                    cp.id = std::string("quoins/") + (xs < 0 ? "west-" : "east-") +
                            (zs < 0 ? "north" : "south");
                    cp.group = "quoins";
                    cp.tile = 0.24f;
                    ArchitecturalComponents::addWallCorner(plan(), cp);
                }
            }
        }
        if (p.halfTimbered) {
            for (int f = 1; f < floors; ++f) {
                ArchitecturalComponents::addHalfTimbering(plan(),
                    W + 0.56f, D + 0.56f,
                    floorBase + static_cast<float>(f) * storeyH, storeyH, t, Role::Timber);
            }
        }
    }
    void cutAndDetailOpenings() {
        for (const auto& op : plan().openings)
            ArchitecturalComponents::addOpeningCut(plan(), op, profile().componentStyle);
        for (const auto& op : plan().openings) {
            if (op.wall == ResidentialOpening::WallSide::Interior) continue;
            ArchitecturalComponents::addOpeningDetails(plan(), op, profile());
        }
        const auto& p = profile();
        if (p.planForm == PlanForm::HalfTimberedHall ||
            p.planForm == PlanForm::MadeiraAframe) return;
        const auto& style = p.componentStyle;
        const float storeyHeight = p.planForm == PlanForm::Courtyard ||
                                           p.planForm == PlanForm::RomanDomus
                                       ? storeyH
                                       : storeyH;
        const float height = static_cast<float>(floors) * storeyHeight;
        const bool pilasters =
            style.pilasters &&
            (p.planForm == PlanForm::RenaissanceSymmetric ||
             p.planForm == PlanForm::RomanDomus ||
             p.planForm == PlanForm::Courtyard ||
             p.styleId == "roman-classical" ||
             p.styleId == "islamic-iberian" || p.styleId == "mudejar");
        for (int s = 0; s < 4; ++s) {
            const auto side = s == 0 ? ResidentialOpening::WallSide::South
                            : s == 1 ? ResidentialOpening::WallSide::North
                            : s == 2 ? ResidentialOpening::WallSide::East
                                     : ResidentialOpening::WallSide::West;
            const bool ns = side == ResidentialOpening::WallSide::South ||
                            side == ResidentialOpening::WallSide::North;
            ArchitecturalComponents::FacadeParams fp;
            if (side == ResidentialOpening::WallSide::South)
                fp.origin = {0.0f, floorBase, D * 0.5f - t * 0.5f};
            else if (side == ResidentialOpening::WallSide::North)
                fp.origin = {0.0f, floorBase, -D * 0.5f + t * 0.5f};
            else if (side == ResidentialOpening::WallSide::East)
                fp.origin = {W * 0.5f - t * 0.5f, floorBase, 0.0f};
            else
                fp.origin = {-W * 0.5f + t * 0.5f, floorBase, 0.0f};
            fp.width = ns ? W : D;
            fp.height = height;
            fp.thickness = t;
            fp.side = side;
            fp.emitWall = false;
            fp.wallRole = p.wallRole;
            fp.upperWallRole = p.upperWallRole;
            fp.trimRole = p.trimRole;
            fp.accentRole = p.accentRole;
            fp.bays = std::clamp(static_cast<int>(std::round(fp.width / 2.6f)), 1, 8);
            fp.symmetric = p.symmetricFacade;
            fp.pilasters = pilasters && (ns || p.planForm == PlanForm::RenaissanceSymmetric);
            fp.pilastersCount = fp.pilasters ? fp.bays + 1 : 0;
            fp.pilasterWidth = 0.32f;
            fp.pilasterProjection = 0.09f;
            fp.cornice = style.cornice != ArchitecturalComponentStyle::CorniceStyle::Plain &&
                         style.cornice != ArchitecturalComponentStyle::CorniceStyle::Modern;
            fp.corniceHeight = fp.cornice ? std::min(0.24f, 0.08f * height + 0.08f) : 0.0f;
            fp.corniceProjection = 0.14f;
            fp.frieze = fp.cornice &&
                        (style.cornice == ArchitecturalComponentStyle::CorniceStyle::Classical ||
                         style.cornice == ArchitecturalComponentStyle::CorniceStyle::Baroque) &&
                        height >= 4.5f;
            fp.friezeHeight = fp.frieze ? 0.20f : 0.0f;
            fp.stringCourses = style.stringCourses && height >= 4.5f
                                   ? std::max(1, floors - 1)
                                   : 0;
            fp.azulejoPanels = style.azulejoPanels;
            fp.quoins = false;
            fp.ornamentDensity = style.ornamentDensity;
            fp.style = style;
            fp.id = std::string("facade/") + residentialWallSideName(side);
            fp.tile = 0.26f;
            ArchitecturalComponents::addFacadeComposition(plan(), fp);
        }
    }
    void addRoofNow() {
        const auto& p = profile();
        RoofForm form = p.roofForm;
        if (!b.config.roofType.empty()) {
            if (b.config.roofType == "gable") form = RoofForm::Gable;
            else if (b.config.roofType == "hip") form = RoofForm::Hip;
            else if (b.config.roofType == "flat") form = RoofForm::FlatTerrace;
            else if (b.config.roofType == "thatch") form = RoofForm::SteepThatch;
        }
        ArchitecturalStyleProfile roofProfile = p;
        roofProfile.roofForm = form;
        float pitch = pitchDeg;
        if (form == RoofForm::FlatTerrace) pitch = 0.0f;
        if (form == RoofForm::SteepThatch) pitch = clampf(pitch, 52.0f, 68.0f);
        roofRise = ArchitecturalComponents::addRoof(plan(), roofProfile,
            topW, topD, wallTop, pitch, p.eaveOverhang);
    }
    void addChimneyNow(float relX = 0.28f, float relZ = -0.18f, float extra = 0.85f) {
        if (profile().chimneyForm == ArchitecturalStyleProfile::ChimneyForm::None) return;
        if (profile().roofForm == RoofForm::FlatTerrace) {
            ArchitecturalComponents::addChimney(plan(), profile(),
                {relX * W, wallTop + 0.28f, relZ * D}, 1.35f + extra * 0.4f);
        } else {
            ArchitecturalComponents::addChimney(plan(), profile(),
                {relX * W, wallTop - 0.1f, relZ * D}, roofRise * 0.72f + extra + 0.1f);
        }
    }
    void addEiraAndCisternNow(bool espigueiro) {
        const auto& p = profile();
        if (p.outbuilding && b.config.includeOutbuilding) {
            if (p.regionId == "portugal-minho" || p.regionId == "portugal-beira" ||
                p.regionId == "portugal-tras-os-montes") {
                if (espigueiro) {
                    ArchitecturalComponents::addEspigueiro(plan(),
                        p.regionId == "portugal-beira" ? Role::StoneWall : Role::StoneTrim,
                        p.roofRole, {-W * 0.28f, 0.0f, -D * 0.5f - 1.25f}, 1.7f);
                }
                ArchitecturalComponents::addEira(plan(),
                    {W * 0.22f, 0.0f, D * 0.5f + 1.7f}, 3.2f, 2.2f, Role::Paving);
            }
        }
        if (p.cistern && p.regionId != "portugal-algarve") {
            ArchitecturalComponents::addCistern(plan(),
                {W * 0.5f + 0.9f, 0.0f, D * 0.15f}, 0.55f, 1.05f, Role::StoneTrim);
        }
    }

    void frontWindows(int perFloor, bool doorCentre) {
        for (int f = 0; f < floors; ++f) {
            for (int i = 0; i < perFloor; ++i) {
                float x;
                if (perFloor == 1) {
                    x = profile().symmetricFacade ? -W * 0.28f : W * 0.2f;
                } else {
                    const float span = W * 0.62f;
                    x = -span * 0.5f + span * static_cast<float>(i) / static_cast<float>(std::max(1, perFloor - 1));
                }
                if (f == 0 && doorCentre && std::abs(x) < 1.35f) {
                    x += (x >= 0.0f ? 1.5f : -1.5f);
                    x = clampf(x, -W * 0.5f + 0.9f, W * 0.5f - 0.9f);
                    if (std::abs(x) < 0.9f) continue;
                }
                window(ResidentialOpening::WallSide::South, f, x);
            }
        }
    }
    void sideWindows(int perSide) {
        for (int f = 0; f < floors; ++f) {
            for (int s = 0; s < 2; ++s) {
                const auto side = s == 0 ? ResidentialOpening::WallSide::East
                                         : ResidentialOpening::WallSide::West;
                for (int i = 0; i < perSide; ++i) {
                    const float z = perSide == 1 ? 0.0f
                        : -D * 0.28f + D * 0.56f * static_cast<float>(i) /
                                            static_cast<float>(std::max(1, perSide - 1));
                    window(side, f, z);
                }
            }
        }
    }
    void backWindows(int perFloor) {
        for (int f = 0; f < floors; ++f) {
            for (int i = 0; i < perFloor; ++i) {
                const float x = perFloor == 1 ? 0.0f
                    : -W * 0.25f + W * 0.5f * static_cast<float>(i) /
                                        static_cast<float>(std::max(1, perFloor - 1));
                window(ResidentialOpening::WallSide::North, f, x);
            }
        }
    }
    void interiorStair(const glm::vec3& start, bool alongX, float width = 0.95f) {
        ArchitecturalComponents::addInteriorStair(plan(), profile().timberRole,
            start, storeyH, 2.8f, width, alongX);
    }
    void finishOpenings() { cutAndDetailOpenings(); }
};

void emitStandardHouse(ResidentialBuilding& b, Emitter& e) {
    auto& p = b.profile;
    const int floors = e.floors;
    e.shell();
    const float clearW = e.W - 2.0f * e.t;
    const float clearD = e.D - 2.0f * e.t;
    const float x0 = -e.W * 0.5f + e.t;
    const float z0 = -e.D * 0.5f + e.t;
    const float y0 = e.floorBase;
    // Ground floor split: living/kitchen + bedroom/cellar.
    const float splitX = x0 + clearW * 0.52f;
    e.partition(splitX, 0.0f, clearD, false, y0, 0);
    e.room("ground-living", p.regionId == "portugal-alentejo" ? "Sala / cozinha" : "Kitchen / living room",
           ResidentialRoom::Function::Kitchen, {x0, y0, z0}, {splitX - 0.08f, y0 + e.storeyH, z0 + clearD}, 0);
    e.room("ground-bedroom", "Bedroom / storage",
           ResidentialRoom::Function::Bedroom, {splitX + 0.08f, y0, z0},
           {x0 + clearW, y0 + e.storeyH, z0 + clearD}, 0);
    e.interiorDoor(splitX, y0, 0.0f, false);
    if (floors > 1) {
        const float y1 = y0 + e.storeyH;
        const float grow = e.jetty ? 0.28f : 0.0f;
        const float lx0 = -(e.W + 2.0f * grow) * 0.5f + e.t;
        const float lz0 = -(e.D + 2.0f * grow) * 0.5f + e.t;
        const float lcw = e.W + 2.0f * grow - 2.0f * e.t;
        const float lcd = e.D + 2.0f * grow - 2.0f * e.t;
        const float upSplit = lx0 + lcw * 0.45f;
        e.partition(upSplit, 0.0f, lcd, false, y1, 1);
        e.room("upper-bedroom-1", "Upper bedroom",
               ResidentialRoom::Function::Bedroom, {lx0, y1, lz0},
               {upSplit - 0.08f, y1 + e.storeyH, lz0 + lcd}, 1);
        e.room("upper-bedroom-2", "Upper bedroom / sala",
               ResidentialRoom::Function::Bedroom, {upSplit + 0.08f, y1, lz0},
               {lx0 + lcw, y1 + e.storeyH, lz0 + lcd}, 1);
        e.interiorDoor(upSplit, y1, 0.0f, false);
    }
    // Main entrance on south wall.
    const float doorX = p.symmetricFacade ? 0.0f : -e.W * 0.12f;
    e.door(ResidentialOpening::WallSide::South, 0, doorX);
    e.frontWindows(floors > 1 ? 2 : 2, true);
    e.sideWindows(1);
    e.backWindows(1);
    // External stair + upper door for northern two-storey tradition.
    if (p.exteriorStoneStair && floors > 1) {
        const int steps = std::max(6, static_cast<int>(std::ceil(e.storeyH / 0.19f)));
        const float run = 0.28f * static_cast<float>(steps);
        const float startX = -e.W * 0.42f;
        const float stairStartX = startX - 0.1f; // matches addExternalStoneStair
        const float landingCenterX = stairStartX + run + 0.65f;
        const float stairDoorX = clampf(landingCenterX - 0.10f, -e.W * 0.36f, e.W * 0.36f);
        const float zStair = e.D * 0.5f + 1.35f;
        ArchitecturalComponents::addExternalStoneStair(e.plan(), p,
            startX, e.floorBase, e.storeyH, 2.55f, zStair, true);
        e.door(ResidentialOpening::WallSide::South, 1, stairDoorX, 0.95f, 2.0f);
        if (p.balcony)
            ArchitecturalComponents::addBalcony(e.plan(), p, std::min(3.2f, e.W * 0.4f),
                e.floorBase + e.storeyH, e.D * 0.5f, 1.05f, stairDoorX);
    } else if (floors > 1) {
        // Interior staircase along west wall.
        e.interiorStair({-e.W * 0.5f + e.t + 0.25f, e.floorBase, -e.D * 0.25f}, false);
        if (p.balcony)
            ArchitecturalComponents::addBalcony(e.plan(), p, std::min(3.0f, e.W * 0.35f),
                e.floorBase + e.storeyH, e.D * 0.5f, 1.0f, 0.0f);
    }
    if (p.veranda) {
        ArchitecturalComponents::addVeranda(e.plan(), p,
            p.regionId == "portugal-azores" ? e.W * 0.72f : e.W * 0.45f,
            e.floorBase, e.storeyH, e.D * 0.5f, 1.25f,
            p.regionId == "portugal-azores" ? 0.0f : doorX);
    }
    // Hearth on ground-floor north-west corner.
    ArchitecturalComponents::addHearth(e.plan(), p,
        {x0 + 1.0f, e.floorBase, -e.D * 0.5f + e.t + 0.55f}, 1.35f);
    // Azulejo entrance bench for southern traditions.
    if (p.azulejoAccent && (p.regionId == "portugal-alentejo" || p.regionId == "portugal-algarve" ||
                            p.regionId == "portugal-estremadura")) {
        ArchitecturalComponents::addAzulejoBench(e.plan(),
            {e.W * 0.25f, e.floorBase, e.D * 0.5f + 0.42f}, 1.5f, 0.42f, 0.38f);
    }
}

void emitAlentejoWing(ResidentialBuilding& b, Emitter& e) {
    emitStandardHouse(b, e);
    auto& p = b.profile;
    const bool doWing = p.outbuilding && b.config.includeOutbuilding;
    if (doWing) {
        const float wingW = 3.1f, wingD = std::min(4.6f, e.D * 0.72f);
        const float wingH = e.storeyH * 0.86f;
        const glm::vec3 wc(e.W * 0.5f + wingW * 0.5f + 0.05f, 0.0f, -e.D * 0.12f);
        ArchitecturalComponents::addOutbuildingWing(e.plan(), p, wc, wingW, wingD,
            wingH, clampf(e.pitchDeg, 14.0f, 24.0f));
        e.room("outbuilding-cellar", "Adega / storage",
               ResidentialRoom::Function::Cellar,
               {wc.x - wingW * 0.5f + 0.35f, 0.0f, wc.z - wingD * 0.5f + 0.35f},
               {wc.x + wingW * 0.5f - 0.35f, wingH - 0.3f, wc.z + wingD * 0.5f - 0.35f}, 0);
    }
    ArchitecturalComponents::addEira(e.plan(), {-e.W * 0.28f, 0.0f, e.D * 0.5f + 1.8f},
                                    3.3f, 2.1f, Role::Paving);
    if (p.regionId == "portugal-algarve") {
        ArchitecturalComponents::addCistern(e.plan(),
            {-e.W * 0.5f - 0.9f, 0.0f, -e.D * 0.1f}, 0.55f, 0.95f, Role::StoneTrim);
    }
}

void emitHalfTimbered(ResidentialBuilding& b, Emitter& e) {
    auto& p = b.profile;
    e.jetty = true;
    e.shell();
    const float y0 = e.floorBase;
    const float y1 = y0 + e.storeyH;
    const float cw = e.W - 2.0f * e.t, cd = e.D - 2.0f * e.t;
    const float x0 = -e.W * 0.5f + e.t, z0 = -e.D * 0.5f + e.t;
    // Ground floor: hall/kitchen + service room.
    const float splitX = x0 + cw * 0.62f;
    e.partition(splitX, 0.0f, cd, false, y0, 0);
    e.room("ground-hall", "Hall / kitchen", ResidentialRoom::Function::Hall,
           {x0, y0, z0}, {splitX - 0.08f, y0 + e.storeyH, z0 + cd}, 0);
    e.room("ground-service", "Service / workshop", ResidentialRoom::Function::Workshop,
           {splitX + 0.08f, y0, z0}, {x0 + cw, y0 + e.storeyH, z0 + cd}, 0);
    e.interiorDoor(splitX, y0, 0.0f, false);
    // Upper floor (jettied).
    const float uw = e.W + 0.56f, ud = e.D + 0.56f;
    const float ux0 = -uw * 0.5f + e.t, uz0 = -ud * 0.5f + e.t;
    const float ucw = uw - 2.0f * e.t, ucd = ud - 2.0f * e.t;
    const float upSplit = ux0 + ucw * 0.5f;
    e.partition(upSplit, 0.0f, ucd, false, y1, 1);
    e.room("upper-chamber-1", "Chamber", ResidentialRoom::Function::Bedroom,
           {ux0, y1, uz0}, {upSplit - 0.08f, y1 + e.storeyH, uz0 + ucd}, 1);
    e.room("upper-chamber-2", "Chamber / solar", ResidentialRoom::Function::Living,
           {upSplit + 0.08f, y1, uz0}, {ux0 + ucw, y1 + e.storeyH, uz0 + ucd}, 1);
    e.interiorDoor(upSplit, y1, 0.0f, false);
    e.interiorStair({-e.W * 0.5f + e.t + 0.45f, y0, -e.D * 0.28f}, false, 0.9f);
    e.door(ResidentialOpening::WallSide::South, 0, -e.W * 0.15f);
    e.frontWindows(2, true);
    e.sideWindows(1);
    e.backWindows(1);
    if (p.balcony) {
        ArchitecturalComponents::addBalcony(e.plan(), p, 2.4f,
            e.floorBase + e.storeyH, e.D * 0.5f + 0.28f, 0.8f, 0.0f);
    }
    ArchitecturalComponents::addHearth(e.plan(), p,
        {x0 + 0.9f, y0, -e.D * 0.5f + e.t + 0.55f}, 1.5f);
}

void emitCourtyard(ResidentialBuilding& b, Emitter& e, bool roman) {
    auto& p = b.profile;
    const float W = e.W, D = e.D, t = e.t;
    const float cw = W * 0.36f, cd = D * 0.36f;
    const float x0 = -W * 0.5f + t, x1 = W * 0.5f - t;
    const float z0 = -D * 0.5f + t, z1 = D * 0.5f - t;
    const float y0 = e.floorBase, y1 = y0 + e.storeyH;
    // Shared foundation with a single plinth and separate wing/courtyard
    // floor slabs so the open courtyard stays uncovered.
    ArchitecturalComponents::FoundationParams fp;
    fp.center = {0.0f, -0.45f, 0.0f};
    fp.width = W; fp.depth = D; fp.wallThickness = t;
    fp.floorY = y0;
    fp.footingThickness = 0.45f;
    fp.plinthOverhang = 0.06f;
    fp.footingOverhang = 0.275f;
    fp.floorThickness = 0.16f;
    fp.plinthCourses = 1;
    fp.steppedFooting = true;
    fp.floorSlab = false;
    fp.footingRole = Role::StoneTrim;
    fp.plinthRole = Role::StoneTrim;
    fp.floorRole = p.floorRole;
    fp.id = "foundation/main";
    fp.group = "foundation";
    fp.tile = 0.40f;
    ArchitecturalComponents::addFoundation(e.plan(), fp);
    // Exterior perimeter walls through the shared wall component.
    for (int f = 0; f < e.floors; ++f) {
        const float fy = y0 + static_cast<float>(f) * e.storeyH;
        const std::string storey = "storey-" + std::to_string(f);
        ArchitecturalComponents::WallParams wp;
        wp.height = e.storeyH;
        wp.thickness = t;
        wp.wallRole = p.wallRole;
        wp.baseRole = p.trimRole;
        wp.baseCourse = (f == 0);
        wp.baseHeight = 0.28f;
        wp.baseProjection = 0.02f;
        wp.group = "walls";
        wp.tile = 0.28f;
        wp.center = {0.0f, fy, D * 0.5f - t * 0.5f};
        wp.length = W; wp.alongX = true;
        wp.id = storey + "/wall-south";
        ArchitecturalComponents::addWall(e.plan(), wp);
        wp.center = {0.0f, fy, -D * 0.5f + t * 0.5f};
        wp.id = storey + "/wall-north";
        ArchitecturalComponents::addWall(e.plan(), wp);
        wp.center = {-W * 0.5f + t * 0.5f, fy, 0.0f};
        wp.length = D; wp.alongX = false;
        wp.id = storey + "/wall-west";
        ArchitecturalComponents::addWall(e.plan(), wp);
        wp.center = {W * 0.5f - t * 0.5f, fy, 0.0f};
        wp.id = storey + "/wall-east";
        ArchitecturalComponents::addWall(e.plan(), wp);
    }
    e.wallTop = y1; e.topW = W; e.topD = D;
    // Wing floor slabs (N/S full width, E/W between them) and courtyard paving.
    auto wingFloor = [&](const glm::vec3& center, float width, float depth, const std::string& id) {
        ArchitecturalComponents::FloorParams sp;
        sp.center = center;
        sp.width = width;
        sp.depth = depth;
        sp.thickness = 0.16f;
        sp.role = p.floorRole;
        sp.id = id;
        sp.group = "floors";
        sp.tile = 0.3f;
        ArchitecturalComponents::addFloorSlab(e.plan(), sp);
    };
    wingFloor({0.0f, y0 - 0.08f, -(cd * 0.5f + (D - cd) * 0.25f)},
              W - 2.0f * t, (D - cd) * 0.5f - t, "floors/north-wing");
    wingFloor({0.0f, y0 - 0.08f, (cd * 0.5f + (D - cd) * 0.25f)},
              W - 2.0f * t, (D - cd) * 0.5f - t, "floors/south-wing");
    wingFloor({-(cw * 0.5f + (W - cw) * 0.25f), y0 - 0.08f, 0.0f},
              (W - cw) * 0.5f - t, cd, "floors/west-wing");
    wingFloor({(cw * 0.5f + (W - cw) * 0.25f), y0 - 0.08f, 0.0f},
              (W - cw) * 0.5f - t, cd, "floors/east-wing");
    wingFloor({0.0f, y0 - 0.06f, 0.0f}, cw, cd, "floors/courtyard-paving");
    // Partition walls between wings (with interior doors).
    const float pzN = -cd * 0.5f, pzS = cd * 0.5f;
    const float pxW = -cw * 0.5f, pxE = cw * 0.5f;
    e.box(Op::Add, p.wallRole, {-(pxW + x0) * 0.0f + (-W * 0.25f - cw * 0.25f), y0 + e.storeyH * 0.5f, pzN},
          {(W - cw) * 0.5f - t, e.storeyH - 0.12f, 0.14f}, "interior-walls", "partition-nw", 0.24f);
    e.box(Op::Add, p.wallRole, {(W * 0.25f + cw * 0.25f), y0 + e.storeyH * 0.5f, pzN},
          {(W - cw) * 0.5f - t, e.storeyH - 0.12f, 0.14f}, "interior-walls", "partition-ne", 0.24f);
    e.box(Op::Add, p.wallRole, {-(W * 0.25f + cw * 0.25f), y0 + e.storeyH * 0.5f, pzS},
          {(W - cw) * 0.5f - t, e.storeyH - 0.12f, 0.14f}, "interior-walls", "partition-sw", 0.24f);
    e.box(Op::Add, p.wallRole, {(W * 0.25f + cw * 0.25f), y0 + e.storeyH * 0.5f, pzS},
          {(W - cw) * 0.5f - t, e.storeyH - 0.12f, 0.14f}, "interior-walls", "partition-se", 0.24f);
    // Rooms around the courtyard (non-overlapping).
    e.room("north-room", roman ? "Triclinium" : "Main room",
           ResidentialRoom::Function::Living,
           {x0 + 0.15f, y0, z0 + 0.05f}, {x1 - 0.15f, y1, pzN - 0.1f}, 0);
    e.room("south-room", roman ? "Atrium / entrance" : "Entrance hall",
           ResidentialRoom::Function::Hall,
           {x0 + 0.15f, y0, pzS + 0.1f}, {x1 - 0.15f, y1, z1 - 0.05f}, 0);
    e.room("west-room", roman ? "Culina" : "Kitchen / bedroom",
           ResidentialRoom::Function::Kitchen,
           {x0 + 0.05f, y0, pzN + 0.1f}, {pxW - 0.1f, y1, pzS - 0.1f}, 0);
    e.room("east-room", roman ? "Cubicula" : "Bedroom",
           ResidentialRoom::Function::Bedroom,
           {pxE + 0.1f, y0, pzN + 0.1f}, {x1 - 0.05f, y1, pzS - 0.1f}, 0);
    e.room("courtyard", roman ? "Peristyle garden" : "Courtyard",
           ResidentialRoom::Function::Courtyard,
           {-cw * 0.5f + 0.05f, y0, -cd * 0.5f + 0.05f},
           {cw * 0.5f - 0.05f, y1, cd * 0.5f - 0.05f}, 0, true);
    // Interior doors through the partition walls near courtyard corners.
    e.box(Op::Cut, Role::StoneWall, {-(W * 0.25f + cw * 0.25f), y0 + 0.99f, pzN},
          {0.8f, 1.98f, 0.34f}, "openings-cut", "interior-door-cut", 0.16f);
    e.box(Op::Cut, Role::StoneWall, {(W * 0.25f + cw * 0.25f), y0 + 0.99f, pzS},
          {0.8f, 1.98f, 0.34f}, "openings-cut", "interior-door-cut", 0.16f);
    // Arcade columns around courtyard (shared column component with style order).
    const float colH = e.storeyH - 0.25f;
    const Role colRole = roman ? Role::StoneTrim : p.trimRole;
    const auto order = p.componentStyle.column ==
                               ArchitecturalComponentStyle::ColumnOrder::None
                           ? ArchitecturalComponentStyle::ColumnOrder::Tuscan
                           : p.componentStyle.column;
    ArchitecturalComponents::addColumnRow(e.plan(), colRole,
        {-cw * 0.5f + 0.2f, y0, cd * 0.5f - 0.2f}, {cw * 0.5f - 0.2f, y0, cd * 0.5f - 0.2f},
        4, colH, 0.34f, order, colRole, "columns/courtyard-south");
    ArchitecturalComponents::addColumnRow(e.plan(), colRole,
        {-cw * 0.5f + 0.2f, y0, -cd * 0.5f + 0.2f}, {cw * 0.5f - 0.2f, y0, -cd * 0.5f + 0.2f},
        4, colH, 0.34f, order, colRole, "columns/courtyard-north");
    ArchitecturalComponents::addColumnRow(e.plan(), colRole,
        {-cw * 0.5f + 0.2f, y0, -cd * 0.5f + 0.2f}, {-cw * 0.5f + 0.2f, y0, cd * 0.5f - 0.2f},
        3, colH, 0.34f, order, colRole, "columns/courtyard-west");
    ArchitecturalComponents::addColumnRow(e.plan(), colRole,
        {cw * 0.5f - 0.2f, y0, -cd * 0.5f + 0.2f}, {cw * 0.5f - 0.2f, y0, cd * 0.5f - 0.2f},
        3, colH, 0.34f, order, colRole, "columns/courtyard-east");
    // Courtyard fountain/impluvium.
    ArchitecturalComponents::addFountainBasin(e.plan(), {0.0f, y0, 0.0f},
        std::min(cw, cd) * 0.22f, 0.42f,
        roman ? Role::StoneTrim : p.trimRole);
    if (p.azulejoAccent)
        ArchitecturalComponents::addAzulejoBench(e.plan(), {0.0f, y0, -cd * 0.5f + 0.55f},
            cw * 0.55f, 0.42f, 0.36f);
    // Wing roofs through the shared roof assembly (flat terraces or gables
    // oriented along each wing, exact wall-top support and eave overhang).
    {
        const float nz = -(cd * 0.5f + (D - cd) * 0.25f);
        const float northSpan = (D - cd) * 0.5f + 0.15f;
        const float westSpan = (W - cw) * 0.5f + 0.15f;
        const float wx = -(cw * 0.5f + (W - cw) * 0.25f);
        const auto emitWingRoof = [&](const glm::vec3& center, float length, float span,
                                      bool ridgeAlongX, const std::string& wingId,
                                      float& outRise) {
            ArchitecturalComponents::RoofParams rp;
            rp.center = {center.x, e.wallTop, center.z};
            rp.length = length;
            rp.span = span;
            rp.ridgeAlongX = ridgeAlongX;
            rp.pitchDeg = p.roofForm == RoofForm::FlatTerrace ? 0.0f
                                                             : clampf(e.pitchDeg, 15.0f, 35.0f);
            rp.eaveOverhang = p.roofForm == RoofForm::FlatTerrace ? 0.10f : 0.30f;
            rp.form = p.roofForm == RoofForm::FlatTerrace
                          ? RoofForm::FlatTerrace
                          : RoofForm::Gable;
            rp.roofRole = p.roofRole;
            rp.trimRole = p.trimRole;
            rp.wallRole = p.wallRole;
            rp.terraceRole = p.floorRole;
            rp.parapetHeight = 0.45f;
            rp.parapetThickness = 0.14f;
            rp.gableVerge = false;
            rp.id = "roof/" + wingId;
            rp.group = "roof";
            rp.tile = 0.3f;
            float rise = 0.0f;
            ArchitecturalComponents::addRoofAssembly(e.plan(), rp, &rise);
            outRise = std::max(outRise, rise);
        };
        float wingRise = 0.0f;
        emitWingRoof({0.0f, e.wallTop, nz}, W, northSpan, true, "north-wing", wingRise);
        emitWingRoof({0.0f, e.wallTop, -nz}, W, northSpan, true, "south-wing", wingRise);
        emitWingRoof({wx, e.wallTop, 0.0f}, cd, westSpan, false, "west-wing", wingRise);
        emitWingRoof({-wx, e.wallTop, 0.0f}, cd, westSpan, false, "east-wing", wingRise);
        if (p.roofForm != RoofForm::FlatTerrace) e.roofRise = wingRise;
    }
    e.door(ResidentialOpening::WallSide::South, 0, 0.0f, 1.1f, 2.15f, 0.0f,
           ResidentialOpening::Kind::Door);
    e.window(ResidentialOpening::WallSide::East, 0, 0.0f, 0.75f, 1.1f, 0.95f);
    e.window(ResidentialOpening::WallSide::West, 0, 0.0f, 0.75f, 1.1f, 0.95f);
    e.window(ResidentialOpening::WallSide::North, 0, 0.0f, 0.95f, 1.4f, 0.9f);
    if (p.chimneyForm != ArchitecturalStyleProfile::ChimneyForm::None)
        e.addChimneyNow(0.3f, -0.15f, 0.7f);
}

void emitMadeira(ResidentialBuilding& b, Emitter& e) {
    auto& p = b.profile;
    e.floors = 1;
    e.shell();
    const float y0 = e.floorBase;
    const float x0 = -e.W * 0.5f + e.t, z0 = -e.D * 0.5f + e.t;
    const float cw = e.W - 2.0f * e.t, cd = e.D - 2.0f * e.t;
    const float splitX = x0 + cw * 0.58f;
    e.partition(splitX, 0.0f, cd, false, y0, 0);
    e.room("ground-living", "Living / kitchen", ResidentialRoom::Function::Living,
           {x0, y0, z0}, {splitX - 0.08f, y0 + e.storeyH, z0 + cd}, 0);
    e.room("ground-byre", "Byre / store", ResidentialRoom::Function::Stable,
           {splitX + 0.08f, y0, z0}, {x0 + cw, y0 + e.storeyH, z0 + cd}, 0);
    e.interiorDoor(splitX, y0, 0.0f, false);
    // Loft inside the steep roof.
    const float loftY = y0 + e.storeyH;
    e.box(Op::Add, p.timberRole, {0.0f, loftY - 0.09f, 0.0f},
          {e.W - 2.0f * e.t, 0.18f, e.D * 0.62f}, "floors", "loft-floor", 0.25f);
    e.room("loft", "Sleeping loft", ResidentialRoom::Function::Attic,
           {x0 + 0.2f, loftY, -e.D * 0.28f},
           {x0 + cw - 0.2f, loftY + 1.75f, e.D * 0.22f}, 1, false);
    // Steep ladder-like stair to loft.
    ArchitecturalComponents::addInteriorStair(e.plan(), p.timberRole,
        {x0 + cw - 0.7f, y0, -e.D * 0.25f}, e.storeyH, 1.6f, 0.75f, false);
    e.door(ResidentialOpening::WallSide::South, 0, -e.W * 0.12f, 0.95f, 2.0f);
    e.frontWindows(1, true);
    e.window(ResidentialOpening::WallSide::East, 0, 0.0f, 0.7f, 1.0f, 1.05f);
    e.window(ResidentialOpening::WallSide::West, 0, 0.0f, 0.7f, 1.0f, 1.05f);
    e.window(ResidentialOpening::WallSide::North, 0, 0.0f, 0.7f, 1.0f, 1.05f);
    ArchitecturalComponents::addHearth(e.plan(), p,
        {x0 + 0.85f, y0, -e.D * 0.5f + e.t + 0.55f}, 1.3f);
}

void emitRenaissanceOrModern(ResidentialBuilding& b, Emitter& e) {
    auto& p = b.profile;
    e.shell();
    const bool modern = p.styleId == "modernism" || p.styleId == "contemporary-european" ||
                        p.styleId == "postmodern" || p.styleId == "brutalism" ||
                        p.styleId == "art-deco" || p.styleId == "portuguese-modernism" ||
                        p.roofForm == RoofForm::FlatTerrace;
    const float y0 = e.floorBase;
    const float heatX = modern ? 0.0f : 0.0f;
    (void)heatX;
    const float x0 = -e.W * 0.5f + e.t;
    // Central hall split with symmetric side rooms on each floor.
    for (int f = 0; f < e.floors; ++f) {
        const float grow = (e.jetty && f > 0) ? 0.28f : 0.0f;
        const float fx0 = -(e.W + 2.0f * grow) * 0.5f + e.t;
        const float fz0 = -(e.D + 2.0f * grow) * 0.5f + e.t;
        const float fcw = e.W + 2.0f * grow - 2.0f * e.t;
        const float fcd = e.D + 2.0f * grow - 2.0f * e.t;
        const float fy = y0 + static_cast<float>(f) * e.storeyH;
        const float leftX = fx0 + fcw * 0.3f;
        const float rightX = fx0 + fcw * 0.7f;
        e.partition(leftX, 0.0f, fcd, false, fy, f);
        e.partition(rightX, 0.0f, fcd, false, fy, f);
        e.room(f == 0 ? "room-left" : "room-upper-left",
               modern ? "Living / room" : "Sala",
               f == 0 ? ResidentialRoom::Function::Living : ResidentialRoom::Function::Bedroom,
               {fx0, fy, fz0}, {leftX - 0.08f, fy + e.storeyH, fz0 + fcd}, f);
        e.room(f == 0 ? "room-center" : "room-upper-center",
               modern ? "Hall / stair" : "Entrance hall",
               ResidentialRoom::Function::Hall,
               {leftX + 0.08f, fy, fz0}, {rightX - 0.08f, fy + e.storeyH, fz0 + fcd}, f);
        e.room(f == 0 ? "room-right" : "room-upper-right",
               modern ? "Kitchen / service" : "Quarto",
               f == 0 ? ResidentialRoom::Function::Kitchen : ResidentialRoom::Function::Bedroom,
               {rightX + 0.08f, fy, fz0}, {fx0 + fcw, fy + e.storeyH, fz0 + fcd}, f);
        e.interiorDoor(leftX, fy, 0.0f, false);
        e.interiorDoor(rightX, fy, 0.0f, false);
    }
    if (e.floors > 1) {
        e.interiorStair({-0.35f, y0, -e.D * 0.28f}, false, 1.0f);
        ArchitecturalComponents::addBalcony(e.plan(), p, std::min(3.0f, e.W * 0.32f),
            e.floorBase + e.storeyH, e.D * 0.5f, 0.85f, 0.0f);
    }
    // Symmetric entrance: double columns for Renaissance/Neoclassical.
    if (!modern) {
        ArchitecturalComponents::FloorParams porch;
        porch.center = {0.0f, -0.06f, e.D * 0.5f + 0.70f};
        porch.width = 3.7f;
        porch.depth = 1.45f;
        porch.thickness = 0.12f;
        porch.role = p.floorRole;
        porch.id = "porch/floor";
        porch.group = "floors";
        porch.tile = 0.25f;
        ArchitecturalComponents::addFloorSlab(e.plan(), porch);
        const auto order = p.componentStyle.column ==
                                   ArchitecturalComponentStyle::ColumnOrder::None
                               ? ArchitecturalComponentStyle::ColumnOrder::Composite
                               : p.componentStyle.column;
        ArchitecturalComponents::addColumnRow(e.plan(), Role::StoneTrim,
            {-1.2f, 0.0f, e.D * 0.5f + 0.7f}, {-1.2f, 0.0f, e.D * 0.5f + 0.7f},
            1, 2.7f, 0.3f, order, Role::StoneTrim, "porch/column-west");
        ArchitecturalComponents::addColumnRow(e.plan(), Role::StoneTrim,
            {1.2f, 0.0f, e.D * 0.5f + 0.7f}, {1.2f, 0.0f, e.D * 0.5f + 0.7f},
            1, 2.7f, 0.3f, order, Role::StoneTrim, "porch/column-east");
        ArchitecturalComponents::addBox(e.plan(), Op::Add, Role::StoneTrim,
            {0.0f, 2.78f, e.D * 0.5f + 0.7f}, {3.0f, 0.18f, 0.75f}, "porch", "porch/entablature", 0.25f);
    }
    e.door(ResidentialOpening::WallSide::South, 0, 0.0f, modern ? 1.25f : 1.15f,
           modern ? 2.3f : 2.15f);
    // Symmetric window bays on south façade.
    for (int f = 0; f < e.floors; ++f) {
        const float y = y0 + static_cast<float>(f) * e.storeyH;
        (void)y;
        if (modern) {
            e.window(ResidentialOpening::WallSide::South, f, -e.W * 0.26f, e.W * 0.24f, 1.65f, 0.75f);
            e.window(ResidentialOpening::WallSide::South, f, e.W * 0.26f, e.W * 0.24f, 1.65f, 0.75f);
        } else {
            e.window(ResidentialOpening::WallSide::South, f, -e.W * 0.27f);
            e.window(ResidentialOpening::WallSide::South, f, e.W * 0.27f);
        }
        e.window(ResidentialOpening::WallSide::East, f, 0.0f);
        e.window(ResidentialOpening::WallSide::West, f, 0.0f);
        e.window(ResidentialOpening::WallSide::North, f, 0.0f);
    }
    if (!modern) {
        ArchitecturalComponents::addHearth(e.plan(), p,
            {x0 + 0.35f, y0, -e.D * 0.5f + e.t + 0.55f}, 1.45f);
    }
    if (modern) {
        // Horizontal concrete floor bands on the facade.
        for (int f = 0; f <= e.floors; ++f) {
            const float y = y0 + static_cast<float>(f) * e.storeyH;
            e.box(Op::Add, Role::ModernConcrete,
                  {0.0f, y, e.D * 0.5f + 0.05f},
                  {e.W + 0.3f, 0.18f, 0.22f}, "modern-frame", "floor-band", 0.3f);
        }
    }
}

}  // namespace

int ResidentialBuildingGenerator::resolveYear(const HistoricalDatabase& db,
                                              const ResidentialBuildingConfig& config,
                                              const HistoricalStyle* style) {
    if (config.year > -1000000) return config.year;
    if (!config.periodId.empty()) {
        if (const HistoricalPeriod* period = db.findPeriod(config.periodId)) {
            if (period->dateRange.openEnded) return period->dateRange.fromYear;
            return (period->dateRange.fromYear + period->dateRange.toYear) / 2;
        }
    }
    if (style && !style->applicability.empty()) {
        const auto& range = style->applicability.front().dateRange;
        if (range.openEnded) return std::max(range.fromYear, 1850);
        return (range.fromYear + range.toYear) / 2;
    }
    if (style && !style->periodIds.empty()) {
        if (const HistoricalPeriod* period = db.findPeriod(style->periodIds.front())) {
            if (period->dateRange.openEnded) return period->dateRange.fromYear;
            return (period->dateRange.fromYear + period->dateRange.toYear) / 2;
        }
    }
    return 1500;
}

ResidentialBuilding ResidentialBuildingGenerator::generate(
    const HistoricalDatabase& db, const ResidentialBuildingConfig& config,
    std::string* error) {
    ResidentialBuilding b;
    b.config = config;
    ResidentialBuildingConfig cfg = config;
    if (cfg.regionId.empty()) cfg.regionId = "portugal-minho";
    if (cfg.styleId.empty()) cfg.styleId = "portuguese-vernacular";
    if (cfg.typologyId.empty()) cfg.typologyId = "house";
    b.config = cfg;

    const HistoricalStyle* style = db.findStyle(cfg.styleId);
    if (!style) {
        b.plan.warnings.push_back("Unknown style '" + cfg.styleId +
                                  "'; falling back to portuguese-vernacular");
        b.plan.provenance.push_back("style-fallback:" + cfg.styleId);
        cfg.styleId = "portuguese-vernacular";
        style = db.findStyle(cfg.styleId);
    }
    b.resolvedStyleId = cfg.styleId;
    b.resolvedRegionId = cfg.regionId;
    const int year = resolveYear(db, cfg, style);
    b.resolvedYear = year;
    if (!cfg.periodId.empty()) b.resolvedPeriodId = cfg.periodId;
    else if (style && !style->periodIds.empty()) b.resolvedPeriodId = style->periodIds.front();
    b.profile = ArchitecturalStyleCatalog::resolve(db, cfg.styleId, cfg.regionId,
                                                   cfg.typologyId, b.resolvedPeriodId);
    if (style) b.evidence = style->evidence.level;
    else b.evidence = EvidenceLevel::Plausible;

    // Historical query provenance.
    HistoricalQueryContext ctx;
    ctx.regionId = cfg.regionId; ctx.year = year; ctx.periodId = b.resolvedPeriodId;
    ctx.cultureIds = cfg.cultureIds; ctx.styleId = cfg.styleId; ctx.typologyId = cfg.typologyId;
    for (const auto& c : db.stylesFor(ctx)) {
        if (c.id == cfg.styleId) {
            b.plan.provenance.push_back("style-compatibility:" + c.reason);
            if (c.hardRejected) {
                b.plan.warnings.push_back("Selected style is not documented for " +
                                          cfg.regionId + " in " + std::to_string(year));
            }
            break;
        }
    }
    for (const auto& c : db.culturesFor(ctx)) {
        if (!c.hardRejected && c.score > 0.55) {
            b.plan.provenance.push_back("culture:" + c.id);
        }
    }
    const BuildingTypology* typology = db.findTypology(cfg.typologyId);
    if (!typology) {
        b.plan.warnings.push_back("Unknown typology '" + cfg.typologyId + "'");
    } else {
        b.plan.provenance.push_back("typology:" + typology->id);
    }
    for (const auto& mat : b.profile.historicalMaterialIds) {
        b.plan.materialIds.push_back(mat);
        if (year > -1000000 && db.findRegion(cfg.regionId) &&
            !db.materialAvailableIn(mat, cfg.regionId, year)) {
            b.plan.warnings.push_back("material outside availability window: " + mat);
        }
    }
    if (b.profile.regionId == "portugal-alentejo" && year > -1000000 && year < 1700) {
        // Historical soft note: cork economy expands later; no hard error.
    }

    // Resolve dimensions with deterministic streams.
    ArchitecturalVariation dimRng(cfg.seed, 0x51A7ull);
    Emitter e(b, ArchitecturalVariation::mix(cfg.seed, 0xD1A3ull));
    auto& p = b.profile;
    e.W = cfg.width > 0.0f ? clampf(cfg.width, 4.0f, 30.0f)
                           : dimRng.range(p.widthMin, p.widthMax);
    e.D = cfg.depth > 0.0f ? clampf(cfg.depth, 3.5f, 24.0f)
                           : dimRng.range(p.depthMin, p.depthMax);
    if (p.regionId == "portugal-madeira") e.W = std::min(e.W, 8.5f);
    if (p.regionId == "portugal-algarve") e.W = std::max(e.W, 7.0f);
    e.t = cfg.wallThickness > 0.0f ? clampf(cfg.wallThickness, 0.18f, 1.4f)
                                   : dimRng.range(p.wallThicknessMin, p.wallThicknessMax);
    // Keep wall thickness proportionate to building span.
    e.t = std::min(e.t, std::min(e.W, e.D) * 0.12f);
    e.floors = cfg.floors > 0 ? std::clamp(cfg.floors, 1, 4) : p.defaultFloors;
    if (p.planForm == PlanForm::MadeiraAframe || p.planForm == PlanForm::AlgarveTerrace ||
        p.planForm == PlanForm::AlentejoWing || p.planForm == PlanForm::Courtyard ||
        p.planForm == PlanForm::RomanDomus) {
        if (cfg.floors <= 0) e.floors = 1;
    }
    if (p.planForm == PlanForm::AlgarveTerrace && p.roofForm != RoofForm::FlatTerrace) {
        // Algarve açoteia is a defining characteristic.
        p.roofForm = RoofForm::FlatTerrace;
    }
    if (p.planForm == PlanForm::MadeiraAframe) p.roofForm = RoofForm::SteepThatch;
    e.storeyH = dimRng.range(p.storeyHeightMin, p.storeyHeightMax);
    if (p.regionId == "portugal-madeira") e.storeyH = 2.45f;
    e.floorBase = 0.35f;
    e.pitchDeg = cfg.roofPitchDeg >= 0.0f ? clampf(cfg.roofPitchDeg, 0.0f, 70.0f)
                                          : dimRng.range(p.roofPitchMinDeg, p.roofPitchMaxDeg);
    if (p.roofForm == RoofForm::SteepThatch) e.pitchDeg = clampf(e.pitchDeg, 52.0f, 68.0f);
    if (p.roofForm == RoofForm::FlatTerrace) e.pitchDeg = 0.0f;
    b.plan.title = (p.label.empty() ? cfg.regionId : p.label) + " " + cfg.typologyId;
    b.plan.typologyId = cfg.typologyId;
    b.plan.styleId = cfg.styleId;
    b.plan.regionId = cfg.regionId;
    b.plan.periodId = b.resolvedPeriodId;
    b.plan.seed = cfg.seed;

    // Build architectural programme by plan form.
    switch (p.planForm) {
        case PlanForm::MadeiraAframe:
            emitMadeira(b, e);
            break;
        case PlanForm::AlentejoWing:
            emitAlentejoWing(b, e);
            break;
        case PlanForm::Courtyard:
            emitCourtyard(b, e, false);
            break;
        case PlanForm::RomanDomus:
            emitCourtyard(b, e, true);
            break;
        case PlanForm::HalfTimberedHall:
            emitHalfTimbered(b, e);
            break;
        case PlanForm::RenaissanceSymmetric:
            emitRenaissanceOrModern(b, e);
            break;
        case PlanForm::TwoStoreyNorthern:
        default:
            emitStandardHouse(b, e);
            break;
    }
    // Finalize opening cuts/details, roof, chimney, outbuildings.
    e.cutAndDetailOpenings();
    if (p.planForm == PlanForm::Courtyard || p.planForm == PlanForm::RomanDomus) {
        // Roof and chimney already emitted inside emitCourtyard.
    } else {
        e.addRoofNow();
        const float chimneyX = (p.regionId == "portugal-alentejo" || p.regionId == "portugal-algarve")
                                   ? 0.28f : 0.26f;
        e.addChimneyNow(chimneyX, -0.16f, p.regionId == "portugal-madeira" ? 0.55f : 0.85f);
    }
    if (p.planForm == PlanForm::TwoStoreyNorthern) {
        e.addEiraAndCisternNow(true);
        if (p.outbuilding && cfg.includeOutbuilding &&
            (p.regionId == "portugal-douro" || p.regionId == "portugal-tras-os-montes")) {
            const float wingW = 2.8f, wingD = std::min(4.2f, e.D * 0.62f);
            const float wingH = e.storeyH * 0.82f;
            const glm::vec3 wc(e.W * 0.5f + wingW * 0.5f + 0.05f, 0.0f, -e.D * 0.15f);
            ArchitecturalComponents::addOutbuildingWing(b.plan, p, wc, wingW, wingD,
                wingH, clampf(e.pitchDeg, 18.0f, 30.0f));
            e.room("outbuilding-cellar", "Cellar / lagar", ResidentialRoom::Function::Cellar,
                {wc.x - wingW * 0.5f + 0.35f, 0.0f, wc.z - wingD * 0.5f + 0.35f},
                {wc.x + wingW * 0.5f - 0.35f, wingH - 0.3f, wc.z + wingD * 0.5f - 0.35f}, 0);
        }
    }
    if (p.planForm == PlanForm::AlentejoWing) {
        e.addEiraAndCisternNow(false);
    }
    if (p.regionId == "portugal-algarve") {
        ArchitecturalComponents::addCistern(e.plan(), {-e.W * 0.5f - 0.85f, 0.0f, -e.D * 0.08f},
                                           0.5f, 0.9f, Role::StoneTrim);
        ArchitecturalComponents::addEira(e.plan(), {-e.W * 0.22f, 0.0f, e.D * 0.5f + 1.55f},
                                        2.8f, 1.9f, Role::Paving);
    }
    if (p.planForm == PlanForm::RenaissanceSymmetric) {
        ArchitecturalComponents::addEira(e.plan(), {0.0f, 0.0f, -e.D * 0.5f - 2.2f},
                                        3.4f, 2.4f, Role::Paving);
    }
    // Per-primitive simplicity adjustments by detail level. The model
    // "tile" field is the octree SDF minimum cell size, so it must stay well
    // below wall/opening thickness or the raymarch field aliases into holes.
    const float maxCell = cfg.detailLevel <= 0 ? 0.22f
                       : cfg.detailLevel >= 2 ? 0.10f : 0.15f;
    for (auto& prim : b.plan.primitives) {
        prim.tileSize = std::min(prim.tileSize, maxCell);
        if (cfg.detailLevel <= 0) {
            prim.simplifier = 0.12f;
        } else if (cfg.detailLevel >= 2) {
            prim.simplifier = 0.03f;
        }
    }
    if (!cfg.includeInterior) {
        // Remove interior furniture/details but keep partitions for massing? Keep
        // walls/floors/roof/openings; drop hearth/stair/azulejo-bench.
        b.plan.primitives.erase(std::remove_if(b.plan.primitives.begin(), b.plan.primitives.end(),
            [](const ArchitecturalPrimitive& pr) {
                return pr.group == "hearth" || pr.group == "interior-doors" ||
                       pr.group == "interior-stair" || pr.group == "azulejo-bench" ||
                       pr.group == "espigueiro" || pr.group == "eira";
            }), b.plan.primitives.end());
        b.plan.rooms.erase(std::remove_if(b.plan.rooms.begin(), b.plan.rooms.end(),
            [](const ResidentialRoom& r) { return r.function == ResidentialRoom::Function::Attic; }),
            b.plan.rooms.end());
    }
    // Validate.
    b.validation = ArchitecturalValidator::validate(&db, cfg, b.profile, b.plan, year);
    if (!b.validation.valid() && error) {
        *error = "Generated plan failed validation with " +
                 std::to_string(b.validation.errorCount()) + " error(s)";
    }
    return b;
}
