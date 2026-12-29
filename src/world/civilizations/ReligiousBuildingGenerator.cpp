#include "src/world/civilizations/ReligiousBuildingGenerator.hpp"

#include <algorithm>
#include <cmath>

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
float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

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
    e.box(Op::Add, Role::StoneWall, {x, -1.45f, z}, {w, 2.6f, d}, "foundation", "crypt-foundation", 0.45f);
    e.box(Op::Add, Role::StoneWall, {x, -1.1f, z + d * 0.5f - 0.2f}, {w, 2.2f, 0.4f},
          "crypt", "crypt-wall-south", 0.3f);
    e.box(Op::Add, Role::StoneWall, {x, -1.1f, z - d * 0.5f + 0.2f}, {w, 2.2f, 0.4f},
          "crypt", "crypt-wall-north", 0.3f);
    e.box(Op::Add, Role::StoneTrim, {x, -0.25f, z}, {w * 0.45f, 0.3f, 0.9f},
          "crypt", "crypt-altar", 0.25f);
    e.room("crypt", "Crypt", ResidentialRoom::Function::Crypt,
           {x - w * 0.5f + 0.45f, -2.3f, z - d * 0.5f + 0.45f},
           {x + w * 0.5f - 0.45f, -0.45f, z + d * 0.5f - 0.45f}, -1);
}

void addSacristy(RBuilder& e, float centerX, float centerZ, bool leftSide) {
    auto& p = e.profile();
    const float w = 3.2f, d = 4.0f, h = 3.3f;
    const float y0 = e.floorBase;
    e.box(Op::Add, p.wallRole, {centerX, 0.15f, centerZ}, {w, 0.3f, d}, "sacristy", "sacristy-floor", 0.32f);
    e.box(Op::Add, p.wallRole, {centerX, y0 + h * 0.5f, centerZ + d * 0.5f - 0.2f},
          {w, h, 0.4f}, "sacristy", "sacristy-wall-s", 0.3f);
    e.box(Op::Add, p.wallRole, {centerX, y0 + h * 0.5f, centerZ - d * 0.5f + 0.2f},
          {w, h, 0.4f}, "sacristy", "sacristy-wall-n", 0.3f);
    e.box(Op::Add, p.wallRole, {centerX - w * 0.5f + 0.2f, y0 + h * 0.5f, centerZ},
          {0.4f, h, d}, "sacristy", "sacristy-wall-w", 0.3f);
    e.box(Op::Add, p.wallRole, {centerX + w * 0.5f - 0.2f, y0 + h * 0.5f, centerZ},
          {0.4f, h, d}, "sacristy", "sacristy-wall-e", 0.3f);
    const float doorX = leftSide ? centerX + w * 0.5f : centerX - w * 0.5f;
    e.box(Op::Cut, Role::StoneWall, {doorX, y0 + 1.05f, centerZ},
          {0.6f, 2.05f, 1.0f}, "openings-cut", "sacristy-door-cut", 0.18f);
    e.box(Op::Add, Role::Timber, {doorX - (leftSide ? 0.05f : -0.05f), y0 + 1.0f, centerZ},
          {0.08f, 1.95f, 0.9f}, "doors", "sacristy-door", 0.18f);
    e.box(Op::Add, p.wallRole, {centerX, y0 + h + 0.1f, centerZ},
          {w + 0.3f, 0.2f, d + 0.3f}, "sacristy", "sacristy-roof", 0.3f);
    ArchitecturalComponents::addPrism(e.plan(), Op::Add, p.roofRole,
        {centerX, y0 + h + 0.2f + 0.55f, centerZ}, {w + 0.5f, 1.1f, d + 0.5f},
        "sacristy", "sacristy-gable", 0.3f);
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

    // ---- Foundations and floors ----
    e.box(Op::Add, p.wallRole == Role::ModernConcrete ? Role::ModernConcrete : Role::StoneTrim,
          {0.0f, -0.22f, 0.0f}, {e.totalW + 0.9f, 0.44f, e.L + 0.9f},
          "foundation", "church-foundation", 0.45f);
    e.box(Op::Add, Role::StoneTrim, {0.0f, e.floorBase * 0.5f, 0.0f},
          {e.totalW + 0.2f, e.floorBase, e.L + 0.2f}, "foundation", "plinth", 0.35f);
    e.box(Op::Add, p.floorRole, {0.0f, e.floorBase - 0.06f, 0.0f},
          {e.totalW - 2.0f * e.t, 0.12f, e.L - 2.0f * e.t}, "floors", "church-floor", 0.35f);

    // ---- Main walls: west facade, nave walls, aisle outer walls ----
    const float wallH = e.naveH;
    const float wallCY = e.floorBase + wallH * 0.5f;
    e.box(Op::Add, p.wallRole, {0.0f, wallCY, e.westZ + e.t * 0.5f},
          {e.totalW, wallH, e.t}, "walls", "west-facade", 0.3f);
    const float sideZ0 = e.westZ, sideZ1 = e.naveEndZ;
    const float sideLen = sideZ1 - sideZ0;
    const float sideMidZ = 0.5f * (sideZ0 + sideZ1);
    if (e.aisles > 0) {
        // Nave arcade walls/piers at x = +-naveW/2; outer aisle walls lower.
        const float aisleTop = e.floorBase + wallH * 0.64f;
        const float aisleWallH = aisleTop - e.floorBase;
        const float aisleCY = e.floorBase + aisleWallH * 0.5f;
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            e.box(Op::Add, p.wallRole, {sign * (e.totalW * 0.5f - e.t * 0.5f), aisleCY, sideMidZ},
                  {e.t, aisleWallH, sideLen}, "aisle-walls", "aisle-outer-wall", 0.3f);
            e.box(Op::Add, p.wallRole, {sign * (e.naveW * 0.5f), wallCY, sideMidZ},
                  {e.t * 0.75f, wallH, sideLen}, "walls", "nave-arcade-wall", 0.3f);
            // Aisle lean-to roof.
            const float midX = sign * (e.naveW * 0.5f + e.aisleW * 0.5f);
            const float roofY = 0.5f * (e.wallTop + aisleTop) + 0.25f;
            e.box(Op::Add, p.roofRole,
                  {midX, roofY, sideMidZ},
                  {e.aisleW + 0.6f, 0.22f, sideLen + 0.5f},
                  "aisle-roof", "aisle-leanto-roof", 0.32f,
                  {0.0f, 0.0f, -sign * 15.0f});
        }
    } else {
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            e.box(Op::Add, p.wallRole, {sign * (e.totalW * 0.5f - e.t * 0.5f), wallCY, sideMidZ},
                  {e.t, wallH, sideLen}, "walls", "nave-side-wall", 0.3f);
        }
    }
    // End wall between nave and apse (chancel arch wall) with opening cut.
    if (e.apseDepth > 0.0f) {
        const float apseWallZ = e.naveEndZ;
        // Side returns around chancel arch.
        const float archW = std::max(2.6f, e.apseW * 0.62f);
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            const float segW = (e.totalW * 0.5f - archW * 0.5f);
            e.box(Op::Add, p.wallRole,
                  {sign * (archW * 0.5f + segW * 0.5f), wallCY, apseWallZ + e.t * 0.5f},
                  {segW, wallH, e.t}, "walls", "chancel-arch-wall", 0.3f);
        }
        e.box(Op::Add, p.wallRole, {0.0f, e.floorBase + wallH - 0.6f, apseWallZ + e.t * 0.5f},
              {archW, 1.2f, e.t}, "walls", "chancel-arch-lintel", 0.3f);
    }

    // ---- Apse ----
    if (e.apseDepth > 0.0f) {
        const float apseCY = e.floorBase + e.apseH * 0.5f;
        const float backZ = e.eastZ - e.t * 0.5f;
        e.box(Op::Add, p.wallRole, {0.0f, apseCY, backZ},
              {e.apseW, e.apseH, e.t}, "apse", "apse-east-wall", 0.3f);
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            e.box(Op::Add, p.wallRole,
                  {sign * (e.apseW * 0.5f - e.t * 0.5f), apseCY, e.naveEndZ + e.apseDepth * 0.5f},
                  {e.t, e.apseH, e.apseDepth}, "apse", "apse-side-wall", 0.3f);
        }
        e.box(Op::Add, p.floorRole, {0.0f, e.floorBase - 0.02f, e.naveEndZ + e.apseDepth * 0.5f},
              {e.apseW - 2.0f * e.t, 0.1f, e.apseDepth}, "floors", "apse-floor", 0.32f);
        const float apseRise = 0.5f * (e.apseW + 0.6f) * std::tan(glm::radians(e.pitch * 0.9f));
        e.prism(Op::Add, p.roofRole,
                {0.0f, e.floorBase + e.apseH + apseRise * 0.5f, e.naveEndZ + e.apseDepth * 0.5f},
                {e.apseDepth + 0.8f, apseRise, e.apseW + 0.8f},
                "apse-roof", "apse-roof", {90.0f, 0.0f, 0.0f});
        e.room("sanctuary", "Sanctuary / apse", ResidentialRoom::Function::Sanctuary,
               {-e.apseW * 0.5f + e.t, e.floorBase, e.naveEndZ + e.t},
               {e.apseW * 0.5f - e.t, e.floorBase + e.apseH, e.eastZ - e.t}, 0);
        if (p.ambulatory) {
            const float ambW = e.apseW + 3.6f;
            e.box(Op::Add, p.roofRole, {0.0f, e.floorBase + e.apseH * 0.62f, e.naveEndZ + e.apseDepth * 0.55f},
                  {ambW, 0.22f, e.apseDepth + 1.6f}, "ambulatory", "ambulatory-roof", 0.32f);
            for (int s = 0; s < 2; ++s) {
                const float sign = s == 0 ? 1.0f : -1.0f;
                const float x = sign * (ambW * 0.5f - 0.25f);
                e.box(Op::Add, p.wallRole,
                      {x, e.floorBase + e.apseH * 0.28f, e.naveEndZ + e.apseDepth * 0.55f},
                      {0.45f, e.apseH * 0.56f, e.apseDepth + 1.2f}, "ambulatory", "ambulatory-wall", 0.3f);
                for (int c = 0; c < 3; ++c) {
                    const float z = e.naveEndZ + e.apseDepth * (0.2f + 0.3f * static_cast<float>(c));
                    ArchitecturalComponents::addColumnRow(e.plan(), p.trimRole,
                        {sign * (e.apseW * 0.5f + 0.7f), e.floorBase, z},
                        {sign * (e.apseW * 0.5f + 0.7f), e.floorBase, z},
                        1, e.apseH * 0.72f, 0.36f);
                }
            }
            e.box(Op::Add, p.wallRole, {0.0f, e.floorBase + e.apseH * 0.28f, e.eastZ + 0.55f},
                  {ambW, e.apseH * 0.56f, 0.45f}, "ambulatory", "ambulatory-east-wall", 0.3f);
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
        const float trCY = e.floorBase + trH * 0.5f;
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            e.box(Op::Add, p.wallRole,
                  {sign * (armEnd - e.t * 0.5f), trCY, crossZ},
                  {e.t, trH, transeptD}, "walls", "transept-end-wall", 0.3f);
            e.box(Op::Add, p.floorRole,
                  {sign * (e.totalW * 0.5f + (armEnd - e.totalW * 0.5f) * 0.5f), e.floorBase - 0.05f, crossZ},
                  {armEnd - e.totalW * 0.5f, 0.12f, transeptD - 2.0f * e.t}, "floors", "transept-floor", 0.32f);
            e.room(s == 0 ? "transept-east" : "transept-west", "Transept arm",
                   ResidentialRoom::Function::Nave,
                   {std::min(sign * (e.totalW * 0.5f + 0.1f), sign * (armEnd - e.t)),
                    e.floorBase, crossZ - transeptD * 0.5f + e.t},
                   {std::max(sign * (e.totalW * 0.5f + 0.1f), sign * (armEnd - e.t)),
                    e.floorBase + trH, crossZ + transeptD * 0.5f - e.t}, 0);
        }
        const float trRise = 0.5f * (transeptD + 0.8f) * std::tan(glm::radians(e.pitch));
        e.prism(Op::Add, p.roofRole,
                {0.0f, e.floorBase + trH + trRise * 0.5f, crossZ},
                {2.0f * armEnd + 0.8f, trRise, transeptD + 0.8f},
                "transept-roof", "transept-roof");
    }

    // ---- Main nave roof and dome ----
    e.prism(Op::Add, p.roofRole,
            {0.0f, e.wallTop + e.rise * 0.5f, 0.5f * (e.westZ + e.naveEndZ)},
            {e.naveLen + 0.8f, e.rise, e.naveW + 0.8f},
            "roof", "nave-roof", {90.0f, 0.0f, 0.0f});
    if (p.dome) {
        const float diameter = std::min(e.naveW * 0.88f, 7.5f);
        ReligiousComponents::addDome(e.plan(), p, {0.0f, e.wallTop - 0.2f, crossZ},
                                     diameter, 2.6f, diameter * 0.34f);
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
                if (p.flyingButtresses && e.aisles > 0) {
                    const float pierX = sign * (e.totalW * 0.5f + 1.0f);
                    ReligiousComponents::addFlyingButtress(e.plan(), p.wallRole,
                        {sign * (e.naveW * 0.5f + 0.4f), e.wallTop * 0.88f, z},
                        {pierX, e.floorBase, z}, pierH * 0.55f);
                    e.box(Op::Add, p.wallRole, {pierX, pierH * 0.5f, z},
                          {0.85f, pierH, 0.85f}, "buttresses", "buttress-pier", 0.3f);
                } else {
                    const float bx = sign * (e.totalW * 0.5f + 0.35f);
                    const float bh = (e.aisles > 0 ? e.naveH * 0.64f : e.naveH) * 0.86f;
                    ReligiousComponents::addButtress(e.plan(), p.wallRole,
                        {bx, e.floorBase + bh * 0.5f, z}, bh, 0.65f, 0.85f);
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
                        e.naveW, e.L, e.t, pointed);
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
            crossZ, 0, windowSill + 0.4f, 1.1f, wh, 2.0f * armEnd, e.L, e.t, pointed);
        ReligiousComponents::addStainedWindow(e.plan(), p, ResidentialOpening::WallSide::West,
            crossZ, 0, windowSill + 0.4f, 1.1f, wh, 2.0f * armEnd, e.L, e.t, pointed);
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
                                          3.1f, 3.1f, towerH, true);
        }
    } else if (reqTowers == 1 || p.towerKind == TowerKind::SingleTower) {
        const float tx = e.totalW * 0.5f + 1.55f;
        ReligiousComponents::addTower(e.plan(), p, {tx, 0.0f, e.westZ + 1.6f},
                                      3.0f, 3.0f, std::min(towerH, e.naveH * 2.8f + 6.0f), true);
    } else if (p.bellGable || p.towerKind == TowerKind::BellGable) {
        ReligiousComponents::addBellGable(e.plan(), p,
            {0.0f, e.wallTop - 0.25f, e.westZ + e.t * 0.5f},
            std::min(2.8f, e.totalW * 0.38f), 3.4f, e.t + 0.25f);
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
        // Arcade piers and arches along nave/aisle boundary.
        for (int i = 0; i <= e.bays; ++i) {
            const float z = e.westZ + e.t + e.bayLen * static_cast<float>(i);
            if (z > e.naveEndZ - 0.4f) break;
            for (int s = 0; s < 2; ++s) {
                const float sign = s == 0 ? 1.0f : -1.0f;
                e.box(Op::Add, p.trimRole,
                      {sign * (e.naveW * 0.5f), e.floorBase + (e.wallTop - e.floorBase) * 0.36f, z},
                      {0.55f, (e.wallTop - e.floorBase) * 0.72f, 0.55f},
                      "arcade", "arcade-pier", 0.26f);
                if (i < e.bays) {
                    const float zn = z + e.bayLen * 0.5f;
                    e.box(Op::Add, p.trimRole,
                          {sign * (e.naveW * 0.5f), e.wallTop - 1.25f, zn},
                          {0.5f, 0.5f, e.bayLen}, "arcade", "arcade-arch", 0.26f);
                    if (p.horseshoeArches)
                        e.box(Op::Add, p.trimRole,
                              {sign * (e.naveW * 0.5f), e.wallTop - 0.95f, zn},
                              {0.34f, 0.9f, e.bayLen * 0.82f}, "horseshoe-arches",
                              "horseshoe-arch", 0.22f, {0.0f, 0.0f, 0.0f});
                }
            }
        }
    } else if (p.horseshoeArches) {
        // Horseshoe arcade along nave walls for hall-type Mudéjar churches.
        for (int i = 0; i < e.bays; ++i) {
            const float z = e.westZ + e.t + (static_cast<float>(i) + 0.5f) * e.bayLen;
            for (int s = 0; s < 2; ++s) {
                const float sign = s == 0 ? 1.0f : -1.0f;
                e.box(Op::Add, p.trimRole,
                      {sign * (e.naveW * 0.5f - e.t * 0.4f), e.wallTop - 1.4f, z},
                      {0.5f, 0.9f, e.bayLen * 0.7f}, "horseshoe-arches", "horseshoe-arch", 0.24f);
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
        // Hypostyle prayer hall columns, mihrab, minbar, sahn forecourt.
        const int cols = std::max(3, e.bays);
        for (int ix = 0; ix < 3; ++ix) {
            for (int iz = 0; iz < cols; ++iz) {
                const float x = (static_cast<float>(ix) - 1.0f) * (e.naveW * 0.28f);
                const float z = e.westZ + e.t + (static_cast<float>(iz) + 0.5f) * (e.naveLen / static_cast<float>(cols));
                ArchitecturalComponents::addColumnRow(e.plan(), p.trimRole,
                    {x, e.floorBase, z}, {x, e.floorBase, z}, 1, e.naveH * 0.82f, 0.42f);
                e.box(Op::Add, p.trimRole,
                      {x, e.wallTop - 2.01f, z + (e.naveLen / static_cast<float>(cols)) * 0.25f},
                      {0.55f, 0.65f, (e.naveLen / static_cast<float>(cols)) * 0.55f},
                      "horseshoe-arches", "prayer-arch", 0.24f);
            }
        }
        // Mihrab niche in east wall + minbar.
        e.box(Op::Cut, Role::StoneWall, {0.0f, e.floorBase + 1.45f, e.eastZ - e.t * 0.5f},
              {1.8f, 2.7f, e.t + 0.4f}, "openings-cut", "mihrab-cut", 0.2f);
        e.box(Op::Add, p.trimRole, {0.0f, e.floorBase + 2.95f, e.eastZ - e.t * 0.5f},
              {2.2f, 0.42f, e.t + 0.2f}, "horseshoe-arches", "mihrab-arch", 0.22f);
        for (int i = 0; i < 4; ++i)
            e.box(Op::Add, p.trimRole, {1.6f, e.floorBase + 0.25f + i * 0.35f, e.eastZ - 2.0f - i * 0.35f},
                  {0.9f, 0.35f, 0.5f}, "minbar", "minbar-step", 0.24f);
        // Sawn courtyard (sahn) to the west with arcade walls and fountain.
        const float sahnD = std::max(6.0f, e.naveLen * 0.35f);
        const float sahnZ = e.westZ - sahnD * 0.5f - 0.2f;
        e.box(Op::Add, p.floorRole, {0.0f, e.floorBase - 0.06f, sahnZ},
              {e.totalW, 0.12f, sahnD}, "floors", "sahn-floor", 0.34f);
        e.box(Op::Add, p.wallRole, {0.0f, e.floorBase + 1.8f, sahnZ - sahnD * 0.5f},
              {e.totalW, 3.6f, 0.45f}, "sahn-walls", "sahn-wall-west", 0.3f);
        for (int s = 0; s < 2; ++s) {
            const float sign = s == 0 ? 1.0f : -1.0f;
            e.box(Op::Add, p.wallRole,
                  {sign * (e.totalW * 0.5f - 0.22f), e.floorBase + 1.8f, sahnZ},
                  {0.45f, 3.6f, sahnD}, "sahn-walls", "sahn-wall-side", 0.3f);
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
        e.box(Op::Add, p.trimRole, {0.0f, e.floorBase + 0.2f, bz},
              {3.0f, 0.4f, 3.0f}, "bimah", "bimah-platform", 0.24f);
        e.box(Op::Add, Role::Timber, {0.0f, e.floorBase + 1.0f, bz},
              {1.3f, 1.0f, 0.9f}, "bimah", "bimah-desk", 0.22f);
        for (int i = 0; i < 3; ++i)
            e.box(Op::Add, p.trimRole, {0.0f, e.floorBase + 0.12f + i * 0.16f, bz + 1.8f + i * 0.28f},
                  {1.4f, 0.16f, 0.32f}, "bimah", "bimah-step", 0.2f);
        e.box(Op::Add, p.trimRole, {0.0f, e.floorBase + 1.6f, e.eastZ - e.t - 0.35f},
              {2.4f, 2.8f, 0.45f}, "bimah", "torah-ark", 0.22f);
        e.box(Op::Add, Role::Azulejo, {0.0f, e.floorBase + 1.65f, e.eastZ - e.t - 0.62f},
              {1.6f, 2.2f, 0.08f}, "bimah", "ark-curtain", 0.2f);
        e.box(Op::Add, Role::Timber, {0.0f, e.floorBase + 3.25f, 0.5f * (e.westZ + e.eastZ)},
              {e.naveW - 2.0f * e.t, 0.2f, e.naveLen * 0.42f}, "gallery", "women-gallery-floor", 0.28f);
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
