#include "src/world/civilizations/ReligiousBuildingGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "src/world/civilizations/ArchitecturalComponents.hpp"
#include "src/world/civilizations/ArchitecturalVariation.hpp"
#include "src/world/civilizations/ReligiousArchitectureValidator.hpp"
#include "src/world/civilizations/ReligiousComponents.hpp"
#include "src/world/civilizations/ReligiousStyleCatalog.hpp"

namespace {
using Role = ArchitecturalMaterialRole;
using Op = ArchitecturalPrimitive::Operation;
using PlanKind = ReligiousArchitectureProfile::PlanKind;
using VaultKind = ReligiousArchitectureProfile::VaultKind;
using TowerKind = ReligiousArchitectureProfile::TowerKind;
using ArchKind = ArchitecturalComponentStyle::ArchKind;
using Order = ArchitecturalComponentStyle::ColumnOrder;
float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }
std::string twoDigits(int value) {
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%02d", value);
    return buffer;
}

struct RBuilder {
    ReligiousBuilding& b;
    ArchitecturalVariation rng;
    float naveW = 8.0f, aisleW = 2.8f, totalW = 8.0f;
    float bayLen = 4.5f, naveLen = 18.0f, apseDepth = 4.0f, L = 22.0f;
    float t = 0.8f, floorBase = 0.4f, naveH = 8.0f, wallTop = 8.4f;
    float pitch = 30.0f, rise = 0.0f;
    float westZ = -11.0f, eastZ = 11.0f, naveEndZ = 7.0f;
    int bays = 4, aisles = 1;
    bool choir = true;
    float apseW = 6.0f, apseH = 6.0f;

    RBuilder(ReligiousBuilding& building, uint64_t seed) : b(building), rng(seed) {}
    ArchitecturalPlan& plan() { return b.plan; }
    ReligiousArchitectureProfile& profile() { return b.profile; }

    void box(Op op, Role role, const glm::vec3& c, const glm::vec3& s,
             const std::string& g, const std::string& l, float tile = 0.3f,
             const glm::vec3& rot = glm::vec3(0.0f)) {
        ArchitecturalComponents::addBox(plan(), op, role, c, s, g, l, tile, 0.05f, rot);
    }
    void prism(Op op, Role role, const glm::vec3& c, const glm::vec3& s,
               const std::string& g, const std::string& l,
               const glm::vec3& rot = glm::vec3(0.0f)) {
        ArchitecturalComponents::addPrism(plan(), op, role, c, s, g, l, 0.32f, rot);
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
};

void addCrypt(RBuilder& e, float x, float z, float w, float d) {
    // Extend foundation below choir and add crypt room / low walls.
    ArchitecturalComponents::FloorParams cf;
    cf.center = {x, -1.45f, z};
    cf.width = w; cf.depth = d; cf.thickness = 2.6f;
    cf.role = Role::StoneWall; cf.id = "foundation/crypt"; cf.group = "foundation";
    cf.tile = 0.45f;
    (void)ArchitecturalComponents::addFloorSlab(e.plan(), cf);
    ArchitecturalComponents::WallParams cw;
    cw.height = 2.2f; cw.thickness = 0.4f;
    cw.wallRole = Role::StoneWall;
    cw.group = "crypt"; cw.tile = 0.3f;
    cw.center = {x, -2.2f, z + d * 0.5f - 0.2f};
    cw.length = w; cw.alongX = true; cw.id = "crypt/wall-south";
    (void)ArchitecturalComponents::addWall(e.plan(), cw);
    cw.center = {x, -2.2f, z - d * 0.5f + 0.2f};
    cw.id = "crypt/wall-north";
    (void)ArchitecturalComponents::addWall(e.plan(), cw);
    e.box(Op::Add, Role::StoneTrim, {x, -0.25f, z}, {w * 0.45f, 0.3f, 0.9f},
          "crypt", "crypt/altar", 0.25f);
    e.room("crypt", "Crypt", ResidentialRoom::Function::Crypt,
           {x - w * 0.5f + 0.45f, -2.3f, z - d * 0.5f + 0.45f},
           {x + w * 0.5f - 0.45f, -0.45f, z + d * 0.5f - 0.45f}, -1);
}

void addSacristy(RBuilder& e, float centerX, float centerZ, bool leftSide) {
    auto& p = e.profile();
    const float w = 3.2f, d = 4.0f, h = 3.3f;
    const float y0 = e.floorBase;
    ArchitecturalComponents::FloorParams sf;
    sf.center = {centerX, 0.15f, centerZ};
    sf.width = w; sf.depth = d; sf.thickness = 0.3f;
    sf.role = p.wallRole; sf.id = "sacristy/floor"; sf.group = "sacristy";
    sf.tile = 0.32f;
    (void)ArchitecturalComponents::addFloorSlab(e.plan(), sf);
    ArchitecturalComponents::WallParams sw;
    sw.height = h; sw.thickness = 0.4f;
    sw.wallRole = p.wallRole;
    sw.baseRole = p.trimRole;
    sw.group = "sacristy"; sw.tile = 0.30f;
    sw.center = {centerX, y0, centerZ + d * 0.5f - 0.2f};
    sw.length = w; sw.alongX = true; sw.id = "sacristy/wall-south";
    (void)ArchitecturalComponents::addWall(e.plan(), sw);
    sw.center = {centerX, y0, centerZ - d * 0.5f + 0.2f};
    sw.id = "sacristy/wall-north";
    (void)ArchitecturalComponents::addWall(e.plan(), sw);
    sw.center = {centerX - w * 0.5f + 0.2f, y0, centerZ};
    sw.length = d; sw.alongX = false; sw.id = "sacristy/wall-west";
    (void)ArchitecturalComponents::addWall(e.plan(), sw);
    sw.center = {centerX + w * 0.5f - 0.2f, y0, centerZ};
    sw.id = "sacristy/wall-east";
    (void)ArchitecturalComponents::addWall(e.plan(), sw);
    ResidentialOpening door;
    door.id = "sacristy/door";
    door.kind = ResidentialOpening::Kind::Door;
    door.wall = leftSide ? ResidentialOpening::WallSide::East
                         : ResidentialOpening::WallSide::West;
    const float wallX = centerX + (leftSide ? 1.0f : -1.0f) * (w * 0.5f - 0.2f);
    door.center = {wallX, y0 + 0.02f, centerZ};
    door.width = 0.82f; door.height = 2.02f; door.wallThickness = 0.4f;
    door.floorIndex = 0;
    e.plan().openings.push_back(door);
    ArchitecturalStyleProfile proxy;
    proxy.wallRole = p.wallRole; proxy.trimRole = p.trimRole;
    proxy.timberRole = Role::Timber; proxy.roofRole = p.roofRole;
    proxy.floorRole = p.floorRole; proxy.accentRole = p.accentRole;
    proxy.componentStyle = p.componentStyle;
    proxy.componentStyle.arch = ArchitecturalComponentStyle::ArchKind::Flat;
    proxy.shutterForm = ArchitecturalStyleProfile::ShutterForm::None;
    ArchitecturalComponents::addOpeningCut(e.plan(), door, proxy.componentStyle);
    ArchitecturalComponents::OpeningParams op;
    op.archKind = ArchitecturalComponentStyle::ArchKind::Flat;
    op.deepReveal = true; op.surround = true; op.frame = true;
    op.mullions = false; op.shuttersFollowOpening = false; op.threshold = true;
    (void)ArchitecturalComponents::addOpeningDetailsEx(e.plan(), door, proxy, op);
    ArchitecturalComponents::RoofParams rp;
    rp.center = {centerX, y0 + h, centerZ};
    rp.length = w;
    rp.span = d;
    rp.ridgeAlongX = true;
    rp.pitchDeg = 29.0f;
    rp.eaveOverhang = 0.25f;
    rp.form = ArchitecturalStyleProfile::RoofForm::Gable;
    rp.roofRole = p.roofRole;
    rp.trimRole = p.trimRole;
    rp.wallRole = p.wallRole;
    rp.terraceRole = p.floorRole;
    rp.gableVerge = false;
    rp.id = "sacristy/roof";
    rp.group = "sacristy";
    rp.tile = 0.30f;
    (void)ArchitecturalComponents::addRoofAssembly(e.plan(), rp, nullptr);
    e.room("sacristy", "Sacristy", ResidentialRoom::Function::Sacristy,
           {centerX - w * 0.5f + 0.4f, y0, centerZ - d * 0.5f + 0.4f},
           {centerX + w * 0.5f - 0.4f, y0 + h, centerZ + d * 0.5f - 0.4f}, 0);
}

void addMonastery(RBuilder& e) {
    auto& p = e.profile();
    const float S = p.cloisterSize;
    const glm::vec3 origin(e.totalW * 0.5f + 2.5f + S * 0.5f, 0.0f, -e.L * 0.08f);
    const float walkH = 4.0f;
    ReligiousComponents::addCloister(e.plan(), p, origin, S, walkH, p.roofRole);
    // Ranges around the cloister: north, south, east.
    const float rangeD = 5.2f;
    const float rangeH = 4.0f;
    const glm::vec3 northC(origin.x, 0.0f, origin.z - S * 0.5f - rangeD * 0.5f - 0.1f);
    const glm::vec3 southC(origin.x, 0.0f, origin.z + S * 0.5f + rangeD * 0.5f + 0.1f);
    const glm::vec3 eastC(origin.x + S * 0.5f + rangeD * 0.5f + 0.1f, 0.0f, origin.z);
    ReligiousComponents::addMonasticRange(e.plan(), p, northC, S, rangeD, rangeH, "dormitory");
    ReligiousComponents::addMonasticRange(e.plan(), p, southC, S, rangeD, rangeH, "refectory");
    ReligiousComponents::addMonasticRange(e.plan(), p, eastC, rangeD, S, rangeH, "chapter-house");
    // North range: kitchen at west end + dormitory occupying the remainder.
    const float northSpan = S;
    const float northX0 = northC.x - northSpan * 0.5f + 0.4f;
    const float northX1 = northC.x + northSpan * 0.5f - 0.4f;
    const float nz0 = northC.z - rangeD * 0.5f + 0.4f;
    const float nz1 = northC.z + rangeD * 0.5f - 0.4f;
    const float kitchenSplit = northX0 + northSpan * 0.28f;
    e.room("kitchen", "Kitchen", ResidentialRoom::Function::Kitchen,
           {northX0, 0.3f, nz0}, {kitchenSplit - 0.15f, 0.3f + rangeH - 0.2f, nz1}, 0);
    e.room("dormitory", "Dormitory", ResidentialRoom::Function::Dormitory,
           {kitchenSplit + 0.15f, 0.3f, nz0}, {northX1, 0.3f + rangeH - 0.2f, nz1}, 0);
    // South range: cellar at west end + refectory occupying the remainder.
    const float southX0 = southC.x - northSpan * 0.5f + 0.4f;
    const float southX1 = southC.x + northSpan * 0.5f - 0.4f;
    const float sz0 = southC.z - rangeD * 0.5f + 0.4f;
    const float sz1 = southC.z + rangeD * 0.5f - 0.4f;
    const float cellarSplit = southX0 + northSpan * 0.3f;
    e.room("cellar", "Cellar / storage", ResidentialRoom::Function::Cellar,
           {southX0, 0.3f, sz0}, {cellarSplit - 0.15f, 0.3f + rangeH - 0.2f, sz1}, 0);
    e.room("refectory", "Refectory", ResidentialRoom::Function::Refectory,
           {cellarSplit + 0.15f, 0.3f, sz0}, {southX1, 0.3f + rangeH - 0.2f, sz1}, 0);
    // East range: chapter house north half, library/scriptorium south half.
    const float ez0 = origin.z - S * 0.5f + 0.4f;
    const float ez1 = origin.z + S * 0.5f - 0.4f;
    const float ezMid = origin.z;
    const float ex0 = eastC.x - rangeD * 0.5f + 0.4f;
    const float ex1 = eastC.x + rangeD * 0.5f - 0.4f;
    e.room("chapter-house", "Chapter house", ResidentialRoom::Function::ChapterHouse,
           {ex0, 0.3f, ez0}, {ex1, 0.3f + rangeH - 0.2f, ezMid - 0.15f}, 0);
    e.room("library", "Library / scriptorium", ResidentialRoom::Function::Library,
           {ex0, 0.3f, ezMid + 0.15f}, {ex1, 0.3f + rangeH - 0.2f, ez1}, 0);
    // Refectory tables and benches.
    for (int i = -2; i <= 2; ++i) {
        e.box(Op::Add, Role::Timber, {southC.x + static_cast<float>(i) * (S * 0.16f), 1.2f, southC.z},
              {0.9f, 0.12f, rangeD * 0.62f}, "refectory", "refectory-table", 0.25f);
        e.box(Op::Add, Role::Timber, {southC.x + static_cast<float>(i) * (S * 0.16f) + 0.6f, 0.7f, southC.z},
              {0.3f, 0.5f, rangeD * 0.58f}, "refectory", "refectory-bench", 0.25f);
    }
    // Chapter house benches / lectern.
    e.box(Op::Add, Role::Timber, {eastC.x - 1.2f, 1.0f, eastC.z}, {0.8f, 0.8f, S * 0.25f},
          "chapter-house", "chapter-bench", 0.25f);
    // Kitchen chimney in north-west range corner.
    const glm::vec3 kitchenC(northC.x - S * 0.34f, 0.0f, northC.z);
    e.box(Op::Add, p.wallRole, {kitchenC.x, rangeH + 0.9f, kitchenC.z - rangeD * 0.25f},
          {0.6f, 2.2f, 0.6f}, "chimney", "kitchen-chimney", 0.25f);
    e.box(Op::Add, p.trimRole, {kitchenC.x, rangeH + 2.1f, kitchenC.z - rangeD * 0.25f},
          {0.8f, 0.15f, 0.8f}, "chimney", "kitchen-chimney-cap", 0.22f);
}

}  // namespace

int ReligiousBuildingGenerator::resolveYear(const HistoricalDatabase& db,
                                            const ReligiousBuildingConfig& config,
                                            const HistoricalStyle* style) {
    if (config.year > -1000000) return config.year;
    if (!config.periodId.empty()) {
        if (const HistoricalPeriod* p = db.findPeriod(config.periodId)) {
            if (p->dateRange.openEnded) return p->dateRange.fromYear;
            return (p->dateRange.fromYear + p->dateRange.toYear) / 2;
        }
    }
    if (style && !style->applicability.empty()) {
        const auto& r = style->applicability.front().dateRange;
        if (r.openEnded) return std::max(r.fromYear, 1850);
        return (r.fromYear + r.toYear) / 2;
    }
    if (style && !style->periodIds.empty()) {
        if (const HistoricalPeriod* p = db.findPeriod(style->periodIds.front())) {
            if (p->dateRange.openEnded) return p->dateRange.fromYear;
            return (p->dateRange.fromYear + p->dateRange.toYear) / 2;
        }
    }
    return 1500;
}

ReligiousBuilding ReligiousBuildingGenerator::generate(
    const HistoricalDatabase& db, const ReligiousBuildingConfig& config,
    std::string* error) {
    ReligiousBuilding b;
    ReligiousBuildingConfig cfg = config;
    if (cfg.regionId.empty()) cfg.regionId = "portugal-minho";
    if (cfg.styleId.empty()) cfg.styleId = "portuguese-romanesque";
    if (cfg.typologyId.empty()) cfg.typologyId = "parish-church";
    b.config = cfg;
    const HistoricalStyle* style = db.findStyle(cfg.styleId);
    if (!style) {
        b.plan.warnings.push_back("Unknown style '" + cfg.styleId + "'; using portuguese-romanesque");
        cfg.styleId = "portuguese-romanesque";
        style = db.findStyle(cfg.styleId);
    }
    b.resolvedStyleId = cfg.styleId;
    b.resolvedRegionId = cfg.regionId;
    const int year = resolveYear(db, cfg, style);
    b.resolvedYear = year;
    if (!cfg.periodId.empty()) b.resolvedPeriodId = cfg.periodId;
    else if (style && !style->periodIds.empty()) b.resolvedPeriodId = style->periodIds.front();
    b.profile = ReligiousStyleCatalog::resolve(db, cfg);
    b.evidence = style ? style->evidence.level : EvidenceLevel::Plausible;

    HistoricalQueryContext ctx;
    ctx.regionId = cfg.regionId; ctx.year = year; ctx.periodId = b.resolvedPeriodId;
    ctx.cultureIds = cfg.cultureIds; ctx.styleId = cfg.styleId; ctx.typologyId = cfg.typologyId;
    for (const auto& c : db.stylesFor(ctx)) {
        if (c.id == cfg.styleId) {
            b.plan.provenance.push_back("style-compatibility:" + c.reason);
            if (c.hardRejected)
                b.plan.warnings.push_back("Style not documented for region/year");
            break;
        }
    }
    if (db.findTypology(cfg.typologyId)) b.plan.provenance.push_back("typology:" + cfg.typologyId);
    else b.plan.warnings.push_back("Unknown typology '" + cfg.typologyId + "'");
    for (const auto& m : b.profile.historicalMaterialIds) {
        b.plan.materialIds.push_back(m);
        if (year > -1000000 && db.findRegion(cfg.regionId) &&
            !db.materialAvailableIn(m, cfg.regionId, year))
            b.plan.warnings.push_back("material outside availability window: " + m);
    }

    RBuilder e(b, ArchitecturalVariation::mix(cfg.seed, 0x5EEDC0DEull));
    auto& p = b.profile;
    ArchitecturalVariation dimRng(cfg.seed, 0x71A3ull);
    e.aisles = std::max(0, p.defaultAisles);
    e.choir = cfg.choir;
    e.bays = std::clamp(p.defaultBays, 1, 12);
    e.naveW = cfg.width > 0.0f ? clampf(cfg.width, 4.5f, 24.0f)
                               : dimRng.range(p.naveWidthMin, p.naveWidthMax);
    e.bayLen = dimRng.range(p.bayLengthMin, p.bayLengthMax);
    e.aisleW = e.aisles > 0 ? 2.8f : 0.0f;
    e.totalW = e.naveW + 2.0f * e.aisles * e.aisleW;
    e.naveLen = static_cast<float>(e.bays) * e.bayLen;
    e.apseDepth = (p.planKind == PlanKind::MosqueHypostyle ||
                   p.planKind == PlanKind::SynagogueHall) ? 0.0f : p.apseDepth;
    e.L = e.naveLen + e.apseDepth;
    if (cfg.length > 0.0f) {
        e.L = clampf(cfg.length, 6.0f, 120.0f);
        e.bayLen = std::max(2.5f, (e.L - e.apseDepth) / static_cast<float>(e.bays));
        e.naveLen = static_cast<float>(e.bays) * e.bayLen;
        e.L = e.naveLen + e.apseDepth;
    }
    e.t = dimRng.range(p.wallThicknessMin, p.wallThicknessMax);
    e.t = std::min(e.t, std::min(e.naveW, e.L) * 0.13f);
    e.floorBase = 0.4f;
    e.naveH = cfg.naveHeight > 0.0f ? clampf(cfg.naveHeight, 4.0f, 40.0f)
                                    : dimRng.range(p.naveHeightMin, p.naveHeightMax);
    if (p.planKind == PlanKind::Chapel) e.naveH = std::min(e.naveH, 6.0f);
    e.wallTop = e.floorBase + e.naveH;
    e.pitch = dimRng.range(p.roofPitchMinDeg, p.roofPitchMaxDeg);
    e.pitch = clampf(e.pitch, 10.0f, 65.0f);
    e.rise = 0.5f * (e.naveW + 0.8f) * std::tan(glm::radians(e.pitch));
    e.westZ = -e.L * 0.5f;
    e.eastZ = e.L * 0.5f;
    e.naveEndZ = e.eastZ - e.apseDepth;
    e.apseW = (p.apseKind == ReligiousArchitectureProfile::ApseKind::ArchedNiche)
                  ? std::max(3.0f, e.naveW * 0.45f)
                  : std::max(3.5f, e.naveW * 0.8f);
    e.apseH = e.naveH * 0.86f;

    b.plan.title = p.label + " " + cfg.typologyId;
    b.plan.typologyId = cfg.typologyId;
    b.plan.styleId = cfg.styleId;
    b.plan.regionId = cfg.regionId;
    b.plan.periodId = b.resolvedPeriodId;
    b.plan.seed = cfg.seed;

    // ---- Foundations and floors (shared foundation component) ----
    ArchitecturalComponents::FoundationParams fp;
    fp.center = {0.0f, -0.44f, 0.0f};
    fp.width = e.totalW;
    fp.depth = e.L;
    fp.wallThickness = std::min(0.25f, std::max(0.05f, e.t * 0.25f));
    fp.floorY = e.floorBase;
    fp.footingThickness = 0.44f;
    fp.plinthOverhang = 0.10f;
    fp.footingOverhang = 0.45f;
    fp.floorThickness = 0.12f;
    fp.plinthCourses = 1;
    fp.steppedFooting = true;
    fp.floorSlab = true;
    fp.footingRole = p.wallRole == Role::ModernConcrete ? Role::ModernConcrete : Role::StoneTrim;
    fp.plinthRole = Role::StoneTrim;
    fp.floorRole = p.floorRole;
    fp.id = "foundation/main";
    fp.group = "foundation";
    fp.tile = 0.45f;
    ArchitecturalComponents::addFoundation(e.plan(), fp);

    // ---- Main walls: west facade, nave walls, aisle outer walls ----
    const float wallH = e.naveH;
    ArchitecturalComponents::WallParams wp;
    wp.height = wallH;
    wp.thickness = e.t;
    wp.wallRole = p.wallRole;
    wp.baseRole = p.trimRole;
    wp.baseCourse = true;
    wp.baseHeight = 0.38f;
    wp.baseProjection = 0.025f;
    wp.group = "walls";
    wp.tile = 0.30f;
    wp.center = {0.0f, e.floorBase, e.westZ + e.t * 0.5f};
    wp.length = e.totalW; wp.alongX = true; wp.id = "facade/west";
    ArchitecturalComponents::addWall(e.plan(), wp);
    const float sideZ0 = e.westZ, sideZ1 = e.naveEndZ;
    const float sideLen = sideZ1 - sideZ0;
    const float sideMidZ = 0.5f * (sideZ0 + sideZ1);
    if (e.aisles > 0) {
        // Nave arcade walls/piers at x = +-naveW/2; outer aisle walls lower.
        const float aisleTop = e.floorBase + wallH * 0.64f;
        const float aisleWallH = aisleTop - e.floorBase;
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            const std::string side = sign > 0 ? "east" : "west";
            ArchitecturalComponents::WallParams aisle;
            aisle.height = aisleWallH;
            aisle.thickness = e.t;
            aisle.wallRole = p.wallRole;
            aisle.baseRole = p.trimRole;
            aisle.baseCourse = true; aisle.baseHeight = 0.34f; aisle.baseProjection = 0.02f;
            aisle.group = "aisle-walls";
            aisle.center = {sign * (e.totalW * 0.5f - e.t * 0.5f), e.floorBase, sideMidZ};
            aisle.length = sideLen; aisle.alongX = false;
            aisle.id = "aisle-walls/" + side + "/outer";
            aisle.tile = 0.30f;
            ArchitecturalComponents::addWall(e.plan(), aisle);
            ArchitecturalComponents::WallParams arcadeWall;
            arcadeWall.height = wallH;
            arcadeWall.thickness = e.t * 0.75f;
            arcadeWall.wallRole = p.wallRole;
            arcadeWall.baseRole = p.trimRole;
            arcadeWall.group = "walls";
            arcadeWall.center = {sign * (e.naveW * 0.5f), e.floorBase, sideMidZ};
            arcadeWall.length = sideLen; arcadeWall.alongX = false;
            arcadeWall.id = "nave/" + side + "/arcade-wall";
            arcadeWall.tile = 0.30f;
            ArchitecturalComponents::addWall(e.plan(), arcadeWall);
            // Aisle lean-to roof.
            const float midX = sign * (e.naveW * 0.5f + e.aisleW * 0.5f);
            const float roofY = 0.5f * (e.wallTop + aisleTop) + 0.25f;
            e.box(Op::Add, p.roofRole,
                  {midX, roofY, sideMidZ},
                  {e.aisleW + 0.6f, 0.22f, sideLen + 0.5f},
                  "aisle-roof", "aisle-roof/" + side + "/leanto", 0.32f,
                  {0.0f, 0.0f, -sign * 15.0f});
        }
    } else {
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            const std::string side = sign > 0 ? "east" : "west";
            ArchitecturalComponents::WallParams sw;
            sw.height = wallH;
            sw.thickness = e.t;
            sw.wallRole = p.wallRole;
            sw.baseRole = p.trimRole;
            sw.baseCourse = true; sw.baseHeight = 0.38f; sw.baseProjection = 0.025f;
            sw.group = "walls";
            sw.center = {sign * (e.totalW * 0.5f - e.t * 0.5f), e.floorBase, sideMidZ};
            sw.length = sideLen; sw.alongX = false;
            sw.id = "nave/" + side + "/side-wall";
            sw.tile = 0.30f;
            ArchitecturalComponents::addWall(e.plan(), sw);
        }
    }
    // End wall between nave and apse (chancel arch wall) with opening cut.
    if (e.apseDepth > 0.0f) {
        const float apseWallZ = e.naveEndZ;
        const float archW = std::max(2.6f, e.apseW * 0.62f);
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            const float segW = (e.totalW * 0.5f - archW * 0.5f);
            ArchitecturalComponents::WallParams cw;
            cw.height = wallH;
            cw.thickness = e.t;
            cw.wallRole = p.wallRole;
            cw.group = "walls";
            cw.center = {sign * (archW * 0.5f + segW * 0.5f), e.floorBase,
                         apseWallZ + e.t * 0.5f};
            cw.length = segW; cw.alongX = true;
            cw.id = "nave/chancel-arch-wall-" + std::string(sign > 0 ? "east" : "west");
            cw.tile = 0.30f;
            ArchitecturalComponents::addWall(e.plan(), cw);
        }
        ArchitecturalComponents::WallParams lintel;
        lintel.height = 1.2f;
        lintel.thickness = e.t;
        lintel.wallRole = p.wallRole;
        lintel.group = "walls";
        lintel.center = {0.0f, e.floorBase + wallH - 1.2f, apseWallZ + e.t * 0.5f};
        lintel.length = archW; lintel.alongX = true;
        lintel.id = "nave/chancel-arch-lintel";
        lintel.tile = 0.30f;
        ArchitecturalComponents::addWall(e.plan(), lintel);
    }

    // ---- Apse ----
    if (e.apseDepth > 0.0f) {
        const float backZ = e.eastZ - e.t * 0.5f;
        ArchitecturalComponents::WallParams aw;
        aw.height = e.apseH;
        aw.thickness = e.t;
        aw.wallRole = p.wallRole;
        aw.group = "apse";
        aw.tile = 0.30f;
        aw.center = {0.0f, e.floorBase, backZ};
        aw.length = e.apseW; aw.alongX = true;
        aw.id = "apse/east";
        ArchitecturalComponents::addWall(e.plan(), aw);
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            aw.center = {sign * (e.apseW * 0.5f - e.t * 0.5f), e.floorBase,
                         e.naveEndZ + e.apseDepth * 0.5f};
            aw.length = e.apseDepth; aw.alongX = false;
            aw.id = "apse/" + std::string(sign > 0 ? "east" : "west") + "-side";
            ArchitecturalComponents::addWall(e.plan(), aw);
        }
        ArchitecturalComponents::FloorParams apseFloor;
        apseFloor.center = {0.0f, e.floorBase - 0.02f, e.naveEndZ + e.apseDepth * 0.5f};
        apseFloor.width = e.apseW - 2.0f * e.t;
        apseFloor.depth = e.apseDepth;
        apseFloor.thickness = 0.10f;
        apseFloor.role = p.floorRole;
        apseFloor.id = "floors/apse";
        apseFloor.group = "floors";
        apseFloor.tile = 0.32f;
        ArchitecturalComponents::addFloorSlab(e.plan(), apseFloor);
        ArchitecturalComponents::RoofParams ar;
        ar.center = {0.0f, e.floorBase + e.apseH, e.naveEndZ + e.apseDepth * 0.5f};
        ar.length = e.apseDepth;
        ar.span = e.apseW;
        ar.ridgeAlongX = false;
        ar.pitchDeg = e.pitch * 0.9f;
        ar.eaveOverhang = 0.40f;
        ar.form = ArchitecturalStyleProfile::RoofForm::Gable;
        ar.roofRole = p.roofRole;
        ar.trimRole = p.trimRole;
        ar.wallRole = p.wallRole;
        ar.terraceRole = p.floorRole;
        ar.gableVerge = false;
        ar.id = "apse-roof/main";
        ar.group = "apse-roof";
        ar.tile = 0.32f;
        (void)ArchitecturalComponents::addRoofAssembly(e.plan(), ar, nullptr);
        e.room("sanctuary", "Sanctuary / apse", ResidentialRoom::Function::Sanctuary,
               {-e.apseW * 0.5f + e.t, e.floorBase, e.naveEndZ + e.t},
               {e.apseW * 0.5f - e.t, e.floorBase + e.apseH, e.eastZ - e.t}, 0);
        if (p.ambulatory) {
            const float ambW = e.apseW + 3.6f;
            e.box(Op::Add, p.roofRole, {0.0f, e.floorBase + e.apseH * 0.62f, e.naveEndZ + e.apseDepth * 0.55f},
                  {ambW, 0.22f, e.apseDepth + 1.6f}, "ambulatory", "ambulatory/roof", 0.32f);
            const auto ambOrder = p.componentStyle.column ==
                                          ArchitecturalComponentStyle::ColumnOrder::None
                                      ? ArchitecturalComponentStyle::ColumnOrder::Romanesque
                                      : p.componentStyle.column;
            for (int s = 0; s < 2; ++s) {
                const float sign = s == 0 ? 1.0f : -1.0f;
                const std::string side = sign > 0 ? "east" : "west";
                const float x = sign * (ambW * 0.5f - 0.25f);
                ArchitecturalComponents::WallParams awp;
                awp.height = e.apseH * 0.56f;
                awp.thickness = 0.45f;
                awp.wallRole = p.wallRole;
                awp.group = "ambulatory";
                awp.center = {x, e.floorBase, e.naveEndZ + e.apseDepth * 0.55f};
                awp.length = e.apseDepth + 1.2f;
                awp.alongX = false;
                awp.id = "ambulatory/" + side + "/wall";
                awp.tile = 0.30f;
                ArchitecturalComponents::addWall(e.plan(), awp);
                for (int c = 0; c < 3; ++c) {
                    const float z = e.naveEndZ + e.apseDepth * (0.2f + 0.3f * static_cast<float>(c));
                    ArchitecturalComponents::addColumnRow(e.plan(), p.trimRole,
                        {sign * (e.apseW * 0.5f + 0.7f), e.floorBase, z},
                        {sign * (e.apseW * 0.5f + 0.7f), e.floorBase, z},
                        1, e.apseH * 0.72f, 0.36f, ambOrder, p.trimRole,
                        "ambulatory/" + side + "/column-" + twoDigits(c));
                }
            }
            ArchitecturalComponents::WallParams ambEast;
            ambEast.height = e.apseH * 0.56f;
            ambEast.thickness = 0.45f;
            ambEast.wallRole = p.wallRole;
            ambEast.group = "ambulatory";
            ambEast.center = {0.0f, e.floorBase, e.eastZ + 0.55f};
            ambEast.length = ambW;
            ambEast.alongX = true;
            ambEast.id = "ambulatory/east-wall";
            ambEast.tile = 0.30f;
            ArchitecturalComponents::addWall(e.plan(), ambEast);
        }
    } else if (p.planKind != PlanKind::MosqueHypostyle &&
               p.planKind != PlanKind::SynagogueHall) {
        // No apse: sanctuary space at east end of nave.
        e.room("sanctuary", "Sanctuary", ResidentialRoom::Function::Sanctuary,
               {-e.naveW * 0.25f, e.floorBase, e.naveEndZ - 3.0f},
               {e.naveW * 0.25f, e.floorBase + e.naveH, e.eastZ - e.t}, 0);
    }

    // ---- Nave / aisle / choir rooms ----
    const float choirStart = (e.choir && e.naveLen > e.bayLen * 1.5f)
                                 ? e.naveEndZ - e.bayLen : e.naveEndZ;
    const float naveStartZ = e.westZ + e.t;
    const float naveRoomEndZ = std::max(naveStartZ + 0.5f, choirStart - 0.15f);
    if (naveRoomEndZ > naveStartZ + 0.8f) {
        e.room("nave", "Nave", ResidentialRoom::Function::Nave,
               {-e.naveW * 0.5f + e.t, e.floorBase, naveStartZ},
               {e.naveW * 0.5f - e.t, e.wallTop, naveRoomEndZ}, 0);
    } else {
        e.room("nave", "Nave", ResidentialRoom::Function::Nave,
               {-e.naveW * 0.5f + e.t, e.floorBase, naveStartZ},
               {e.naveW * 0.5f - e.t, e.wallTop, e.naveEndZ}, 0);
    }
    if (choirStart < e.naveEndZ - 0.5f && choirStart > naveStartZ + 0.5f) {
        e.room("choir", "Choir", ResidentialRoom::Function::Choir,
               {-e.naveW * 0.5f + e.t, e.floorBase, choirStart},
               {e.naveW * 0.5f - e.t, e.wallTop, e.naveEndZ}, 0);
    }
    if (e.aisles > 0) {
        const float aisleTop = e.floorBase + e.naveH * 0.64f;
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            const float x0 = sign > 0.0f ? e.naveW * 0.5f + 0.1f : -e.totalW * 0.5f + e.t;
            const float x1 = sign > 0.0f ? e.totalW * 0.5f - e.t : -e.naveW * 0.5f - 0.1f;
            e.room(s == 0 ? "aisle-east" : "aisle-west", "Aisle",
                   ResidentialRoom::Function::Aisle,
                   {std::min(x0, x1), e.floorBase, naveStartZ},
                   {std::max(x0, x1), aisleTop, e.naveEndZ}, 0);
        }
    }

    // ---- Transept ----
    const float crossZ = e.naveEndZ - e.bayLen * 0.85f;
    float armEnd = 0.0f, transeptD = 0.0f;
    if (p.transept && e.aisles >= 0 && e.naveLen > 8.0f) {
        transeptD = e.bayLen * 1.5f;
        armEnd = e.totalW * 0.5f + 2.8f;
        const float trH = e.naveH * 0.95f;
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            const std::string side = sign > 0 ? "east" : "west";
            ArchitecturalComponents::WallParams tw;
            tw.height = trH;
            tw.thickness = e.t;
            tw.wallRole = p.wallRole;
            tw.baseRole = p.trimRole;
            tw.baseCourse = true; tw.baseHeight = 0.34f; tw.baseProjection = 0.02f;
            tw.group = "walls";
            tw.center = {sign * (armEnd - e.t * 0.5f), e.floorBase, crossZ};
            tw.length = transeptD;
            tw.alongX = false;
            tw.id = "transept/" + side + "/end-wall";
            tw.tile = 0.30f;
            ArchitecturalComponents::addWall(e.plan(), tw);
            ArchitecturalComponents::FloorParams tf;
            tf.center = {sign * (e.totalW * 0.5f + (armEnd - e.totalW * 0.5f) * 0.5f),
                         e.floorBase - 0.06f, crossZ};
            tf.width = armEnd - e.totalW * 0.5f;
            tf.depth = transeptD - 2.0f * e.t;
            tf.thickness = 0.12f;
            tf.role = p.floorRole;
            tf.id = "floors/transept-" + side;
            tf.group = "floors";
            tf.tile = 0.32f;
            ArchitecturalComponents::addFloorSlab(e.plan(), tf);
            e.room(s == 0 ? "transept-east" : "transept-west", "Transept arm",
                   ResidentialRoom::Function::Nave,
                   {std::min(sign * (e.totalW * 0.5f + 0.1f), sign * (armEnd - e.t)),
                    e.floorBase, crossZ - transeptD * 0.5f + e.t},
                   {std::max(sign * (e.totalW * 0.5f + 0.1f), sign * (armEnd - e.t)),
                    e.floorBase + trH, crossZ + transeptD * 0.5f - e.t}, 0);
        }
        ArchitecturalComponents::RoofParams trRoof;
        trRoof.center = {0.0f, e.floorBase + trH, crossZ};
        trRoof.length = 2.0f * armEnd;
        trRoof.span = transeptD;
        trRoof.ridgeAlongX = true;
        trRoof.pitchDeg = e.pitch;
        trRoof.eaveOverhang = 0.40f;
        trRoof.form = ArchitecturalStyleProfile::RoofForm::Gable;
        trRoof.roofRole = p.roofRole;
        trRoof.trimRole = p.trimRole;
        trRoof.wallRole = p.wallRole;
        trRoof.terraceRole = p.floorRole;
        trRoof.gableVerge = false;
        trRoof.id = "transept-roof/main";
        trRoof.group = "transept-roof";
        trRoof.tile = 0.32f;
        (void)ArchitecturalComponents::addRoofAssembly(e.plan(), trRoof, nullptr);
    }

    // ---- Main nave roof and dome ----
    {
        ArchitecturalComponents::RoofParams nr;
        nr.center = {0.0f, e.wallTop, 0.5f * (e.westZ + e.naveEndZ)};
        nr.length = e.naveLen;
        nr.span = e.naveW;
        nr.ridgeAlongX = false;
        nr.pitchDeg = e.pitch;
        nr.eaveOverhang = 0.40f;
        nr.form = ArchitecturalStyleProfile::RoofForm::Gable;
        nr.roofRole = p.roofRole;
        nr.trimRole = p.trimRole;
        nr.wallRole = p.wallRole;
        nr.terraceRole = p.floorRole;
        nr.gableVerge = true;
        nr.id = "roof/nave";
        nr.group = "roof";
        nr.tile = 0.32f;
        float naveRise = 0.0f;
        (void)ArchitecturalComponents::addRoofAssembly(e.plan(), nr, &naveRise);
        e.rise = naveRise;
    }
    if (p.dome) {
        const float diameter = std::min(e.naveW * 0.88f, 7.5f);
        ReligiousComponents::addDome(e.plan(), p, {0.0f, e.wallTop - 0.2f, crossZ},
                                     diameter, 2.6f, diameter * 0.34f, "dome/crossing");
    }
    if (p.vaultKind == VaultKind::Barrel || p.vaultKind == VaultKind::Groin ||
        p.vaultKind == VaultKind::Artesonado) {
        e.box(Op::Add, p.vaultRole, {0.0f, e.wallTop - 0.14f, 0.5f * (e.westZ + e.naveEndZ)},
              {e.naveW - 2.0f * e.t, 0.22f, e.naveLen - 0.4f}, "vault-ceiling", "vault-ceiling", 0.35f);
        if (p.vaultKind == VaultKind::Artesonado) {
            for (int i = 0; i <= 5; ++i) {
                const float z = e.westZ + e.t + (e.naveLen - 2.0f * e.t) * static_cast<float>(i) / 5.0f;
                e.box(Op::Add, Role::Timber, {0.0f, e.wallTop - 0.32f, z},
                      {e.naveW - 2.0f * e.t, 0.2f, 0.24f}, "artesonado", "ceiling-beam", 0.28f);
            }
        }
    }
    if (p.vaultKind == VaultKind::RibVault || p.vaultKind == VaultKind::StarVault) {
        ReligiousComponents::addVaultRibs(e.plan(), p, e.bayLen, e.bays, e.naveW,
                                          e.wallTop - 0.3f, e.westZ + e.t);
    }

    // ---- Buttresses / flying buttresses ----
    if (p.buttresses || p.flyingButtresses) {
        const float pierH = e.naveH * 0.78f;
        for (int i = 0; i <= e.bays; ++i) {
            const float z = e.westZ + e.t + e.bayLen * static_cast<float>(i);
            if (z > e.naveEndZ - 0.5f) break;
            for (int s = 0; s < 2; ++s) {
                const float sign = s == 0 ? 1.0f : -1.0f;
                const std::string side = sign > 0 ? "east" : "west";
                const std::string bay = twoDigits(i);
                if (p.flyingButtresses && e.aisles > 0) {
                    const float pierX = sign * (e.totalW * 0.5f + 1.0f);
                    ReligiousComponents::addFlyingButtress(e.plan(), p.wallRole,
                        {sign * (e.naveW * 0.5f + 0.4f), e.wallTop * 0.88f, z},
                        {pierX, e.floorBase, z}, pierH * 0.55f,
                        "flying-buttresses/" + side + "/bay-" + bay);
                    e.box(Op::Add, p.wallRole, {pierX, pierH * 0.5f, z},
                          {0.85f, pierH, 0.85f}, "buttresses",
                          "buttresses/" + side + "/bay-" + bay + "/pier", 0.3f);
                } else {
                    const float bx = sign * (e.totalW * 0.5f + 0.35f);
                    const float bh = (e.aisles > 0 ? e.naveH * 0.64f : e.naveH) * 0.86f;
                    ReligiousComponents::addButtress(e.plan(), p.wallRole,
                        {bx, e.floorBase + bh * 0.5f, z}, bh, 0.65f, 0.85f,
                        "buttresses/" + side + "/bay-" + bay);
                }
            }
        }
    }

    // ---- West portal, rose window, facade windows ----
    const float facadeZ = e.westZ + e.t * 0.5f;
    const float portalW = std::min(2.0f, e.naveW * 0.3f);
    const float portalH = std::min(3.0f, e.naveH * 0.42f);
    ReligiousComponents::addPortal(e.plan(), p, 0.0f, e.floorBase, facadeZ,
                                   portalW, portalH, e.t, true);
    if (p.roseWindow) {
        const float space = e.wallTop - (e.floorBase + portalH + 0.45f);
        if (space > 1.4f) {
            const float r = std::min({1.2f, e.naveW * 0.16f, space * 0.42f});
            const float ry = e.floorBase + portalH + 0.5f + r;
            if (ry + r < e.wallTop - 0.1f)
                ReligiousComponents::addRoseWindow(e.plan(), p, 0.0f, ry, facadeZ, r, e.t);
        }
    }
    if (p.planKind == PlanKind::Chapel && !p.roseWindow) {
        // Small round/oculus window above chapel portal.
        if (e.naveH > 4.5f)
            ReligiousComponents::addRoseWindow(e.plan(), p, 0.0f,
                e.floorBase + portalH + 0.65f, facadeZ, 0.42f, e.t);
    }

    // ---- Stained / church windows along nave and aisles ----
    const float aisleTop = e.floorBase + e.naveH * 0.64f;
    const float windowSill = 1.35f;
    const bool pointed = p.pointedArches;
    for (int i = 0; i < e.bays; ++i) {
        const float z = e.westZ + e.t + (static_cast<float>(i) + 0.5f) * e.bayLen;
        if (z > e.naveEndZ - 0.6f) break;
        for (int s = 0; s < 2; ++s) {
            const auto side = s == 0 ? ResidentialOpening::WallSide::East
                                     : ResidentialOpening::WallSide::West;
            if (e.aisles > 0) {
                // Lower aisle window.
                float wh = std::min(2.2f, std::max(1.0f, (aisleTop - e.floorBase) - windowSill - 0.8f));
                float ww = std::min(1.05f, e.bayLen * 0.28f);
                if (wh > 0.9f)
                    ReligiousComponents::addStainedWindow(e.plan(), p, side, z, i, windowSill,
                                                          ww, wh, e.totalW, e.L, e.t, pointed);
                // Clerestory window in nave wall above aisle roof.
                const float clerSill = (aisleTop - e.floorBase) + 0.55f;
                const float clerH = std::min(3.0f, e.naveH - clerSill - 0.9f);
                if (clerH > 1.0f && p.styleId != "portuguese-romanesque") {
                    ReligiousComponents::addStainedWindow(e.plan(), p, side, z, i + 100,
                        clerSill, std::min(0.95f, e.bayLen * 0.24f), clerH,
                        e.naveW + e.t, e.L, e.t, pointed);
                }
            } else {
                const float wh = std::min(e.naveH * 0.42f, 3.6f);
                const float ww = std::min(1.25f, e.bayLen * 0.3f);
                ReligiousComponents::addStainedWindow(e.plan(), p, side, z, i, windowSill + 0.5f,
                                                      ww, wh, e.totalW, e.L, e.t, pointed);
            }
        }
    }
    if (p.transept && armEnd > 0.0f) {
        const float trH = e.naveH * 0.95f;
        const float wh = std::min(trH * 0.42f, 4.0f);
        ReligiousComponents::addStainedWindow(e.plan(), p, ResidentialOpening::WallSide::East,
            crossZ, 200, windowSill + 0.4f, 1.1f, wh, 2.0f * armEnd, e.L, e.t, pointed);
        ReligiousComponents::addStainedWindow(e.plan(), p, ResidentialOpening::WallSide::West,
            crossZ, 201, windowSill + 0.4f, 1.1f, wh, 2.0f * armEnd, e.L, e.t, pointed);
    }

    // ---- Towers / bell gable / minaret ----
    const float towerH = clampf(dimRng.range(p.towerHeightMin, p.towerHeightMax),
                                p.towerHeightMin, std::max(p.towerHeightMax, p.towerHeightMin + 1.0f));
    const int reqTowers = std::max(0, p.defaultTowers);
    if (p.minaret) {
        const float mx = e.totalW * 0.5f + 1.5f, mz = e.westZ + 1.5f;
        ArchitecturalComponents::addCylinder(e.plan(), Op::Add, p.wallRole,
            {mx, towerH * 0.5f, mz}, 2.3f, towerH, "tower", "minaret-shaft", 0.35f);
        ArchitecturalComponents::addCylinder(e.plan(), Op::Add, p.trimRole,
            {mx, towerH * 0.72f, mz}, 3.2f, 0.45f, "tower", "minaret-balcony", 0.3f);
        ArchitecturalComponents::addCylinder(e.plan(), Op::Add, p.wallRole,
            {mx, towerH * 0.88f, mz}, 1.6f, towerH * 0.24f, "tower", "minaret-lantern", 0.3f);
        ArchitecturalComponents::addPyramid(e.plan(), Op::Add, p.roofRole,
            {mx, towerH, mz}, {1.8f, 2.6f, 1.8f}, "tower", "minaret-cap", 0.3f);
    }
    if (reqTowers >= 2 || p.towerKind == TowerKind::TwinTower) {
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            const float tx = sign * (e.totalW * 0.5f - 1.55f);
            ReligiousComponents::addTower(e.plan(), p, {tx, 0.0f, e.westZ + 1.55f},
                                          3.1f, 3.1f, towerH, true,
                                          sign > 0 ? "tower/east" : "tower/west");
        }
    } else if (reqTowers == 1 || p.towerKind == TowerKind::SingleTower) {
        const float tx = e.totalW * 0.5f + 1.55f;
        ReligiousComponents::addTower(e.plan(), p, {tx, 0.0f, e.westZ + 1.6f},
                                      3.0f, 3.0f, std::min(towerH, e.naveH * 2.8f + 6.0f), true,
                                      "tower/single");
    } else if (p.bellGable || p.towerKind == TowerKind::BellGable) {
        ReligiousComponents::addBellGable(e.plan(), p,
            {0.0f, e.wallTop - 0.25f, e.westZ + e.t * 0.5f},
            std::min(2.8f, e.totalW * 0.38f), 3.4f, e.t + 0.25f, "tower/bell-gable");
    }

    // ---- Interior elements ----
    if (p.vaultKind == VaultKind::PendentiveDome) {
        // Cross-in-square piers around crossing under dome.
        const float d = std::min(e.naveW * 0.44f, 3.2f);
        for (int ix = 0; ix < 2; ++ix) {
            for (int iz = 0; iz < 2; ++iz) {
                const float sx = ix == 0 ? 1.0f : -1.0f;
                const float sz = iz == 0 ? 1.0f : -1.0f;
                e.box(Op::Add, p.trimRole,
                      {sx * d, e.floorBase + e.naveH * 0.57f, crossZ + sz * d},
                      {0.8f, e.naveH * 1.14f, 0.8f}, "crossing-piers", "pier", 0.28f);
            }
        }
    }
    if (e.aisles > 0) {
        // Repeated arcade bays along the nave/aisle boundary through the
        // shared arcade component (style-specific arch and column order).
        const ArchKind archKind = p.componentStyle.arch != ArchKind::Flat
                                      ? p.componentStyle.arch
                                      : (p.horseshoeArches ? ArchKind::Horseshoe
                                                           : (p.pointedArches ? ArchKind::Pointed
                                                                              : ArchKind::Semicircular));
        const std::string archGroup =
            archKind == ArchKind::Horseshoe ? "horseshoe-arches"
            : archKind == ArchKind::Pointed ? "pointed-arches"
                                            : "arcade";
        const Order order = p.componentStyle.column == Order::None
                                ? Order::Romanesque
                                : p.componentStyle.column;
        const float ringThickness = 0.18f;
        const float entabHeight = 0.24f;
        const float colDiameter = 0.55f;
        const float available = e.wallTop - e.floorBase;
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            const std::string side = sign > 0 ? "east" : "west";
            const float startZ = e.westZ + e.t + 0.15f;
            const float endZ = std::min(e.naveEndZ - 0.45f,
                                        startZ + e.bayLen * static_cast<float>(e.bays));
            const int arcBays = std::clamp(
                static_cast<int>(std::floor((endZ - startZ) / e.bayLen + 1.0e-4f)),
                1, e.bays);
            if (endZ - startZ < 1.0f) continue;
            const float spacing = (endZ - startZ) / static_cast<float>(arcBays);
            const float clearSpan = std::max(0.35f * e.naveW, spacing - 0.5f);
            const float autoRise =
                archKind == ArchKind::Semicircular ? 0.5f * clearSpan
                : archKind == ArchKind::Horseshoe ? 0.39f * clearSpan
                : archKind == ArchKind::Segmental ? 0.22f * clearSpan
                                                  : 0.55f * clearSpan;
            const float rise = std::min(autoRise, std::max(0.3f, 0.38f * (available - 0.95f)));
            const float columnHeight =
                available - rise - ringThickness - entabHeight - 0.40f;
            if (columnHeight <= 0.6f) continue;
            ArchitecturalComponents::ArcadeParams ap;
            ap.start = {sign * (e.naveW * 0.5f), e.floorBase, startZ};
            ap.end = {sign * (e.naveW * 0.5f), e.floorBase, endZ};
            ap.bays = arcBays;
            ap.columnHeight = columnHeight;
            ap.columnDiameter = colDiameter;
            ap.depth = 0.50f;
            ap.archKind = archKind;
            ap.columnOrder = order;
            ap.columnRole = p.trimRole;
            ap.capitalRole = p.trimRole;
            ap.archRole = p.trimRole;
            ap.entablature = true;
            ap.entablatureHeight = entabHeight;
            ap.id = "arcade/" + side;
            ap.archGroup = archGroup;
            ap.tile = 0.26f;
            (void)ArchitecturalComponents::addArcade(e.plan(), ap);
        }
    } else if (p.horseshoeArches) {
        // Horseshoe-blind arcade along nave walls for hall-type Mudéjar churches.
        const float available = e.wallTop - e.floorBase;
        for (int i = 0; i < e.bays; ++i) {
            const float z = e.westZ + e.t + (static_cast<float>(i) + 0.5f) * e.bayLen;
            for (int s = 0; s < 2; ++s) {
                const float sign = s == 0 ? 1.0f : -1.0f;
                const float width = std::min(1.7f, e.bayLen * 0.42f);
                const float rise = 0.39f * width;
                const float height = std::min(available - 0.6f, width * 1.2f + 0.2f);
                if (height <= rise + 0.1f) continue;
                const float bottom = e.wallTop - 0.35f - height;
                ArchitecturalComponents::ArchParams ap;
                ap.center = {sign * (e.naveW * 0.5f - e.t * 0.40f), bottom, z};
                ap.width = width;
                ap.height = height;
                ap.depth = 0.42f;
                ap.alongX = false;
                ap.kind = ArchKind::Horseshoe;
                ap.trimRole = p.trimRole;
                ap.cutOpening = false;
                ap.ring = true;
                ap.ringThickness = 0.16f;
                ap.keystone = true;
                ap.imposts = true;
                ap.id = "horseshoe-arches/" + std::string(sign > 0 ? "east" : "west") +
                         "/bay-" + twoDigits(i);
                ap.group = "horseshoe-arches";
                ap.tile = 0.24f;
                (void)ArchitecturalComponents::addArch(e.plan(), ap);
            }
        }
    }

    const bool christian = cfg.tradition == ReligiousTradition::Catholic ||
                           cfg.tradition == ReligiousTradition::Protestant ||
                           cfg.tradition == ReligiousTradition::Orthodox;
    if (christian && p.planKind != PlanKind::OrthodoxCrossInSquare) {
        // Sanctuary altar.
        const float altarZ = e.apseDepth > 0.0f ? e.naveEndZ + e.apseDepth * 0.56f : e.eastZ - 1.8f;
        const float altarW = std::min(2.4f, e.apseW * 0.55f);
        ReligiousComponents::addAltar(e.plan(), p,
            {0.0f, e.floorBase, altarZ}, altarW, 0.9f, 0.3f);
        if (e.choir && e.naveEndZ - choirStart > 1.2f) {
            ReligiousComponents::addChoirStalls(e.plan(), p, 0.0f, e.floorBase,
                choirStart + 0.5f, e.naveW * 0.62f, 2);
        }
        if (p.sideChapels && e.aisles > 0) {
            const int chapels = std::max(1, e.bays / 2);
            for (int s = 0; s < 2; ++s) {
                const float sign = s == 0 ? 1.0f : -1.0f;
                for (int i = 0; i < chapels; ++i) {
                    const float z = e.westZ + e.t + e.bayLen * (0.8f + 1.35f * static_cast<float>(i));
                    if (z > e.naveEndZ - 1.0f) break;
                    const float cx = sign * (e.totalW * 0.5f - e.t - 0.8f);
                    e.box(Op::Add, p.trimRole, {cx, e.floorBase + 0.55f, z},
                          {1.3f, 1.0f, 0.7f}, "altar", "side-altar", 0.24f);
                    e.box(Op::Add, p.gildedRetable ? Role::Azulejo : p.trimRole,
                          {cx + sign * 0.35f, e.floorBase + 1.9f, z},
                          {0.18f, 2.6f, 1.5f}, "altar", "side-retable", 0.24f);
                }
            }
        }
        if (!p.gildedRetable && e.naveH > 6.0f) {
            // Simple wooden retable for non-gilded traditions.
        }
        if (cfg.typologyId != "cathedral" && cfg.typologyId != "monastery" &&
            cfg.typologyId != "abbey" && !p.monastic) {
            const float pewStart = e.westZ + e.t + 1.8f;
            const float pewEnd = std::max(pewStart + 1.2f, (e.choir ? choirStart : e.naveEndZ) - 0.9f);
            ReligiousComponents::addPews(e.plan(), p, 0.0f, e.floorBase,
                pewStart, pewEnd, e.naveW);
        } else if (p.styleId == "portuguese-romanesque" || p.styleId == "portuguese-gothic" ||
                   p.styleId == "gothic") {
            const float pewStart = e.westZ + e.t + 2.0f;
            const float pewEnd = std::max(pewStart + 1.2f, (e.choir ? choirStart : e.naveEndZ) - 1.0f);
            ReligiousComponents::addPews(e.plan(), p, 0.0f, e.floorBase,
                pewStart, pewEnd, e.naveW);
        }
        // Pulpit.
        if (e.naveLen > 8.0f && p.planKind != PlanKind::Chapel) {
            ReligiousComponents::addPulpit(e.plan(), p,
                {-e.naveW * 0.5f + 0.9f, e.floorBase, e.westZ + e.naveLen * 0.42f}, 2.3f);
        }
        // Baptismal font.
        ArchitecturalComponents::addCylinder(e.plan(), Op::Add, p.trimRole,
            {-e.naveW * 0.28f, e.floorBase + 0.55f, e.westZ + e.t + 1.15f}, 0.85f, 1.1f,
            "baptistery", "baptismal-font", 0.22f);
        // Crypt.
        if (cfg.crypt || p.crypt ||
            (p.styleId == "gothic" && cfg.typologyId == "cathedral")) {
            addCrypt(e, 0.0f, e.naveEndZ - e.bayLen * 0.7f,
                     std::min(e.naveW * 0.6f, 6.0f), e.bayLen * 1.2f);
        }
    }
    if (p.iconostasis) {
        // Orthodox iconostasis: screen across sanctuary entrance with central
        // royal doors and icon panels.
        const float iz = e.naveEndZ - 0.4f;
        const float screenH = std::min(4.2f, e.naveH * 0.5f);
        const float doorW = 1.6f;
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            const float segW = (e.naveW * 0.5f - doorW * 0.5f - e.t);
            e.box(Op::Add, Role::Timber,
                  {sign * (doorW * 0.5f + segW * 0.5f), e.floorBase + screenH * 0.5f, iz},
                  {segW, screenH, 0.24f}, "iconostasis", "iconostasis-screen", 0.24f);
            e.box(Op::Add, Role::Azulejo,
                  {sign * (doorW * 0.5f + segW * 0.5f), e.floorBase + screenH * 0.62f, iz - 0.15f},
                  {segW * 0.82f, screenH * 0.55f, 0.08f}, "iconostasis", "icon-panel", 0.2f);
        }
        e.box(Op::Add, p.trimRole, {0.0f, e.floorBase + screenH + 0.28f, iz},
              {e.naveW - 2.0f * e.t, 0.36f, 0.32f}, "iconostasis", "iconostasis-cornice", 0.24f);
        for (int i = 0; i < 4; ++i) {
            const float x = (static_cast<float>(i) - 1.5f) * e.naveW * 0.22f;
            e.box(Op::Add, p.trimRole, {x, e.floorBase + screenH + 0.75f, iz},
                  {0.8f, 0.68f, 0.08f}, "iconostasis", "icon-frame", 0.2f);
        }
    }
    if (p.planKind == PlanKind::MosqueHypostyle) {
        // Hypostyle prayer hall columns, horseshoe arcade bays, mihrab, minbar
        // and sahn forecourt through shared structural components.
        const int cols = std::max(3, e.bays);
        const float spacingZ = e.naveLen / static_cast<float>(cols);
        const Order order = p.componentStyle.column == Order::None
                                ? Order::Islamic
                                : p.componentStyle.column;
        const float colH = e.naveH * 0.78f;
        const float clearSpan = std::min(spacingZ - 0.42f,
                                         std::max(0.8f, e.naveH * 0.28f));
        const float archRise = 0.39f * clearSpan;
        for (int ix = 0; ix < 3; ++ix) {
            const float x = (static_cast<float>(ix) - 1.0f) * (e.naveW * 0.28f);
            for (int iz = 0; iz < cols; ++iz) {
                const float z = e.westZ + e.t +
                                (static_cast<float>(iz) + 0.5f) * spacingZ;
                ArchitecturalComponents::addColumnRow(e.plan(), p.trimRole,
                    {x, e.floorBase, z}, {x, e.floorBase, z}, 1, colH, 0.42f,
                    order, p.trimRole,
                    "mosque/column-" + twoDigits(ix) + "-" + twoDigits(iz));
                if (iz + 1 < cols) {
                    ArchitecturalComponents::ArchParams ap;
                    ap.center = {x, e.floorBase, z + 0.5f * spacingZ};
                    ap.width = clearSpan;
                    ap.height = colH + archRise;
                    ap.springHeight = colH;
                    ap.depth = 0.42f;
                    ap.alongX = false;
                    ap.kind = ArchKind::Horseshoe;
                    ap.trimRole = p.trimRole;
                    ap.cutOpening = false;
                    ap.ring = true;
                    ap.ringThickness = 0.16f;
                    ap.keystone = false;
                    ap.imposts = true;
                    ap.id = "mosque/arcade/row-" + twoDigits(ix) + "/bay-" + twoDigits(iz);
                    ap.group = "horseshoe-arches";
                    ap.tile = 0.24f;
                    (void)ArchitecturalComponents::addArch(e.plan(), ap);
                }
            }
        }
        // Mihrab niche in east wall + minbar.
        e.box(Op::Cut, Role::StoneWall, {0.0f, e.floorBase + 1.45f, e.eastZ - e.t * 0.5f},
              {1.8f, 2.7f, e.t + 0.4f}, "openings-cut", "mosque/mihrab/cut", 0.2f);
        e.box(Op::Add, p.trimRole, {0.0f, e.floorBase + 2.95f, e.eastZ - e.t * 0.5f},
              {2.2f, 0.42f, e.t + 0.2f}, "horseshoe-arches", "mosque/mihrab/arch", 0.22f);
        for (int i = 0; i < 4; ++i)
            e.box(Op::Add, p.trimRole, {1.6f, e.floorBase + 0.25f + i * 0.35f, e.eastZ - 2.0f - i * 0.35f},
                  {0.9f, 0.35f, 0.5f}, "minbar", "minbar/step-" + twoDigits(i), 0.24f);
        // Sahn courtyard to the west with shared floor/wall/fountain components.
        const float sahnD = std::max(6.0f, e.naveLen * 0.35f);
        const float sahnZ = e.westZ - sahnD * 0.5f - 0.2f;
        ArchitecturalComponents::FloorParams sf;
        sf.center = {0.0f, e.floorBase - 0.06f, sahnZ};
        sf.width = e.totalW; sf.depth = sahnD; sf.thickness = 0.12f;
        sf.role = p.floorRole; sf.id = "floors/sahn"; sf.group = "floors"; sf.tile = 0.34f;
        (void)ArchitecturalComponents::addFloorSlab(e.plan(), sf);
        ArchitecturalComponents::WallParams sw;
        sw.height = 3.6f; sw.thickness = 0.45f;
        sw.wallRole = p.wallRole;
        sw.baseRole = p.trimRole;
        sw.group = "sahn-walls"; sw.tile = 0.30f;
        sw.center = {0.0f, e.floorBase, sahnZ - sahnD * 0.5f};
        sw.length = e.totalW; sw.alongX = true; sw.id = "sahn/wall-west";
        (void)ArchitecturalComponents::addWall(e.plan(), sw);
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            sw.center = {sign * (e.totalW * 0.5f - 0.22f), e.floorBase, sahnZ};
            sw.length = sahnD; sw.alongX = false;
            sw.id = std::string("sahn/wall-") + (sign > 0 ? "east" : "west");
            (void)ArchitecturalComponents::addWall(e.plan(), sw);
        }
        e.room("sahn", "Courtyard (sahn)", ResidentialRoom::Function::Courtyard,
               {-e.totalW * 0.5f + 0.5f, e.floorBase, sahnZ - sahnD * 0.5f + 0.5f},
               {e.totalW * 0.5f - 0.5f, e.floorBase + 3.6f, e.westZ - 0.2f}, 0, true);
        ArchitecturalComponents::addFountainBasin(e.plan(), {0.0f, e.floorBase, sahnZ},
            std::min(1.4f, e.totalW * 0.16f), 0.55f, p.trimRole);
    }
    if (p.planKind == PlanKind::SynagogueHall) {
        // Bimah platform in centre, Torah ark on east wall, gallery and benches.
        const float bz = 0.0f;
        ArchitecturalComponents::FloorParams bf;
        bf.center = {0.0f, e.floorBase + 0.2f, bz};
        bf.width = 3.0f; bf.depth = 3.0f; bf.thickness = 0.4f;
        bf.role = p.trimRole; bf.id = "bimah/platform"; bf.group = "bimah"; bf.tile = 0.24f;
        (void)ArchitecturalComponents::addFloorSlab(e.plan(), bf);
        e.box(Op::Add, Role::Timber, {0.0f, e.floorBase + 1.0f, bz},
              {1.3f, 1.0f, 0.9f}, "bimah", "bimah/desk", 0.22f);
        for (int i = 0; i < 3; ++i)
            e.box(Op::Add, p.trimRole, {0.0f, e.floorBase + 0.12f + i * 0.16f, bz + 1.8f + i * 0.28f},
                  {1.4f, 0.16f, 0.32f}, "bimah", "bimah/step-" + twoDigits(i), 0.2f);
        e.box(Op::Add, p.trimRole, {0.0f, e.floorBase + 1.6f, e.eastZ - e.t - 0.35f},
              {2.4f, 2.8f, 0.45f}, "bimah", "bimah/ark", 0.22f);
        e.box(Op::Add, Role::Azulejo, {0.0f, e.floorBase + 1.65f, e.eastZ - e.t - 0.62f},
              {1.6f, 2.2f, 0.08f}, "bimah", "bimah/ark-curtain", 0.2f);
        ArchitecturalComponents::FloorParams gf;
        gf.center = {0.0f, e.floorBase + 3.25f, 0.5f * (e.westZ + e.eastZ)};
        gf.width = e.naveW - 2.0f * e.t;
        gf.depth = e.naveLen * 0.42f;
        gf.thickness = 0.2f;
        gf.role = Role::Timber;
        gf.id = "gallery/floor";
        gf.group = "gallery";
        gf.tile = 0.28f;
        (void)ArchitecturalComponents::addFloorSlab(e.plan(), gf);
        e.room("gallery", "Women's gallery", ResidentialRoom::Function::Gallery,
               {-e.naveW * 0.5f + e.t + 0.2f, e.floorBase + 3.35f, e.westZ + e.t + 0.2f},
               {e.naveW * 0.5f - e.t - 0.2f, e.floorBase + 5.2f, e.westZ + e.t + e.naveLen * 0.42f},
               1);
        ReligiousComponents::addPews(e.plan(), p, 0.0f, e.floorBase,
            e.westZ + e.t + 1.0f, e.westZ + e.t + e.naveLen * 0.4f, e.naveW);
    }

    // ---- Sacristy and monastery ----
    if (christian && p.planKind != PlanKind::Chapel && p.planKind != PlanKind::OrthodoxCrossInSquare) {
        const bool left = p.monastic;
        const float sx = left ? -(e.totalW * 0.5f + 1.65f) : (e.totalW * 0.5f + 1.65f);
        addSacristy(e, sx, e.eastZ - 2.3f, left);
    }
    if (p.monastic) addMonastery(e);

    // Per-primitive detail adjustments.
    for (auto& prim : b.plan.primitives) {
        if (cfg.detailLevel <= 0) { prim.tileSize = std::max(prim.tileSize, 0.45f); prim.simplifier = 0.12f; }
        else if (cfg.detailLevel >= 2) { prim.tileSize = std::min(prim.tileSize, 0.14f); prim.simplifier = 0.03f; }
    }
    if (!cfg.includeInterior) {
        b.plan.primitives.erase(std::remove_if(b.plan.primitives.begin(), b.plan.primitives.end(),
            [](const ArchitecturalPrimitive& pr) {
                return pr.group == "pews" || pr.group == "choir-stalls" ||
                       pr.group == "pulpit" || pr.group == "refectory" ||
                       pr.group == "chapter-house" || pr.group == "bimah" ||
                       pr.group == "altar" || pr.group == "iconostasis";
            }), b.plan.primitives.end());
    }
    b.validation = ReligiousArchitectureValidator::validate(&db, cfg, b.profile, b.plan, year);
    if (!b.validation.valid() && error) {
        *error = "Religious plan failed validation with " +
                 std::to_string(b.validation.errorCount()) + " error(s)";
    }
    return b;
}
