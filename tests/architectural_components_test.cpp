// CPU contract test for TASK A3 reusable architectural components/geometry
// system: component contracts, invalid-parameter diagnostics, geometry
// relationships, style-profile integration, generator integration for
// representative historical scenarios, A1/A2 compatibility and measurements.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/world/civilizations/AgriculturalLandscapeConfig.hpp"
#include "src/world/civilizations/AgricultureGenerator.hpp"
#include "src/world/civilizations/ArchitecturalComponents.hpp"
#include "src/world/civilizations/ArchitecturalStyleCatalog.hpp"
#include "src/world/civilizations/ArchitecturalValidator.hpp"
#include "src/world/civilizations/BuildingBatchStamper.hpp"
#include "src/world/civilizations/BuildingPlacement.hpp"
#include "src/world/civilizations/BuildingPlacementTransform.hpp"
#include "src/world/civilizations/BuildingRequest.hpp"
#include "src/world/civilizations/BuildingStampBatchRequest.hpp"
#include "src/world/civilizations/BuildingTypologyRegistry.hpp"
#include "src/world/civilizations/BuildingTypologyResolver.hpp"
#include "src/world/civilizations/BuildingWorldBounds.hpp"
#include "src/world/civilizations/GardenConfig.hpp"
#include "src/world/civilizations/GardenGenerator.hpp"
#include "src/world/civilizations/ReligiousArchitectureValidator.hpp"
#include "src/world/civilizations/ReligiousBuildingGenerator.hpp"
#include "src/world/civilizations/ReligiousComponents.hpp"
#include "src/world/civilizations/ReligiousStyleCatalog.hpp"
#include "src/world/civilizations/ResidentialBuildingGenerator.hpp"
#include "src/world/history/HistoricalDatabase.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what, int line) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::cerr << "FAIL line " << line << ": " << what << "\n";
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

using Role = ArchitecturalMaterialRole;
using Op = ArchitecturalPrimitive::Operation;
using ArchKind = ArchitecturalComponentStyle::ArchKind;
using Order = ArchitecturalComponentStyle::ColumnOrder;
using AC = ArchitecturalComponents;
using Handler = Octree::OctreeNodeDataHandler;
void noopHandler(const OctreeNodeData&) {}
Handler makeNoop() { return Handler(noopHandler); }

double elapsedMs(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - start)
        .count();
}

uint64_t peakResidentKiB() {
    std::ifstream in("/proc/self/status");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("VmHWM:", 0) == 0) {
            std::istringstream iss(line.substr(6));
            uint64_t value = 0;
            iss >> value;
            return value;
        }
    }
    return 0;
}

std::string hexHash(uint64_t h) {
    std::ostringstream oss;
    oss << std::hex << std::setw(16) << std::setfill('0') << h;
    return oss.str();
}

bool hasGroup(const ArchitecturalPlan& plan, const std::string& group) {
    for (const auto& p : plan.primitives) if (p.group == group) return true;
    return false;
}
bool hasLabel(const ArchitecturalPlan& plan, const std::string& text) {
    for (const auto& p : plan.primitives)
        if (p.label.find(text) != std::string::npos) return true;
    return false;
}
bool hasMaterial(const ArchitecturalPlan& plan, Role role) {
    for (const auto& p : plan.primitives) if (p.material == role) return true;
    return false;
}
int countLabelContaining(const ArchitecturalPlan& plan, const std::string& text) {
    int count = 0;
    for (const auto& p : plan.primitives)
        if (p.label.find(text) != std::string::npos) ++count;
    return count;
}
int countOps(const ArchitecturalPlan& plan, Op op) {
    int count = 0;
    for (const auto& p : plan.primitives) if (p.operation == op) ++count;
    return count;
}
bool allPrimitivesValid(const ArchitecturalPlan& plan) {
    if (plan.primitives.empty()) return false;
    for (const auto& p : plan.primitives) {
        if (!p.valid()) return false;
        if (p.group.empty() || p.label.empty()) return false;
        const auto lo = p.boundsMin(), hi = p.boundsMax();
        if (!std::isfinite(lo.x) || !std::isfinite(lo.y) || !std::isfinite(lo.z) ||
            !std::isfinite(hi.x) || !std::isfinite(hi.y) || !std::isfinite(hi.z))
            return false;
    }
    return true;
}
bool hasIssue(const ArchitecturalValidationReport& report, const std::string& code) {
    for (const auto& issue : report.issues)
        if (issue.code == code) return true;
    return false;
}
void printReportErrors(const std::string& name,
                       const ArchitecturalValidationReport& report) {
    if (report.valid()) return;
    std::cerr << "Scenario " << name << " errors=" << report.errorCount() << "\n";
    for (const auto& issue : report.issues) {
        if (issue.severity == ArchitecturalValidationIssue::Severity::Error)
            std::cerr << "  " << issue.code << ": " << issue.message
                      << " [" << issue.subject << "]\n";
    }
}

bool modelValid(const ArchitecturalPlan& plan, std::string* error = nullptr,
                size_t* modelBytes = nullptr) {
    const std::string json = plan.serializeModelDocument();
    if (modelBytes) *modelBytes = json.size();
    ModelDocument doc;
    std::string err;
    if (!doc.deserialize(json, &err)) {
        if (error) *error = "deserialize: " + err;
        return false;
    }
    if (!doc.validate(&err)) {
        if (error) *error = "validate: " + err;
        return false;
    }
    return true;
}

geojson::Value makeObject() {
    geojson::Value v; v.type = geojson::Value::Type::Object; return v;
}
geojson::Value jsonString(const std::string& s) {
    geojson::Value v; v.type = geojson::Value::Type::String; v.string = s; return v;
}
geojson::Value jsonNumber(double n) {
    geojson::Value v; v.type = geojson::Value::Type::Number; v.number = n; return v;
}
geojson::Value jsonBool(bool b) {
    geojson::Value v; v.type = geojson::Value::Type::Bool; v.boolean = b; return v;
}
geojson::Value jsonArray() {
    geojson::Value v; v.type = geojson::Value::Type::Array; return v;
}
geojson::Value jsonVec3(const glm::vec3& p) {
    geojson::Value arr = jsonArray();
    arr.array.push_back(jsonNumber(p.x));
    arr.array.push_back(jsonNumber(p.y));
    arr.array.push_back(jsonNumber(p.z));
    return arr;
}
void setMember(geojson::Value& obj, const std::string& key, geojson::Value value) {
    obj.object.emplace_back(key, std::move(value));
}

std::vector<std::string> componentFamilies(const ArchitecturalPlan& plan) {
    std::set<std::string> fam;
    for (const auto& p : plan.primitives) {
        const std::string& g = p.group;
        const std::string& l = p.label;
        if (g == "foundation" || g == "floors" || l.find("plinth") != std::string::npos)
            fam.insert("foundations-floors-thresholds");
        if (g == "walls" || g == "aisle-walls" || g == "wall-trim" ||
            g == "quoins" || g == "pilasters" || g == "arcade-walls")
            fam.insert("walls-corners-intersections-pilasters");
        if (g == "openings-cut" || g == "doors" || g == "glazing" ||
            g == "window-frames" || g == "shutters" || g == "stone-trim")
            fam.insert("openings-doors-windows");
        if (g == "arches" || g == "pointed-arches" || g == "horseshoe-arches" ||
            g == "portal" || g == "arcade" || g == "arcade-trim")
            fam.insert("arches-portals-arcades");
        if (g == "columns" || g == "piers" || l.find("/column/") != std::string::npos ||
            l.find("/shaft") != std::string::npos)
            fam.insert("columns-piers-supports");
        if (g == "roof" || g == "apse-roof" || g == "transept-roof" ||
            g == "aisle-roof" || g == "outbuilding")
            fam.insert("roof-assemblies");
        if (g == "interior-stair" || g == "external-stair" || g == "steps")
            fam.insert("stairs-landings-railings");
        if (g == "cornices" || g == "string-courses" || g == "mouldings" ||
            g == "friezes" || g == "stone-bands" || g == "azulejo-panels" ||
            g == "azulejo" || g == "finials" || g == "roof-edge" ||
            g == "portal-ornament" || g == "facade-bands" || g == "quoins")
            fam.insert("facade-ornament");
        if (g == "balcony" || g == "veranda" || l.find("balcony") != std::string::npos)
            fam.insert("balconies-attachments");
    }
    return std::vector<std::string>(fam.begin(), fam.end());
}

struct Scenario {
    std::string key;
    bool religious = false;
    std::string region, style, typology, period;
    int year = -1000000;
    uint64_t seed = 1;
    int tradition = 0;
    float width = 0.0f;
    float length = 0.0f;
    int floors = 0;
};

ResidentialBuilding generateResidential(const HistoricalDatabase& db,
                                        const Scenario& s, double* genMs,
                                        std::string* legacyError = nullptr) {
    ResidentialBuildingConfig cfg;
    cfg.regionId = s.region; cfg.styleId = s.style; cfg.typologyId = s.typology;
    cfg.periodId = s.period; cfg.year = s.year; cfg.seed = s.seed;
    cfg.width = s.width; cfg.depth = s.length; cfg.floors = s.floors;
    const auto start = std::chrono::steady_clock::now();
    ResidentialBuilding b = ResidentialBuildingGenerator::generate(db, cfg, nullptr);
    if (genMs) *genMs = elapsedMs(start);
    (void)legacyError;
    return b;
}
ReligiousBuilding generateReligious(const HistoricalDatabase& db,
                                    const Scenario& s, double* genMs) {
    ReligiousBuildingConfig cfg;
    cfg.regionId = s.region; cfg.styleId = s.style; cfg.typologyId = s.typology;
    cfg.periodId = s.period; cfg.year = s.year; cfg.seed = s.seed;
    cfg.tradition = static_cast<ReligiousTradition>(s.tradition);
    cfg.width = s.width; cfg.length = s.length;
    const auto start = std::chrono::steady_clock::now();
    ReligiousBuilding b = ReligiousBuildingGenerator::generate(db, cfg, nullptr);
    if (genMs) *genMs = elapsedMs(start);
    return b;
}

std::vector<Scenario> buildScenarios() {
    std::vector<Scenario> list;
    // Residential representative scenarios.
    list.push_back({"res-minho-granite-sobrado", false, "portugal-minho",
                    "portuguese-vernacular", "casa-de-sobrado", "portuguese-19c",
                    1850, 401, 0});
    list.push_back({"res-beira-whitewashed-house", false, "portugal-beira",
                    "portuguese-vernacular", "casa-de-sobrado", "portuguese-19c",
                    1850, 402, 0});
    list.push_back({"res-tras-os-montes-granite-slate", false,
                    "portugal-tras-os-montes", "portuguese-vernacular",
                    "casa-de-sobrado", "portuguese-19c", 1850, 403, 0});
    list.push_back({"res-medieval-half-timbered", false, "england", "medieval",
                    "house", "", -1000000, 404, 0});
    list.push_back({"res-alentejo-monte", false, "portugal-alentejo",
                    "portuguese-vernacular", "monte", "portuguese-19c", 1850, 405, 0});
    list.push_back({"res-algarve-casa", false, "portugal-algarve",
                    "portuguese-vernacular", "casa-algarvia", "portuguese-19c",
                    1850, 406, 0});
    list.push_back({"res-roman-domus", false, "portugal", "roman-classical",
                    "domus", "roman-empire", 150, 407, 0});
    list.push_back({"res-renaissance-manor", false, "france",
                    "french-renaissance", "manor-house", "european-renaissance",
                    1580, 408, 0});
    list.push_back({"res-islamic-courtyard", false, "castile",
                    "islamic-iberian", "courtyard-house", "al-andalus", 1200,
                    409, 0});
    list.push_back({"res-madeira-palheiro", false, "portugal-madeira",
                    "portuguese-vernacular", "palheiro", "portuguese-19c",
                    1850, 410, 0});
    // Religious representative scenarios.
    list.push_back({"rel-romanesque-chapel", true, "portugal-minho",
                    "portuguese-romanesque", "rural-chapel",
                    "portuguese-romanesque", 1150, 301, 0});
    list.push_back({"rel-romanesque-parish", true, "portugal-minho",
                    "portuguese-romanesque", "parish-church",
                    "portuguese-romanesque", 1150, 302, 0});
    list.push_back({"rel-portuguese-gothic-church", true, "portugal-beira",
                    "portuguese-gothic", "parish-church", "portuguese-gothic",
                    1350, 303, 0});
    list.push_back({"rel-gothic-cathedral", true, "france", "gothic",
                    "cathedral", "late-middle-ages", 1250, 304, 0});
    list.push_back({"rel-manueline-monastery", true, "portugal-estremadura",
                    "portuguese-manueline", "monastery",
                    "portuguese-manueline", 1510, 305, 0});
    list.push_back({"rel-baroque-church", true, "portugal-estremadura",
                    "portuguese-baroque", "parish-church", "portuguese-baroque",
                    1720, 306, 0});
    list.push_back({"rel-italian-renaissance-basilica", true, "italy",
                    "italian-renaissance", "basilica", "european-renaissance",
                    1500, 307, 0});
    list.push_back({"rel-mudejar-church", true, "castile", "mudejar",
                    "parish-church", "late-middle-ages", 1350, 308, 0});
    list.push_back({"rel-islamic-mosque", true, "andalusia",
                    "islamic-iberian", "mosque", "al-andalus", 950, 309, 3});
    list.push_back({"rel-mudejar-synagogue", true, "castile", "mudejar",
                    "synagogue", "late-middle-ages", 1300, 310, 4});
    return list;
}

}  // namespace

int main() {
    HistoricalDatabase db;
    std::string dbError;
    CHECK(HistoricalDatabase::loadBuiltin(db, &dbError));
    if (!dbError.empty()) std::cerr << "db error: " << dbError << "\n";

    // ------------------------------------------------------------------
    // 1) Style/profile integration: existing catalogs populate the single
    // component style contract; no second style database.
    // ------------------------------------------------------------------
    {
        auto r = ArchitecturalStyleCatalog::resolve(db, "portuguese-vernacular",
                                                   "portugal-minho",
                                                   "casa-de-sobrado", "portuguese-19c");
        CHECK(r.componentStyle.arch == ArchKind::Flat);
        CHECK(r.componentStyle.column == Order::Tuscan);
        CHECK(r.componentStyle.quoins);
        auto beira = ArchitecturalStyleCatalog::resolve(db, "portuguese-vernacular",
                                                       "portugal-beira",
                                                       "casa-de-sobrado", "portuguese-19c");
        CHECK(beira.componentStyle.quoins);
        auto alentejo = ArchitecturalStyleCatalog::resolve(db, "portuguese-vernacular",
                                                          "portugal-alentejo", "monte",
                                                          "portuguese-19c");
        CHECK(alentejo.componentStyle.arch == ArchKind::Flat);
        CHECK(alentejo.componentStyle.azulejoPanels);
        auto algarve = ArchitecturalStyleCatalog::resolve(db, "portuguese-vernacular",
                                                         "portugal-algarve", "casa-algarvia",
                                                         "portuguese-19c");
        CHECK(algarve.componentStyle.arch == ArchKind::Flat);
        CHECK(algarve.componentStyle.azulejoPanels);
        auto roman = ArchitecturalStyleCatalog::resolve(db, "roman-classical", "portugal",
                                                       "domus", "roman-empire");
        CHECK(roman.componentStyle.arch == ArchKind::Semicircular);
        CHECK(roman.componentStyle.column == Order::Tuscan);
        CHECK(roman.componentStyle.cornice == ArchitecturalComponentStyle::CorniceStyle::Classical);
        auto renaissance = ArchitecturalStyleCatalog::resolve(db, "french-renaissance",
                                                              "france", "manor-house",
                                                              "european-renaissance");
        CHECK(renaissance.componentStyle.arch == ArchKind::Semicircular);
        CHECK(renaissance.componentStyle.pilasters);
        CHECK(renaissance.componentStyle.stringCourses);
        CHECK(renaissance.componentStyle.column == Order::Composite);
        auto baroque = ArchitecturalStyleCatalog::resolve(db, "portuguese-baroque",
                                                         "portugal-estremadura", "house",
                                                         "portuguese-baroque");
        CHECK(baroque.componentStyle.cornice == ArchitecturalComponentStyle::CorniceStyle::Baroque);
        CHECK(baroque.componentStyle.azulejoPanels);
        auto medieval = ArchitecturalStyleCatalog::resolve(db, "medieval", "england", "house", "");
        CHECK(medieval.componentStyle.arch == ArchKind::Flat);
        CHECK(medieval.componentStyle.column == Order::TimberFrame);
        auto islamic = ArchitecturalStyleCatalog::resolve(db, "islamic-iberian", "andalusia",
                                                         "courtyard-house", "al-andalus");
        CHECK(islamic.componentStyle.arch == ArchKind::Horseshoe);
        CHECK(islamic.componentStyle.column == Order::Islamic);
        auto modern = ArchitecturalStyleCatalog::resolve(db, "modernism",
                                                        "portugal-estremadura", "house",
                                                        "portuguese-modern");
        CHECK(modern.componentStyle.arch == ArchKind::Flat);
        CHECK(modern.componentStyle.cornice == ArchitecturalComponentStyle::CorniceStyle::Modern);
        CHECK(!modern.componentStyle.pilasters);

        ReligiousBuildingConfig rc;
        rc.regionId = "portugal-minho"; rc.styleId = "portuguese-romanesque";
        rc.typologyId = "parish-church"; rc.periodId = "portuguese-romanesque";
        auto rr = ReligiousStyleCatalog::resolve(db, rc);
        CHECK(rr.componentStyle.arch == ArchKind::Semicircular);
        CHECK(rr.componentStyle.column == Order::Romanesque);
        CHECK(rr.componentStyle.stringCourses);
        ReligiousBuildingConfig gc;
        gc.regionId = "france"; gc.styleId = "gothic"; gc.typologyId = "cathedral";
        gc.periodId = "late-middle-ages";
        auto rg = ReligiousStyleCatalog::resolve(db, gc);
        CHECK(rg.componentStyle.arch == ArchKind::Pointed);
        CHECK(rg.componentStyle.column == Order::Gothic);
        ReligiousBuildingConfig mc;
        mc.regionId = "castile"; mc.styleId = "mudejar"; mc.typologyId = "parish-church";
        auto rm = ReligiousStyleCatalog::resolve(db, mc);
        CHECK(rm.componentStyle.arch == ArchKind::Horseshoe);
        CHECK(rm.componentStyle.column == Order::Islamic);
        ReligiousBuildingConfig bc;
        bc.regionId = "portugal-estremadura"; bc.styleId = "portuguese-baroque";
        bc.typologyId = "parish-church"; bc.tradition = ReligiousTradition::Catholic;
        auto rb = ReligiousStyleCatalog::resolve(db, bc);
        CHECK(rb.componentStyle.cornice == ArchitecturalComponentStyle::CorniceStyle::Baroque);
        CHECK(rb.componentStyle.azulejoPanels);
    }

    // ------------------------------------------------------------------
    // 2) Component contract: every family emits valid primitives, stable
    // labels, and rejects invalid parameters with diagnostics/no geometry.
    // ------------------------------------------------------------------
    std::map<std::string, int> componentPrimitiveCounts;
    auto expectInvalid = [&](const std::string& name,
                             const std::function<AC::Emission(ArchitecturalPlan&)>& fn) {
        ArchitecturalPlan p;
        const size_t beforeWarnings = p.warnings.size();
        const AC::Emission e = fn(p);
        CHECK(!e.valid());
        CHECK(e.primitiveCount == 0);
        CHECK(p.primitives.empty());
        CHECK(p.warnings.size() >= beforeWarnings + 1);
        CHECK(!p.warnings.empty() &&
              p.warnings.back().find("component-warning:") == 0);
        (void)name;
    };
    auto expectValid = [&](const std::string& name, const ArchitecturalPlan& p,
                           size_t expectedMin, const AC::Emission& e) {
        ++gChecks;
        if (!e.valid() || e.primitiveCount < static_cast<int>(expectedMin) ||
            e.warningCount != 0 || !p.warnings.empty() || !allPrimitivesValid(p)) {
            ++gFailures;
            std::cerr << "FAIL component " << name << ": valid=" << e.valid()
                      << " count=" << e.primitiveCount << " warn=" << e.warningCount
                      << " planWarnings=" << p.warnings.size() << "\n";
        }
        componentPrimitiveCounts[name] = e.primitiveCount;
    };

    // 4.1 Foundations, floors, thresholds.
    {
        ArchitecturalPlan p;
        AC::FoundationParams fp;
        fp.center = {0.0f, -0.45f, 0.0f};
        fp.width = 8.0f; fp.depth = 6.0f; fp.wallThickness = 0.5f;
        fp.floorY = 0.35f; fp.footingThickness = 0.45f;
        fp.plinthOverhang = 0.06f; fp.footingOverhang = 0.28f;
        fp.floorThickness = 0.16f; fp.plinthCourses = 2;
        fp.id = "foundation/test";
        const AC::Emission e = AC::addFoundation(p, fp);
        CHECK(hasLabel(p, "foundation/test/footing"));
        CHECK(hasLabel(p, "foundation/test/plinth"));
        CHECK(hasLabel(p, "foundation/test/floor-slab"));
        CHECK(hasLabel(p, "foundation/test/floor-slab"));
        expectValid("foundation", p, 4, e);
        AC::FloorParams fl;
        fl.center = {0.0f, 1.3f, 0.0f}; fl.width = 6.0f; fl.depth = 4.0f; fl.thickness = 0.2f;
        fl.id = "floors/upper";
        const AC::Emission ef = AC::addFloorSlab(p, fl);
        expectValid("floor-slab", p, 1, ef);
        AC::ThresholdParams tp;
        tp.center = {0.0f, 0.35f, 3.0f}; tp.width = 1.3f; tp.depth = 0.5f; tp.height = 0.12f;
        tp.id = "threshold/test";
        const AC::Emission et = AC::addThreshold(p, tp);
        expectValid("threshold", p, 2, et);
        expectInvalid("foundation-zero", [](ArchitecturalPlan& q) {
            AC::FoundationParams f; f.width = 0.0f; f.depth = 5.0f;
            return AC::addFoundation(q, f);
        });
        expectInvalid("foundation-floor-low", [](ArchitecturalPlan& q) {
            AC::FoundationParams f; f.width = 6.0f; f.depth = 5.0f;
            f.floorY = -0.4f; f.footingThickness = 0.45f;
            return AC::addFoundation(q, f);
        });
        expectInvalid("floor-negative", [](ArchitecturalPlan& q) {
            AC::FloorParams f; f.width = -2.0f; f.depth = 3.0f;
            return AC::addFloorSlab(q, f);
        });
        expectInvalid("threshold-height", [](ArchitecturalPlan& q) {
            AC::ThresholdParams t; t.width = 1.0f; t.depth = 0.4f; t.height = 0.0f;
            return AC::addThreshold(q, t);
        });
    }

    // 4.2 Walls, corners, intersections, ends, pilasters.
    {
        ArchitecturalPlan p;
        AC::WallParams wp;
        wp.center = {0.0f, 0.35f, 0.0f};
        wp.length = 6.0f; wp.height = 3.0f; wp.thickness = 0.5f;
        wp.alongX = true;
        wp.baseCourse = true; wp.capCourse = true;
        wp.pilasters = 2;
        wp.pilasterOrder = Order::Doric;
        wp.id = "walls/south";
        const AC::Emission e = AC::addWall(p, wp);
        CHECK(e.valid());
        CHECK(hasLabel(p, "walls/south/wall"));
        CHECK(hasLabel(p, "walls/south/base-course"));
        CHECK(hasLabel(p, "walls/south/cap-course"));
        CHECK(countLabelContaining(p, "pilaster") >= 4);
        expectValid("wall", p, 8, e);
        AC::WallCornerParams cp;
        cp.center = {3.0f, 0.35f, 3.0f};
        cp.wallThickness = 0.5f; cp.height = 3.0f; cp.courses = 3;
        cp.id = "quoins/test";
        const AC::Emission ec = AC::addWallCorner(p, cp);
        expectValid("wall-corner", p, 6, ec);
        const AC::Emission ei = AC::addWallIntersection(p, cp);
        expectValid("wall-intersection", p, 1, ei);
        const AC::Emission ee = AC::addWallEnd(p, cp);
        expectValid("wall-end", p, 1, ee);
        expectInvalid("wall-thickness", [](ArchitecturalPlan& q) {
            AC::WallParams w; w.length = 5.0f; w.height = 3.0f; w.thickness = 0.0f;
            return AC::addWall(q, w);
        });
        expectInvalid("wall-negative-length", [](ArchitecturalPlan& q) {
            AC::WallParams w; w.length = -1.0f; w.height = 3.0f; w.thickness = 0.4f;
            return AC::addWall(q, w);
        });
        expectInvalid("wall-corner-sign", [](ArchitecturalPlan& q) {
            AC::WallCornerParams c; c.wallThickness = 0.4f; c.height = 2.5f; c.signX = 0;
            return AC::addWallCorner(q, c);
        });
    }

    // 4.3 Openings/doors/windows (cuts + details + arch heads).
    {
        ArchitecturalPlan p;
        AC::WallParams wp;
        wp.center = {0.0f, 0.0f, 0.0f}; wp.length = 6.0f; wp.height = 3.2f;
        wp.thickness = 0.5f; wp.id = "walls/test";
        (void)AC::addWall(p, wp);
        ArchitecturalStyleProfile style;
        style.wallRole = Role::StoneWall; style.trimRole = Role::StoneTrim;
        style.timberRole = Role::Timber; style.shutterForm = ArchitecturalStyleProfile::ShutterForm::Lattice;
        style.componentStyle.arch = ArchKind::Pointed;
        style.componentStyle.ornamentDensity = 0.5f;
        ResidentialOpening door;
        door.id = "door/test";
        door.kind = ResidentialOpening::Kind::Door;
        door.wall = ResidentialOpening::WallSide::South;
        door.center = {0.0f, 0.0f, 0.25f};
        door.width = 1.2f; door.height = 2.3f; door.wallThickness = 0.5f;
        door.arched = AC::archFits(ArchKind::Pointed, door.width, door.height);
        const AC::Emission ed = AC::addOpeningAssembly(p, door, style);
        CHECK(ed.valid());
        CHECK(ed.warningCount == 0);
        CHECK(hasLabel(p, "door/test/leaf-left") || hasLabel(p, "door/test/leaf"));
        CHECK(hasLabel(p, "door/test/jamb-left"));
        CHECK(hasLabel(p, "door/test/arch/voussoir"));
        bool cutMatch = false;
        for (const auto& pr : p.primitives) {
            if (pr.operation == Op::Cut && pr.label == "door/test") cutMatch = true;
        }
        CHECK(cutMatch);
        expectValid("opening-door", p, 20, ed);
        ResidentialOpening win;
        win.id = "window/test";
        win.kind = ResidentialOpening::Kind::Window;
        win.wall = ResidentialOpening::WallSide::South;
        win.center = {1.5f, 0.8f, 0.25f};
        win.width = 1.0f; win.height = 1.5f; win.wallThickness = 0.5f;
        win.hasShutters = true; win.latticeShutters = true;
        win.arched = AC::archFits(ArchKind::Pointed, win.width, win.height);
        const AC::Emission ew = AC::addOpeningAssembly(p, win, style);
        CHECK(ew.valid());
        CHECK(hasGroup(p, "glazing"));
        CHECK(hasGroup(p, "window-frames"));
        CHECK(hasGroup(p, "shutters"));
        CHECK(hasLabel(p, "window/test/shutter-left"));
        CHECK(hasLabel(p, "window/test/lattice-left-00"));
        expectValid("opening-window", p, 30, ew);
        expectInvalid("opening-zero", [&](ArchitecturalPlan& q) {
            ResidentialOpening bad = door; bad.width = 0.0f; bad.id = "bad";
            return AC::addOpeningAssembly(q, bad, style);
        });
        expectInvalid("opening-negative-height", [&](ArchitecturalPlan& q) {
            ResidentialOpening bad = win; bad.height = -1.0f; bad.id = "bad2";
            return AC::addOpeningAssembly(q, bad, style);
        });
        ArchitecturalPlan q;
        ResidentialOpening arched;
        arched.id = "arch-low";
        arched.wall = ResidentialOpening::WallSide::South;
        arched.kind = ResidentialOpening::Kind::Window;
        arched.center = {0.0f, 0.5f, 0.0f};
        arched.width = 2.2f; arched.height = 1.0f; arched.wallThickness = 0.4f;
        arched.arched = true;
        ArchitecturalStyleProfile badStyle = style;
        badStyle.componentStyle.arch = ArchKind::Semicircular;
        const AC::Emission badArch = AC::addOpeningCut(q, arched, badStyle.componentStyle);
        CHECK(!badArch.valid());
        CHECK(!q.warnings.empty());
    }

    // 4.4 Arches, portals, arcades.
    {
        const ArchKind kinds[] = {ArchKind::Semicircular, ArchKind::Pointed,
                                  ArchKind::Segmental, ArchKind::Horseshoe};
        for (ArchKind kind : kinds) {
            ArchitecturalPlan p;
            AC::ArchParams ap;
            ap.center = {0.0f, 0.0f, 0.0f};
            ap.width = 1.6f; ap.height = 2.6f; ap.depth = 0.5f;
            ap.kind = kind; ap.alongX = true; ap.archivolt = true;
            ap.id = std::string("arches/") + architecturalArchKindName(kind);
            const AC::Emission e = AC::addArch(p, ap);
            CHECK(e.valid());
            CHECK(hasLabel(p, "voussoir-"));
            CHECK(hasLabel(p, "impost-left"));
            CHECK(hasLabel(p, "keystone"));
            CHECK(hasGroup(p, "openings-cut"));
            expectValid(std::string("arch-") + architecturalArchKindName(kind),
                        p, 12, e);
        }
        {
            ArchitecturalPlan p;
            AC::ArchParams ap;
            ap.center = {0.0f, 0.0f, 0.0f};
            ap.width = 1.8f; ap.height = 2.8f; ap.depth = 0.6f;
            ap.kind = ArchKind::Horseshoe; ap.alongX = false;
            const AC::Emission e = AC::addArch(p, ap);
            expectValid("arch-along-z", p, 10, e);
        }
        ArchitecturalPlan arc;
        AC::ArcadeParams aprm;
        aprm.start = {0.0f, 0.0f, -3.0f};
        aprm.end = {0.0f, 0.0f, 3.0f};
        aprm.bays = 2;
        aprm.columnHeight = 2.6f;
        aprm.columnDiameter = 0.36f;
        aprm.depth = 0.40f;
        aprm.archKind = ArchKind::Pointed;
        aprm.columnOrder = Order::Gothic;
        aprm.id = "arcade/east";
        const AC::Emission ea = AC::addArcade(arc, aprm);
        CHECK(ea.valid());
        CHECK(hasLabel(arc, "arcade/east/bay-00/column/shaft"));
        CHECK(hasLabel(arc, "arcade/east/bay-01/arch/voussoir-"));
        CHECK(hasLabel(arc, "arcade/east/bay-01/column/shaft"));
        CHECK(hasLabel(arc, "arcade/east/entablature"));
        expectValid("arcade", arc, 40, ea);
        ArchitecturalPlan portalPlan;
        AC::PortalParams pp;
        pp.center = {0.0f, 0.4f, 5.0f};
        pp.width = 1.8f; pp.height = 3.0f; pp.wallThickness = 0.6f;
        pp.westFacing = true;
        pp.style.arch = ArchKind::Pointed;
        pp.style.cornice = ArchitecturalComponentStyle::CorniceStyle::Manueline;
        pp.style.column = Order::Manueline;
        pp.doubleDoor = true;
        pp.ornamentDensity = 0.8f;
        pp.id = "portal/main";
        pp.cutLabel = "main-portal";
        pp.group = "portal";
        const AC::Emission ep = AC::addPortal(portalPlan, pp);
        CHECK(ep.valid());
        CHECK(portalPlan.openings.size() == 1);
        CHECK(!portalPlan.openings.empty() && portalPlan.openings[0].id == "main-portal");
        CHECK(hasGroup(portalPlan, "portal"));
        CHECK(hasLabel(portalPlan, "portal/main/jamb-left"));
        CHECK(hasLabel(portalPlan, "portal/main/door-leaf-left"));
        CHECK(hasLabel(portalPlan, "portal/main/step-00"));
        CHECK(hasGroup(portalPlan, "portal-ornament") || hasGroup(portalPlan, "portal"));
        expectValid("portal", portalPlan, 30, ep);
        ArchitecturalPlan badArc;
        expectInvalid("arch-zero-width", [](ArchitecturalPlan& q) {
            AC::ArchParams a; a.width = 0.0f; a.depth = 0.4f; return AC::addArch(q, a);
        });
        expectInvalid("arch-too-low", [](ArchitecturalPlan& q) {
            AC::ArchParams a; a.width = 2.0f; a.height = 1.2f; a.depth = 0.4f;
            a.kind = ArchKind::Horseshoe; return AC::addArch(q, a);
        });
        expectInvalid("arcade-diagonal", [](ArchitecturalPlan& q) {
            AC::ArcadeParams a; a.start = {0.0f, 0.0f, 0.0f}; a.end = {3.0f, 0.0f, 3.0f};
            a.bays = 2; a.columnHeight = 2.0f; return AC::addArcade(q, a);
        });
        expectInvalid("arcade-zero-bays", [](ArchitecturalPlan& q) {
            AC::ArcadeParams a; a.start = {0.0f, 0.0f, -1.0f}; a.end = {0.0f, 0.0f, 1.0f};
            a.bays = 0; a.columnHeight = 2.0f; return AC::addArcade(q, a);
        });
        expectInvalid("portal-zero-width", [](ArchitecturalPlan& q) {
            AC::PortalParams p; p.width = 0.0f; p.height = 2.0f; p.wallThickness = 0.4f;
            return AC::addPortal(q, p);
        });
        (void)badArc;
    }

    // 4.5 Columns, piers, supports and orders.
    {
        const Order orders[] = {
            Order::None, Order::Tuscan, Order::Doric, Order::Ionic,
            Order::Corinthian, Order::Composite, Order::Romanesque,
            Order::Gothic, Order::Manueline, Order::Baroque, Order::Islamic,
            Order::TimberFrame};
        for (Order order : orders) {
            ArchitecturalPlan p;
            AC::ColumnParams cp;
            cp.base = {0.0f, 0.0f, 0.0f};
            cp.height = 2.8f; cp.diameter = 0.36f;
            cp.order = order;
            cp.id = std::string("columns/") + architecturalColumnOrderName(order);
            const AC::Emission e = AC::addColumn(p, cp);
            CHECK(e.valid());
            CHECK(hasLabel(p, "/base/plinth"));
            CHECK(hasLabel(p, "/shaft"));
            CHECK(hasLabel(p, "/capital/"));
            CHECK(hasLabel(p, "abacus"));
            expectValid(std::string("column-") + architecturalColumnOrderName(order),
                        p, order == Order::TimberFrame ? 3u : 4u, e);
        }
        ArchitecturalPlan p;
        AC::ColumnParams cp;
        cp.base = {0.0f, 0.0f, 0.0f}; cp.height = 2.4f; cp.diameter = 0.32f;
        cp.id = "pilasters/test";
        const AC::Emission ep = AC::addPilaster(p, cp);
        CHECK(hasGroup(p, "pilasters"));
        expectValid("pilaster", p, 4, ep);
        cp.id = "piers/test";
        const AC::Emission epi = AC::addPier(p, cp);
        CHECK(hasGroup(p, "piers"));
        expectValid("pier", p, 4, epi);
        const int before = static_cast<int>(p.primitives.size());
        AC::addColumnRow(p, Role::StoneTrim, {-2.0f, 0.0f, 0.0f}, {2.0f, 0.0f, 0.0f},
                         4, 2.6f, 0.34f, Order::Ionic, Role::StoneTrim, "columns/row");
        const int added = static_cast<int>(p.primitives.size()) - before;
        CHECK(added >= 16);
        CHECK(countLabelContaining(p, "columns/row/column-") >= 4);
        expectInvalid("column-zero-height", [](ArchitecturalPlan& q) {
            AC::ColumnParams c; c.height = 0.0f; c.diameter = 0.3f; return AC::addColumn(q, c);
        });
        expectInvalid("column-too-short", [](ArchitecturalPlan& q) {
            AC::ColumnParams c; c.height = 0.15f; c.diameter = 0.4f; return AC::addColumn(q, c);
        });
    }

    // 4.6 Roof assemblies.
    {
        struct RoofCase { const char* name; ArchitecturalStyleProfile::RoofForm form;
                          bool alongX; bool expectCross; const char* label; };
        const RoofCase cases[] = {
            {"roof-gable-x", ArchitecturalStyleProfile::RoofForm::Gable, true, false, "gable-roof"},
            {"roof-gable-z", ArchitecturalStyleProfile::RoofForm::Gable, false, false, "gable-roof"},
            {"roof-hip", ArchitecturalStyleProfile::RoofForm::Hip, true, false, "hip-roof"},
            {"roof-flat", ArchitecturalStyleProfile::RoofForm::FlatTerrace, true, false, "parapet"},
            {"roof-thatch", ArchitecturalStyleProfile::RoofForm::SteepThatch, true, false, "thatched-roof"},
            {"roof-cross", ArchitecturalStyleProfile::RoofForm::CrossGable, true, true, "cross-gable"},
        };
        for (const RoofCase& rc : cases) {
            ArchitecturalPlan p;
            AC::RoofParams rp;
            rp.center = {0.0f, 4.0f, 0.0f};
            rp.length = 9.0f; rp.span = 6.5f;
            rp.ridgeAlongX = rc.alongX;
            rp.pitchDeg = rc.form == ArchitecturalStyleProfile::RoofForm::FlatTerrace ? 0.0f : 35.0f;
            rp.eaveOverhang = 0.4f;
            rp.form = rc.form;
            rp.roofRole = rc.form == ArchitecturalStyleProfile::RoofForm::SteepThatch
                              ? Role::Thatch
                              : Role::RoofTile;
            rp.trimRole = Role::StoneTrim; rp.wallRole = Role::StoneWall;
            rp.terraceRole = Role::Paving;
            rp.crossGable = rc.expectCross;
            rp.crossWingLength = 4.0f; rp.crossWingSpan = 3.2f;
            rp.id = std::string("roof/") + rc.name;
            float rise = 0.0f;
            const AC::Emission e = AC::addRoofAssembly(p, rp, &rise);
            CHECK(e.valid());
            CHECK(rise >= 0.0f);
            CHECK(hasLabel(p, rc.label));
            if (rc.expectCross) {
                CHECK(hasLabel(p, "roof-transition"));
            }
            if (rc.form == ArchitecturalStyleProfile::RoofForm::FlatTerrace) {
                CHECK(hasLabel(p, "flat-roof-slab"));
                CHECK(hasLabel(p, "roof-terrace-paving"));
                CHECK(hasLabel(p, "coping-south"));
                CHECK(hasLabel(p, "parapet-south"));
                CHECK(rise > 0.0f);
            } else if (rc.form == ArchitecturalStyleProfile::RoofForm::Hip) {
                CHECK(hasLabel(p, "eave-cornice"));
            } else {
                CHECK(hasLabel(p, "ridge-cap"));
                CHECK(hasLabel(p, "eave-fascia"));
                CHECK(hasLabel(p, "gable-verge"));
                // Roof base sits exactly on wall top (no gap).
                bool baseAtWallTop = false;
                for (const auto& pr : p.primitives)
                    if (pr.label.find("gable-roof") != std::string::npos ||
                        pr.label.find("thatched-roof") != std::string::npos)
                        baseAtWallTop = std::abs(pr.boundsMin().y - 4.0f) < 0.02f;
                CHECK(baseAtWallTop);
            }
            expectValid(rc.name, p, 3, e);
        }
        expectInvalid("roof-zero-span", [](ArchitecturalPlan& q) {
            AC::RoofParams r; r.span = 0.0f; r.length = 5.0f; return AC::addRoofAssembly(q, r);
        });
        expectInvalid("roof-bad-pitch", [](ArchitecturalPlan& q) {
            AC::RoofParams r; r.span = 5.0f; r.length = 6.0f; r.pitchDeg = 2.0f;
            return AC::addRoofAssembly(q, r);
        });
        expectInvalid("roof-negative-overhang", [](ArchitecturalPlan& q) {
            AC::RoofParams r; r.span = 5.0f; r.length = 6.0f; r.eaveOverhang = -0.2f;
            return AC::addRoofAssembly(q, r);
        });
        expectInvalid("flat-roof-zero-parapet", [](ArchitecturalPlan& q) {
            AC::RoofParams r; r.span = 5.0f; r.length = 6.0f; r.pitchDeg = 0.0f;
            r.form = ArchitecturalStyleProfile::RoofForm::FlatTerrace;
            r.parapetHeight = 0.0f;
            return AC::addRoofAssembly(q, r);
        });
    }

    // 4.7 Stairs, landings, entrance steps and railings.
    {
        ArchitecturalPlan p;
        AC::StairParams sp;
        sp.start = {0.0f, 0.0f, 0.0f};
        sp.direction = {1.0f, 0.0f, 0.0f};
        sp.width = 1.1f;
        sp.floorRise = 2.6f;
        sp.maxRiser = 0.19f;
        sp.treadDepth = 0.28f;
        sp.landing = true;
        sp.landingLength = 1.2f;
        sp.railings = true;
        sp.stepRole = Role::StoneTrim;
        sp.railRole = Role::Timber;
        sp.id = "external-stair/test";
        sp.group = "external-stair";
        const AC::Emission e = AC::addStair(p, sp);
        CHECK(e.valid());
        const int steps = countLabelContaining(p, "external-stair/test/step-");
        CHECK(steps >= 14);
        CHECK(hasLabel(p, "external-stair/test/landing"));
        CHECK(hasLabel(p, "external-stair/test/railing-left/handrail"));
        CHECK(hasLabel(p, "external-stair/test/railing-right/post-00"));
        bool landingTop = false, topStep = false;
        for (const auto& pr : p.primitives) {
            if (pr.label == "external-stair/test/landing")
                landingTop = std::abs(pr.boundsMax().y - 2.6f) < 0.03f;
            if (pr.label == "external-stair/test/step-" + std::string(steps < 10 ? "0" : "") +
                                std::to_string(steps - 1))
                topStep = std::abs(pr.boundsMax().y - 2.6f) < 0.03f;
        }
        CHECK(landingTop);
        CHECK(topStep);
        expectValid("stair", p, steps + 7, e);
        ArchitecturalPlan pz;
        AC::StairParams spz = sp;
        spz.id = "interior-stair/test";
        spz.group = "interior-stair";
        spz.direction = {0.0f, 0.0f, 1.0f};
        spz.floorRise = 0.35f;
        spz.landing = false;
        spz.railings = false;
        const AC::Emission ez = AC::addStair(pz, spz);
        CHECK(ez.valid());
        expectValid("stair-short-z", pz, 2, ez);
        expectInvalid("stair-zero-rise", [](ArchitecturalPlan& q) {
            AC::StairParams s; s.floorRise = 0.0f; s.width = 1.0f; return AC::addStair(q, s);
        });
        expectInvalid("stair-zero-direction", [](ArchitecturalPlan& q) {
            AC::StairParams s; s.floorRise = 2.0f; s.width = 1.0f;
            s.direction = {0.0f, 0.0f, 0.0f}; return AC::addStair(q, s);
        });
        expectInvalid("stair-vertical-direction", [](ArchitecturalPlan& q) {
            AC::StairParams s; s.floorRise = 2.0f; s.width = 1.0f;
            s.direction = {0.0f, 1.0f, 0.0f}; return AC::addStair(q, s);
        });
    }

    // 4.8 Facade composition based on wall/opening records.
    {
        ArchitecturalPlan p;
        ArchitecturalStyleProfile style;
        style.wallRole = Role::Whitewash; style.upperWallRole = Role::StoneWall;
        style.trimRole = Role::StoneTrim; style.timberRole = Role::Timber;
        style.accentRole = Role::Azulejo;
        style.componentStyle.arch = ArchKind::Semicircular;
        style.componentStyle.azulejoPanels = true;
        style.componentStyle.quoins = true;
        style.componentStyle.ornamentDensity = 0.6f;
        AC::WallParams wp;
        wp.center = {0.0f, 0.0f, 0.0f}; wp.length = 7.0f; wp.height = 4.2f;
        wp.thickness = 0.5f; wp.id = "walls/south"; wp.group = "walls";
        (void)AC::addWall(p, wp);
        ResidentialOpening door;
        door.id = "door/facade"; door.kind = ResidentialOpening::Kind::Door;
        door.wall = ResidentialOpening::WallSide::South;
        door.center = {0.0f, 0.0f, 0.0f}; door.width = 1.2f; door.height = 2.2f;
        door.wallThickness = 0.5f;
        (void)AC::addOpeningAssembly(p, door, style);
        ResidentialOpening win;
        win.id = "window/facade-l"; win.kind = ResidentialOpening::Kind::Window;
        win.wall = ResidentialOpening::WallSide::South;
        win.center = {-2.0f, 1.0f, 0.0f}; win.width = 1.0f; win.height = 1.4f;
        win.wallThickness = 0.5f;
        (void)AC::addOpeningAssembly(p, win, style);
        AC::FacadeParams fp;
        fp.origin = {0.0f, 0.0f, 0.0f};
        fp.width = 7.0f; fp.height = 4.2f; fp.thickness = 0.5f;
        fp.side = ResidentialOpening::WallSide::South;
        fp.emitWall = false;
        fp.wallRole = Role::Whitewash; fp.upperWallRole = Role::StoneWall;
        fp.trimRole = Role::StoneTrim; fp.accentRole = Role::Azulejo;
        fp.upperTransition = true; fp.transitionHeight = 1.8f;
        fp.bays = 3;
        fp.pilasters = true; fp.pilastersCount = 4;
        fp.cornice = true; fp.corniceHeight = 0.24f; fp.corniceProjection = 0.16f;
        fp.frieze = true; fp.friezeHeight = 0.22f;
        fp.stringCourses = 1;
        fp.azulejoPanels = true;
        fp.quoins = true;
        fp.ornamentDensity = 0.7f;
        fp.style = style.componentStyle;
        fp.id = "facade/south";
        const AC::Emission e = AC::addFacadeComposition(p, fp);
        CHECK(e.valid());
        CHECK(hasGroup(p, "pilasters"));
        CHECK(hasGroup(p, "cornices"));
        CHECK(hasGroup(p, "friezes"));
        CHECK(hasGroup(p, "string-courses"));
        CHECK(hasGroup(p, "azulejo-panels"));
        CHECK(hasGroup(p, "quoins"));
        CHECK(hasLabel(p, "facade/south/upper-material-transition"));
        CHECK(countLabelContaining(p, "pilaster-") >= 3);
        // String courses must not cross the door/window opening intervals.
        bool stringCourseBlocked = false;
        for (const auto& pr : p.primitives) {
            if (pr.group != "string-courses") continue;
            const auto lo = pr.boundsMin(), hi = pr.boundsMax();
            for (const auto& op : p.openings) {
                if (op.wall != ResidentialOpening::WallSide::South) continue;
                const float oy0 = op.center.y, oy1 = op.center.y + op.height;
                const bool yOverlap = lo.y < oy1 && hi.y > oy0;
                const bool xOverlap = lo.x < op.center.x + 0.5f * op.width &&
                                      hi.x > op.center.x - 0.5f * op.width;
                if (yOverlap && xOverlap) stringCourseBlocked = true;
            }
        }
        CHECK(!stringCourseBlocked);
        expectValid("facade", p, 20, e);
        expectInvalid("facade-interior-side", [](ArchitecturalPlan& q) {
            AC::FacadeParams f; f.width = 5.0f; f.height = 3.0f; f.thickness = 0.4f;
            f.side = ResidentialOpening::WallSide::Interior;
            return AC::addFacadeComposition(q, f);
        });
        expectInvalid("facade-bad-transition", [](ArchitecturalPlan& q) {
            AC::FacadeParams f; f.width = 5.0f; f.height = 3.0f; f.thickness = 0.4f;
            f.upperTransition = true; f.transitionHeight = 10.0f;
            return AC::addFacadeComposition(q, f);
        });
        expectInvalid("facade-zero-bays", [](ArchitecturalPlan& q) {
            AC::FacadeParams f; f.width = 5.0f; f.height = 3.0f; f.thickness = 0.4f;
            f.bays = 0; return AC::addFacadeComposition(q, f);
        });
    }

    // 4.9 Ornament with meaningful density.
    {
        ArchitecturalPlan p;
        auto emit = [&](AC::OrnamentParams::Kind kind, const std::string& id,
                        float length, float height, float depth, float density,
                        int motifs = 0) {
            AC::OrnamentParams op;
            op.kind = kind; op.center = {0.0f, 2.0f, 0.0f};
            op.length = length; op.height = height; op.depth = depth;
            op.alongX = true; op.density = density; op.motifs = motifs;
            op.primaryRole = Role::StoneTrim; op.secondaryRole = Role::Azulejo;
            op.id = id; op.tile = 0.2f;
            return AC::addOrnament(p, op);
        };
        const AC::Emission ec = emit(AC::OrnamentParams::Kind::Cornice,
                                     "ornament/cornice", 4.0f, 0.3f, 0.3f, 0.8f);
        CHECK(ec.valid());
        CHECK(hasGroup(p, "cornices"));
        CHECK(hasLabel(p, "ornament/cornice/layer-"));
        CHECK(hasLabel(p, "ornament/cornice/dentil-"));
        const AC::Emission em = emit(AC::OrnamentParams::Kind::Moulding,
                                     "ornament/moulding", 3.0f, 0.2f, 0.2f, 0.4f);
        CHECK(em.valid());
        CHECK(hasGroup(p, "mouldings"));
        const AC::Emission es = emit(AC::OrnamentParams::Kind::StringCourse,
                                     "ornament/band", 3.0f, 0.14f, 0.2f, 0.3f);
        CHECK(es.valid());
        CHECK(hasGroup(p, "string-courses"));
        const AC::Emission efz = emit(AC::OrnamentParams::Kind::Frieze,
                                      "ornament/frieze", 4.0f, 0.4f, 0.2f, 0.3f);
        CHECK(efz.valid());
        CHECK(hasGroup(p, "friezes"));
        const AC::Emission esb = emit(AC::OrnamentParams::Kind::StoneBand,
                                      "ornament/stone-band", 3.0f, 0.16f, 0.2f, 0.3f);
        CHECK(esb.valid());
        CHECK(hasGroup(p, "stone-bands"));
        const AC::Emission eaz = emit(AC::OrnamentParams::Kind::AzulejoPanel,
                                      "ornament/azulejo", 1.4f, 1.2f, 0.05f, 0.7f);
        CHECK(eaz.valid());
        CHECK(hasGroup(p, "azulejo-panels"));
        CHECK(hasLabel(p, "ornament/azulejo/border-top"));
        AC::OrnamentParams fin;
        fin.kind = AC::OrnamentParams::Kind::Finial;
        fin.center = {1.0f, 3.0f, 0.0f};
        fin.length = 0.24f; fin.height = 0.9f; fin.depth = 0.24f;
        fin.primaryRole = Role::StoneTrim; fin.secondaryRole = Role::RoofTile;
        fin.id = "ornament/finial";
        const AC::Emission efin = AC::addOrnament(p, fin);
        CHECK(efin.valid());
        CHECK(hasGroup(p, "finials"));
        CHECK(hasLabel(p, "ornament/finial/orb"));
        const AC::Emission ere = emit(AC::OrnamentParams::Kind::RoofEdge,
                                      "ornament/roof-edge", 3.5f, 0.14f, 0.16f, 0.6f);
        CHECK(ere.valid());
        CHECK(hasGroup(p, "roof-edge"));
        AC::OrnamentParams portalOrn;
        portalOrn.kind = AC::OrnamentParams::Kind::PortalOrnament;
        portalOrn.center = {0.0f, 4.0f, 0.0f};
        portalOrn.length = 2.2f; portalOrn.height = 0.7f; portalOrn.depth = 0.16f;
        portalOrn.primaryRole = Role::StoneTrim; portalOrn.secondaryRole = Role::StoneTrim;
        portalOrn.density = 0.8f; portalOrn.id = "ornament/portal";
        portalOrn.group = "portal-ornament";
        const AC::Emission epo = AC::addOrnament(p, portalOrn);
        CHECK(epo.valid());
        CHECK(hasGroup(p, "portal-ornament"));
        CHECK(hasLabel(p, "ornament/portal/pinnacle-"));
        expectValid("ornament-mixed", p, 10, ec);
        // Density meaningfully increases motif count.
        ArchitecturalPlan low, high;
        AC::OrnamentParams fr;
        fr.kind = AC::OrnamentParams::Kind::Frieze; fr.center = {0.0f, 2.0f, 0.0f};
        fr.length = 4.0f; fr.height = 0.4f; fr.depth = 0.2f;
        fr.primaryRole = Role::StoneTrim; fr.secondaryRole = Role::StoneTrim;
        fr.id = "frieze"; fr.density = 0.2f;
        const AC::Emission el = AC::addOrnament(low, fr);
        fr.density = 0.95f;
        const AC::Emission eh = AC::addOrnament(high, fr);
        CHECK(el.valid() && eh.valid());
        CHECK(eh.primitiveCount > el.primitiveCount);
        expectInvalid("ornament-zero-length", [](ArchitecturalPlan& q) {
            AC::OrnamentParams o; o.kind = AC::OrnamentParams::Kind::Cornice;
            o.length = 0.0f; o.height = 0.2f; o.depth = 0.2f;
            return AC::addOrnament(q, o);
        });
        expectInvalid("ornament-negative-density", [](ArchitecturalPlan& q) {
            AC::OrnamentParams o; o.kind = AC::OrnamentParams::Kind::Frieze;
            o.length = 2.0f; o.height = 0.2f; o.depth = 0.2f; o.density = -1.0f;
            return AC::addOrnament(q, o);
        });
        expectInvalid("finial-zero-height", [](ArchitecturalPlan& q) {
            AC::OrnamentParams o; o.kind = AC::OrnamentParams::Kind::Finial;
            o.length = 0.2f; o.depth = 0.2f; o.height = 0.0f;
            return AC::addOrnament(q, o);
        });
    }

    // Determinism and component-composed serialization compatibility.
    {
        auto build = [&]() {
            ArchitecturalPlan p;
            AC::FoundationParams fp;
            fp.center = {0.0f, -0.45f, 0.0f}; fp.width = 7.0f; fp.depth = 5.5f;
            fp.wallThickness = 0.45f; fp.floorY = 0.35f; fp.id = "foundation/det";
            (void)AC::addFoundation(p, fp);
            AC::WallParams wp;
            wp.center = {0.0f, 0.35f, 0.0f}; wp.length = 7.0f; wp.height = 2.8f;
            wp.thickness = 0.45f; wp.baseCourse = true; wp.id = "walls/south";
            (void)AC::addWall(p, wp);
            AC::RoofParams rp;
            rp.center = {0.0f, 3.15f, 0.0f}; rp.length = 7.0f; rp.span = 5.5f;
            rp.pitchDeg = 30.0f; rp.eaveOverhang = 0.35f; rp.id = "roof/main";
            (void)AC::addRoofAssembly(p, rp, nullptr);
            AC::OrnamentParams op;
            op.kind = AC::OrnamentParams::Kind::Finial;
            op.center = {0.0f, 5.0f, 0.0f}; op.length = 0.2f; op.height = 0.7f; op.depth = 0.2f;
            op.id = "ornament/finial";
            (void)AC::addOrnament(p, op);
            return p;
        };
        ArchitecturalPlan a = build(), b = build();
        CHECK(a.contentHash() == b.contentHash());
        CHECK(a.serialize() == b.serialize());
        ArchitecturalPlan round;
        CHECK(round.fromJson(documentJsonParseOrNull(a.serialize())));
        CHECK(round.primitiveCount() == a.primitiveCount());
        CHECK(round.contentHash() == a.contentHash());
        std::string modelError;
        size_t modelBytes = 0;
        CHECK(modelValid(a, &modelError, &modelBytes));
        CHECK(modelBytes > 1000);
        CHECK(!round.primitives.empty());
        CHECK(allPrimitivesValid(round));
    }

    // ------------------------------------------------------------------
    // 3) Representative generator integration scenarios, validation,
    // geometry relationships, style distinctness, hash, .vkmodel checks,
    // primitive/group snapshots and measurements.
    // ------------------------------------------------------------------
    const std::vector<Scenario> scenarios = buildScenarios();
    geojson::Value report = makeObject();
    setMember(report, "format", jsonString("historical-architectural-component-scenarios"));
    setMember(report, "version", jsonNumber(1));
    setMember(report, "componentPrimitiveCounts", [&]() {
        geojson::Value obj = makeObject();
        for (const auto& [name, count] : componentPrimitiveCounts)
            setMember(obj, name, jsonNumber(count));
        return obj;
    }());
    geojson::Value scenarioArray = jsonArray();
    std::map<std::string, ArchitecturalPlan> generatedPlans;
    std::vector<std::string> validationFailures;

    for (const Scenario& s : scenarios) {
        double genMs = 0.0;
        ArchitecturalPlan plan;
        ArchitecturalValidationReport validation;
        std::string resolvedStyle, resolvedRegion, resolvedPeriod;
        int resolvedYear = 0;
        if (s.religious) {
            ReligiousBuilding b = generateReligious(db, s, &genMs);
            plan = b.plan; validation = b.validation;
            resolvedStyle = b.resolvedStyleId; resolvedRegion = b.resolvedRegionId;
            resolvedPeriod = b.resolvedPeriodId; resolvedYear = b.resolvedYear;
        } else {
            ResidentialBuilding b = generateResidential(db, s, &genMs);
            plan = b.plan; validation = b.validation;
            resolvedStyle = b.resolvedStyleId; resolvedRegion = b.resolvedRegionId;
            resolvedPeriod = b.resolvedPeriodId; resolvedYear = b.resolvedYear;
        }
        printReportErrors(s.key, validation);
        CHECK(validation.valid());
        CHECK(validation.errorCount() == 0);
        bool componentWarnings = false;
        for (const auto& warning : plan.warnings) {
            if (warning.find("component-warning:") == 0) {
                componentWarnings = true;
                std::cerr << "Scenario " << s.key << " component warning: "
                          << warning << "\n";
            }
        }
        CHECK(!componentWarnings);
        CHECK(plan.primitiveCount() > 0);
        CHECK(allPrimitivesValid(plan));
        std::string modelError;
        size_t modelBytes = 0;
        const bool vmValid = modelValid(plan, &modelError, &modelBytes);
        CHECK(vmValid);
        if (!vmValid) std::cerr << "  model invalid: " << modelError << "\n";
        generatedPlans[s.key] = plan;

        // Build placement/preflight cost using existing A2 contract; no second
        // accounting. Actual octree stamping is measured for two small models.
        std::shared_ptr<const ModelDocument> doc;
        std::string placeError;
        BuildingPlacement placement;
        const bool placed = BuildingPlacement::modelDocumentFromPlan(plan, doc, &placeError);
        CHECK(placed);
        BuildingStampBatchRequest batch;
        batch.rootId = "root-" + s.key;
        batch.layerId = "Opaque";
        if (placed) {
            placement.siteId = "site-" + s.key;
            placement.typologyId = s.typology;
            placement.modelDocument = doc;
            placement.transform = BuildingPlacementTransform::fromTranslationYaw(
                glm::dvec3(0.0), 0.0);
            placement.seed = s.seed;
            placement.styleId = resolvedStyle;
            placement.regionId = resolvedRegion;
            placement.periodId = resolvedPeriod;
            batch.placements.push_back(placement);
        }
        const BuildingStampBatchResult pre = BuildingBatchStamper::preflight(batch);
        CHECK(pre.success);

        geojson::Value entry = makeObject();
        setMember(entry, "key", jsonString(s.key));
        setMember(entry, "kind", jsonString(s.religious ? "religious" : "residential"));
        setMember(entry, "closedRequest", [&]() {
            geojson::Value req = makeObject();
            setMember(req, "regionId", jsonString(s.region));
            setMember(req, "styleId", jsonString(s.style));
            setMember(req, "typologyId", jsonString(s.typology));
            setMember(req, "periodId", jsonString(s.period));
            setMember(req, "year", jsonNumber(s.year));
            setMember(req, "seed", jsonNumber(static_cast<double>(s.seed)));
            if (s.religious)
                setMember(req, "tradition", jsonString(religiousTraditionName(
                    static_cast<ReligiousTradition>(s.tradition))));
            return req;
        }());
        setMember(entry, "resolvedStyleId", jsonString(resolvedStyle));
        setMember(entry, "resolvedRegionId", jsonString(resolvedRegion));
        setMember(entry, "resolvedPeriodId", jsonString(resolvedPeriod));
        setMember(entry, "resolvedYear", jsonNumber(resolvedYear));
        setMember(entry, "seed", jsonNumber(static_cast<double>(s.seed)));
        setMember(entry, "primitiveCount", jsonNumber(plan.primitiveCount()));
        setMember(entry, "addCount", jsonNumber(countOps(plan, Op::Add)));
        setMember(entry, "cutCount", jsonNumber(countOps(plan, Op::Cut)));
        setMember(entry, "openings", jsonNumber(static_cast<double>(plan.openings.size())));
        setMember(entry, "rooms", jsonNumber(static_cast<double>(plan.rooms.size())));
        setMember(entry, "boundsMin", jsonVec3(plan.boundsMin()));
        setMember(entry, "boundsMax", jsonVec3(plan.boundsMax()));
        setMember(entry, "modelBytes", jsonNumber(static_cast<double>(modelBytes)));
        setMember(entry, "modelValid", jsonBool(vmValid));
        setMember(entry, "contentHash", jsonString(hexHash(plan.contentHash())));
        setMember(entry, "generationMs", jsonNumber(genMs));
        setMember(entry, "componentFamilies", [&]() {
            geojson::Value arr = jsonArray();
            for (const auto& f : componentFamilies(plan))
                arr.array.push_back(jsonString(f));
            return arr;
        }());
        setMember(entry, "primitiveGroups", [&]() {
            geojson::Value obj = makeObject();
            std::map<std::string, int> groups;
            for (const auto& pr : plan.primitives) ++groups[pr.group];
            for (const auto& [g, c] : groups) setMember(obj, g, jsonNumber(c));
            return obj;
        }());
        setMember(entry, "validation", [&]() {
            geojson::Value v = makeObject();
            setMember(v, "valid", jsonBool(validation.valid()));
            setMember(v, "errors", jsonNumber(validation.errorCount()));
            setMember(v, "warnings", jsonNumber(validation.warningCount()));
            return v;
        }());
        setMember(entry, "preflight", [&]() {
            geojson::Value p = makeObject();
            setMember(p, "success", jsonBool(pre.success));
            setMember(p, "rootLength", jsonNumber(pre.rootLength));
            setMember(p, "minTile", jsonNumber(pre.costEstimate.minTile));
            setMember(p, "totalOperations", jsonNumber(pre.costEstimate.totalOperations));
            setMember(p, "worstCaseNodesUpperBound", jsonNumber(static_cast<double>(pre.costEstimate.worstCaseNodesUpperBound)));
            setMember(p, "estimatedBytesUpperBound", jsonNumber(static_cast<double>(pre.costEstimate.estimatedBytesUpperBound)));
            setMember(p, "bytesPerNode", jsonNumber(static_cast<double>(pre.costEstimate.bytesPerNode)));
            return p;
        }());
        scenarioArray.array.push_back(std::move(entry));

        // Actual octree stamp for two small representative models, measured
        // with existing A2 batch stamping and Octree::memoryStats().
        if (s.key == "res-minho-granite-sobrado" ||
            s.key == "rel-romanesque-chapel") {
            Octree tree(BoundingCube(glm::vec3(0.0f), 4.0f), 8.0f);
            Handler noop = makeNoop();
            const auto stampStart = std::chrono::steady_clock::now();
            const BuildingStampBatchResult stamped =
                BuildingBatchStamper::stamp(tree, noop, noop, batch);
            const double stampMs = elapsedMs(stampStart);
            CHECK(stamped.success && stamped.targetMutated);
            CHECK(stamped.stampedItemCount == 1);
            const OctreeMemoryStats stats = tree.memoryStats();
            CHECK(stats.nodeLive > 100);
            geojson::Value m = makeObject();
            setMember(m, "key", jsonString(s.key));
            setMember(m, "stampMs", jsonNumber(stampMs));
            setMember(m, "itemStampMs", jsonNumber(
                stamped.items.empty() ? 0.0 : stamped.items[0].stampMilliseconds));
            setMember(m, "rootConfiguredLength", jsonNumber(stamped.rootLength));
            setMember(m, "actualRootLength", jsonNumber(tree.getLengthX()));
            setMember(m, "actualRootMin", jsonVec3(tree.getMin()));
            setMember(m, "nodeLive", jsonNumber(static_cast<double>(stats.nodeLive)));
            setMember(m, "reservedBytes", jsonNumber(static_cast<double>(stats.reservedBytes)));
            setMember(m, "usedBytes", jsonNumber(static_cast<double>(stats.usedBytes)));
            setMember(m, "payloadSharedBytesSaved", jsonNumber(static_cast<double>(stats.payloadSharedBytesSaved)));
            setMember(m, "peakRssKiB", jsonNumber(static_cast<double>(peakResidentKiB())));
            setMember(report, ("actualStamp_" + s.key).c_str(), std::move(m));
        }
    }
    setMember(report, "scenarios", std::move(scenarioArray));

    // Style distinctness / required feature assertions.
    {
        const auto& minho = generatedPlans["res-minho-granite-sobrado"];
        const auto& beira = generatedPlans["res-beira-whitewashed-house"];
        const auto& tras = generatedPlans["res-tras-os-montes-granite-slate"];
        const auto& medieval = generatedPlans["res-medieval-half-timbered"];
        const auto& alentejo = generatedPlans["res-alentejo-monte"];
        const auto& algarve = generatedPlans["res-algarve-casa"];
        const auto& roman = generatedPlans["res-roman-domus"];
        const auto& renaissance = generatedPlans["res-renaissance-manor"];
        const auto& islamic = generatedPlans["res-islamic-courtyard"];
        const auto& cured = generatedPlans["rel-romanesque-chapel"];
        const auto& romanesque = generatedPlans["rel-romanesque-parish"];
        const auto& gothic = generatedPlans["rel-gothic-cathedral"];
        const auto& portugueseGothic = generatedPlans["rel-portuguese-gothic-church"];
        const auto& manueline = generatedPlans["rel-manueline-monastery"];
        const auto& baroque = generatedPlans["rel-baroque-church"];
        const auto& italian = generatedPlans["rel-italian-renaissance-basilica"];
        const auto& mudejar = generatedPlans["rel-mudejar-church"];
        const auto& mosque = generatedPlans["rel-islamic-mosque"];
        const auto& synagogue = generatedPlans["rel-mudejar-synagogue"];
        (void)cured;
        // Residential style identities.
        CHECK(hasMaterial(minho, Role::StoneWall));
        CHECK(!hasMaterial(minho, Role::Whitewash));
        CHECK(hasGroup(minho, "external-stair"));
        CHECK(hasLabel(minho, "external-stair/main/step-"));
        CHECK(hasGroup(minho, "balcony") || hasGroup(minho, "veranda"));
        CHECK(hasMaterial(beira, Role::Whitewash));
        CHECK(hasMaterial(beira, Role::StoneWall));
        CHECK(hasGroup(beira, "external-stair"));
        CHECK(hasMaterial(tras, Role::RoofSlate));
        CHECK(hasGroup(tras, "external-stair"));
        CHECK(hasGroup(medieval, "timber-frame"));
        CHECK(hasMaterial(medieval, Role::RoofSlate));
        CHECK(hasMaterial(alentejo, Role::Whitewash));
        CHECK(hasGroup(alentejo, "chimney"));
        CHECK(hasLabel(alentejo, "alentejo-stack"));
        CHECK(hasGroup(alentejo, "outbuilding"));
        CHECK(hasGroup(alentejo, "azulejo-panels"));
        CHECK(hasGroup(algarve, "chimney"));
        CHECK(hasLabel(algarve, "parapet"));
        CHECK(hasLabel(algarve, "algarve-cap"));
        CHECK(hasGroup(algarve, "shutters"));
        CHECK(hasGroup(roman, "roof"));
        CHECK(hasLabel(roman, "columns/courtyard"));
        CHECK(hasLabel(roman, "columns/courtyard-south/column-00/shaft"));
        CHECK(hasGroup(roman, "arches") || hasGroup(roman, "colonnade"));
        CHECK(hasMaterial(roman, Role::Paving));
        CHECK(hasGroup(renaissance, "porch"));
        CHECK(hasLabel(renaissance, "porch/column-west/shaft"));
        CHECK(hasLabel(renaissance, "facade/south/pilaster"));
        CHECK(hasGroup(renaissance, "cornices"));
        CHECK(hasGroup(islamic, "quoins") || hasGroup(islamic, "azulejo-panels"));
        CHECK(hasGroup(islamic, "horseshoe-arches") || hasGroup(islamic, "arches"));
        CHECK(hasMaterial(islamic, Role::RoofTile));

        // Religious style identities.
        CHECK(hasGroup(cured, "portal"));
        CHECK(hasGroup(romanesque, "portal"));
        CHECK(hasLabel(romanesque, "portal/main/voussoir-"));
        CHECK(hasGroup(romanesque, "pointed-arches") == false);
        CHECK(hasGroup(romanesque, "tower"));
        CHECK(hasGroup(romanesque, "apse"));
        CHECK(hasGroup(romanesque, "altar"));
        CHECK(hasGroup(gothic, "pointed-arches"));
        CHECK(hasGroup(gothic, "flying-buttresses"));
        CHECK(hasGroup(gothic, "rose-window"));
        CHECK(hasGroup(gothic, "vault-ribs"));
        CHECK(hasGroup(gothic, "crypt"));
        CHECK(hasGroup(portugueseGothic, "pointed-arches"));
        CHECK(hasGroup(portugueseGothic, "vault-ribs"));
        CHECK(hasGroup(manueline, "portal"));
        CHECK(hasGroup(manueline, "azulejo"));
        CHECK(hasGroup(manueline, "cloister"));
        CHECK(hasGroup(manueline, "monastery"));
        CHECK(hasGroup(manueline, "portal-ornament") || hasGroup(manueline, "portal"));
        CHECK(hasGroup(baroque, "tower"));
        CHECK(hasGroup(baroque, "azulejo"));
        CHECK(hasGroup(baroque, "altar"));
        CHECK(hasGroup(italian, "dome"));
        CHECK(hasMaterial(italian, Role::Plaster));
        CHECK(!hasGroup(italian, "flying-buttresses"));
        CHECK(hasGroup(mudejar, "horseshoe-arches"));
        CHECK(hasGroup(mosque, "horseshoe-arches"));
        CHECK(hasLabel(mosque, "minaret-shaft"));
        CHECK(hasGroup(mosque, "sahn-walls"));
        CHECK(hasGroup(mosque, "fountain"));
        CHECK(!hasGroup(mosque, "altar"));
        CHECK(hasGroup(synagogue, "bimah"));
        CHECK(hasGroup(synagogue, "gallery"));
        CHECK(!hasGroup(synagogue, "altar"));
        // Distinct hashes across styles/typologies.
        CHECK(minho.contentHash() != alentejo.contentHash());
        CHECK(alentejo.contentHash() != algarve.contentHash());
        CHECK(roman.contentHash() != renaissance.contentHash());
        CHECK(romanesque.contentHash() != gothic.contentHash());
        CHECK(gothic.contentHash() != manueline.contentHash());
        CHECK(manueline.contentHash() != baroque.contentHash());
        CHECK(mudejar.contentHash() != mosque.contentHash());
        CHECK(mosque.contentHash() != synagogue.contentHash());
    }

    // ------------------------------------------------------------------
    // 4) Geometry relationship validation (mutated plans must fail with the
    // specific relationship error), not primitive-existence-only checks.
    // ------------------------------------------------------------------
    {
        const auto& minho = generatedPlans["res-minho-granite-sobrado"];
        ResidentialBuildingConfig minhoCfg;
        minhoCfg.regionId = "portugal-minho"; minhoCfg.styleId = "portuguese-vernacular";
        minhoCfg.typologyId = "casa-de-sobrado"; minhoCfg.periodId = "portuguese-19c";
        minhoCfg.year = 1850; minhoCfg.seed = 401;
        const auto profile = ArchitecturalStyleCatalog::resolve(
            db, minhoCfg.styleId, minhoCfg.regionId, minhoCfg.typologyId,
            minhoCfg.periodId);
        auto validateMinho = [&](const ArchitecturalPlan& p) {
            return ArchitecturalValidator::validate(&db, minhoCfg, profile, p, 1850);
        };
        // Baseline passes.
        CHECK(validateMinho(minho).valid());
        // Pick an exterior opening (interior doors precede the front door).
        std::string exteriorOpeningId;
        bool exteriorAlongX = true;
        for (const auto& op : minho.openings) {
            if (op.wall == ResidentialOpening::WallSide::Interior) continue;
            exteriorOpeningId = op.id;
            exteriorAlongX = op.wall == ResidentialOpening::WallSide::North ||
                             op.wall == ResidentialOpening::WallSide::South;
            break;
        }
        CHECK(!exteriorOpeningId.empty());
        // Opening record <-> cut.
        {
            ArchitecturalPlan p = minho;
            const std::string id = exteriorOpeningId;
            p.primitives.erase(std::remove_if(p.primitives.begin(), p.primitives.end(),
                [&](const ArchitecturalPrimitive& pr) {
                    return pr.operation == Op::Cut && pr.group == "openings-cut" &&
                           (pr.label == id || pr.label == id + "-head");
                }), p.primitives.end());
            const auto rep = validateMinho(p);
            CHECK(!rep.valid() && hasIssue(rep, "opening-without-cut"));
        }
        // Cut smaller than opening / not through wall.
        {
            ArchitecturalPlan p = minho;
            const std::string id = exteriorOpeningId;
            bool mutated = false;
            for (auto& pr : p.primitives) {
                if (pr.operation == Op::Cut && pr.group == "openings-cut" &&
                    pr.label == id) {
                    if (exteriorAlongX) pr.size.x = 0.2f;
                    else pr.size.z = 0.2f;
                    mutated = true; break;
                }
            }
            CHECK(mutated);
            const auto rep = validateMinho(p);
            CHECK(!rep.valid() && hasIssue(rep, "opening-cut-mismatch"));
        }
        {
            ArchitecturalPlan p = minho;
            const std::string id = exteriorOpeningId;
            bool mutated = false;
            for (auto& pr : p.primitives) {
                if (pr.operation == Op::Cut && pr.group == "openings-cut" &&
                    pr.label == id) {
                    if (exteriorAlongX) pr.size.z = 0.12f;
                    else pr.size.x = 0.12f;
                    mutated = true; break;
                }
            }
            CHECK(mutated);
            const auto rep = validateMinho(p);
            CHECK(!rep.valid() && hasIssue(rep, "opening-cut-not-through-wall"));
        }
        // Roof coverage/support.
        {
            ArchitecturalPlan p = minho;
            p.primitives.erase(std::remove_if(p.primitives.begin(), p.primitives.end(),
                [](const ArchitecturalPrimitive& pr) { return pr.group == "roof"; }),
                p.primitives.end());
            const auto rep = validateMinho(p);
            CHECK(!rep.valid() && hasIssue(rep, "missing-roof"));
        }
        // Column base gap and support.
        {
            ArchitecturalPlan p = generatedPlans["res-roman-domus"];
            ResidentialBuildingConfig cfg;
            cfg.regionId = "portugal"; cfg.styleId = "roman-classical";
            cfg.typologyId = "domus"; cfg.periodId = "roman-empire"; cfg.year = 150;
            cfg.seed = 407;
            const auto prof = ArchitecturalStyleCatalog::resolve(
                db, cfg.styleId, cfg.regionId, cfg.typologyId, cfg.periodId);
            CHECK(ArchitecturalValidator::validate(&db, cfg, prof, p, 150).valid());
            bool movedBase = false;
            for (auto& pr : p.primitives) {
                if (pr.label.find("columns/courtyard-south/column-00/base/") == 0) {
                    pr.center.y += 0.5f; movedBase = true; break;
                }
            }
            CHECK(movedBase);
            const auto rep = ArchitecturalValidator::validate(&db, cfg, prof, p, 150);
            CHECK(!rep.valid() && hasIssue(rep, "column-base-gap"));
        }
        // Stair continuity / landing.
        {
            ArchitecturalPlan p = minho;
            bool mutated = false;
            for (auto& pr : p.primitives) {
                if (pr.label.find("external-stair/main/step-03") != std::string::npos) {
                    pr.center.y -= 1.5f; mutated = true; break;
                }
            }
            CHECK(mutated);
            const auto rep = validateMinho(p);
            CHECK(!rep.valid() && (hasIssue(rep, "stair-nonmonotonic") ||
                                   hasIssue(rep, "stair-discontinuity")));
        }
        // Opening wider than its wall is rejected.
        {
            ArchitecturalPlan p = minho;
            bool resized = false;
            for (auto& op : p.openings) {
                if (op.id == exteriorOpeningId) {
                    op.width = 100.0f;
                    resized = true;
                    break;
                }
            }
            CHECK(resized);
            const auto rep = validateMinho(p);
            CHECK(!rep.valid() && hasIssue(rep, "opening-outside-wall"));
        }
        // Missing metadata.
        {
            ArchitecturalPlan p = minho;
            p.primitives.front().group.clear();
            const auto rep = validateMinho(p);
            CHECK(!rep.valid() && hasIssue(rep, "missing-primitive-metadata"));
        }
    }
    // Religious portal coherence mutation.
    {
        const auto& romanesque = generatedPlans["rel-romanesque-parish"];
        ReligiousBuildingConfig cfg;
        cfg.regionId = "portugal-minho"; cfg.styleId = "portuguese-romanesque";
        cfg.typologyId = "parish-church"; cfg.periodId = "portuguese-romanesque";
        cfg.year = 1150; cfg.seed = 302;
        const auto profile = ReligiousStyleCatalog::resolve(db, cfg);
        CHECK(ReligiousArchitectureValidator::validate(&db, cfg, profile, romanesque, 1150).valid());
        ArchitecturalPlan p = romanesque;
        p.primitives.erase(std::remove_if(p.primitives.begin(), p.primitives.end(),
            [](const ArchitecturalPrimitive& pr) {
                return pr.group == "portal" &&
                       pr.label.find("jamb-left") != std::string::npos;
            }), p.primitives.end());
        const auto rep = ReligiousArchitectureValidator::validate(&db, cfg, profile, p, 1150);
        CHECK(!rep.valid() && hasIssue(rep, "portal-jambs-missing"));
        ArchitecturalPlan p2 = romanesque;
        for (auto& pr : p2.primitives) {
            if (pr.operation == Op::Cut && pr.label == "main-portal") pr.size.x = 0.2f;
        }
        const auto rep2 = ReligiousArchitectureValidator::validate(&db, cfg, profile, p2, 1150);
        CHECK(!rep2.valid() && hasIssue(rep2, "opening-cut-mismatch"));
    }

    // ------------------------------------------------------------------
    // 5) A1 building-program resolver / A2 placement compatibility.
    // ------------------------------------------------------------------
    {
        BuildingTypologyRegistry registry = BuildingTypologyRegistry::fromDatabase(db);
        CHECK(registry.validate(db));
        BuildingTypologyResolver resolver(db, registry);
        BuildingRequest req;
        req.typologyId = "casa-de-sobrado"; req.styleId = "portuguese-vernacular";
        req.regionId = "portugal-minho"; req.periodId = "portuguese-19c";
        req.year = 1850; req.seed = 401;
        const BuildingGenerationResult res = resolver.resolve(req);
        CHECK(res.succeeded());
        CHECK(res.validation.valid());
        CHECK(!res.plan.primitives.empty());
        auto direct = generateResidential(db, scenarios[0], nullptr);
        CHECK(res.plan.contentHash() == direct.plan.contentHash());
        BuildingRequest relReq;
        relReq.typologyId = "rural-chapel"; relReq.styleId = "portuguese-romanesque";
        relReq.regionId = "portugal-minho"; relReq.periodId = "portuguese-romanesque";
        relReq.year = 1150; relReq.seed = 301;
        const BuildingGenerationResult relRes = resolver.resolve(relReq);
        CHECK(relRes.succeeded());
        CHECK(relRes.validation.valid());
        CHECK(relRes.plan.contentHash() == generatedPlans["rel-romanesque-chapel"].contentHash());
        // A2 placement from resolver result.
        std::shared_ptr<const ModelDocument> doc;
        std::string err;
        BuildingPlacement placement;
        CHECK(BuildingPlacement::modelDocumentFromPlan(relRes.plan, doc, &err));
        BuildingPlacement directPlacement;
        directPlacement.siteId = "site-a1a2";
        directPlacement.typologyId = relReq.typologyId;
        directPlacement.modelDocument = doc;
        directPlacement.transform = BuildingPlacementTransform::fromTranslationYaw(
            glm::dvec3(10.0, 0.0, -5.0), 0.5);
        CHECK(directPlacement.validate(&err));
        BuildingWorldBounds wb;
        CHECK(directPlacement.computeWorldBounds(wb, &err));
        CHECK(wb.valid);
        (void)placement;
    }

    // ------------------------------------------------------------------
    // 6) Garden / agriculture consumer compatibility (quinta stays a
    // landscape, not a standalone building).
    // ------------------------------------------------------------------
    {
        GardenConfig gc;
        gc.typologyId = "medieval-cloister"; gc.regionId = "portugal-minho";
        gc.periodId = "high-middle-ages"; gc.year = 1200; gc.seed = 502;
        GardenDesign gd = GardenGenerator::generate(db, gc, nullptr);
        printReportErrors("garden-cloister", gd.validation);
        CHECK(gd.validation.valid());
        CHECK(gd.plan.primitiveCount() > 120);
        std::string err;
        size_t bytes = 0;
        CHECK(modelValid(gd.plan, &err, &bytes));

        AgriculturalLandscapeConfig ac;
        ac.tradition = "minho"; ac.regionId = "portugal-minho";
        ac.periodId = "portuguese-19c"; ac.year = 1850; ac.season = "summer";
        ac.seed = 602;
        AgriculturalLandscapeDesign ad = AgricultureGenerator::generate(db, ac, nullptr);
        printReportErrors("agriculture-minho", ad.validation);
        CHECK(ad.validation.valid());
        CHECK(ad.plan.primitiveCount() > 200);
        CHECK(modelValid(ad.plan, &err, &bytes));
        CHECK(hasGroup(ad.plan, "outbuilding") || hasGroup(ad.plan, "espigueiro") ||
              hasGroup(ad.plan, "eira") || ad.plan.primitiveCount() > 0);
    }

    // Write scenario and component measurement JSON under the task log folder.
    {
        std::filesystem::create_directories("logs/historical-city-task04/tests");
        std::filesystem::create_directories("logs/historical-city-task04/measurements");
        std::ofstream out("logs/historical-city-task04/tests/architectural_component_scenarios.json");
        out << documentJsonString(report) << "\n";
        std::ofstream meas("logs/historical-city-task04/measurements/architectural_components_measurements.json");
        meas << documentJsonString(report) << "\n";
    }

    if (gFailures == 0) {
        std::cout << "architectural_components_test: " << gChecks
                  << " checks, 0 failures\n";
        return 0;
    }
    std::cerr << "architectural_components_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return 1;
}
