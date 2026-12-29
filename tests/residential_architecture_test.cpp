// CPU contract test for the procedural European residential architecture
// generator and shared architectural components.
#include <iostream>
#include <set>
#include <string>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/civilizations/ArchitecturalStyleCatalog.hpp"
#include "src/world/civilizations/ResidentialBuildingGenerator.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

static int gChecks = 0, gFailures = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static bool hasGroup(const ArchitecturalPlan& plan, const std::string& group) {
    for (const auto& p : plan.primitives) if (p.group == group) return true;
    return false;
}
static bool hasMaterial(const ArchitecturalPlan& plan, int role) {
    for (const auto& p : plan.primitives)
        if (static_cast<int>(p.material) == role) return true;
    return false;
}
static bool hasLabelContaining(const ArchitecturalPlan& plan, const std::string& text) {
    for (const auto& p : plan.primitives)
        if (p.label.find(text) != std::string::npos) return true;
    return false;
}
static bool hasRoomFunction(const ArchitecturalPlan& plan, ResidentialRoom::Function fn) {
    for (const auto& r : plan.rooms) if (r.function == fn) return true;
    return false;
}

static ResidentialBuilding make(const HistoricalDatabase& db, const std::string& region,
                                const std::string& style, const std::string& typology,
                                const std::string& period = {}, uint64_t seed = 42) {
    ResidentialBuildingConfig cfg;
    cfg.regionId = region; cfg.styleId = style; cfg.typologyId = typology;
    cfg.periodId = period; cfg.seed = seed;
    std::string error;
    ResidentialBuilding b = ResidentialBuildingGenerator::generate(db, cfg, &error);
    if (!b.validation.valid()) {
        std::cerr << "Scenario " << region << "/" << style << "/" << typology
                  << " errors=" << b.validation.errorCount() << "\n";
        for (const auto& issue : b.validation.issues)
            if (issue.severity == ArchitecturalValidationIssue::Severity::Error)
                std::cerr << "  " << issue.code << ": " << issue.message << " [" << issue.subject << "]\n";
    }
    return b;
}

int main() {
    HistoricalDatabase db;
    std::string error;
    CHECK(HistoricalDatabase::loadBuiltin(db, &error));

    // 1) Minho rural house / sobrado.
    auto minho = make(db, "portugal-minho", "portuguese-vernacular", "casa-de-sobrado", {}, 101);
    CHECK(minho.validation.valid());
    CHECK(minho.validation.valid() && minho.validation.errorCount() == 0);
    CHECK(minho.plan.primitiveCount() > 120);
    CHECK(minho.plan.rooms.size() >= 4);
    CHECK(hasGroup(minho.plan, "external-stair"));
    CHECK(hasGroup(minho.plan, "balcony"));
    CHECK(hasGroup(minho.plan, "espigueiro"));
    CHECK(hasGroup(minho.plan, "eira"));
    CHECK(hasGroup(minho.plan, "timber-frame") == false);
    CHECK(hasMaterial(minho.plan, static_cast<int>(ArchitecturalMaterialRole::StoneWall)));
    CHECK(minho.profile.regionId == "portugal-minho");
    CHECK(minho.resolvedYear >= 1200 && minho.resolvedYear <= 1970);

    // 2) Trás-os-Montes stone house.
    auto tras = make(db, "portugal-tras-os-montes", "portuguese-vernacular", "casa-de-sobrado", {}, 102);
    CHECK(tras.validation.valid());
    CHECK(hasGroup(tras.plan, "external-stair"));
    CHECK(hasLabelContaining(tras.plan, "slate") || hasMaterial(tras.plan, static_cast<int>(ArchitecturalMaterialRole::RoofSlate)));
    CHECK(hasGroup(tras.plan, "pombal") == false);
    CHECK(tras.profile.regionId == "portugal-tras-os-montes");

    // 3) Alentejo whitewashed farmhouse / monte.
    auto alentejo = make(db, "portugal-alentejo", "portuguese-vernacular", "monte", {}, 103);
    CHECK(alentejo.validation.valid());
    CHECK(alentejo.plan.primitiveCount() > 70);
    CHECK(hasMaterial(alentejo.plan, static_cast<int>(ArchitecturalMaterialRole::Whitewash)));
    CHECK(hasGroup(alentejo.plan, "chimney"));
    CHECK(hasLabelContaining(alentejo.plan, "alentejo"));
    CHECK(hasGroup(alentejo.plan, "outbuilding"));
    CHECK(hasGroup(alentejo.plan, "eira"));
    CHECK(hasRoomFunction(alentejo.plan, ResidentialRoom::Function::Cellar));
    CHECK(alentejo.profile.defaultFloors == 1);

    // 4) Algarve traditional house.
    auto algarve = make(db, "portugal-algarve", "portuguese-vernacular", "casa-algarvia", {}, 104);
    CHECK(algarve.validation.valid());
    CHECK(algarve.profile.roofForm == ArchitecturalStyleProfile::RoofForm::FlatTerrace);
    CHECK(hasLabelContaining(algarve.plan, "parapet"));
    CHECK(hasLabelContaining(algarve.plan, "algarve"));
    CHECK(hasGroup(algarve.plan, "shutters"));
    bool lattice = false;
    for (const auto& op : algarve.plan.openings)
        if (op.latticeShutters) { lattice = true; break; }
    CHECK(lattice);
    CHECK(hasGroup(algarve.plan, "cistern"));
    CHECK(hasRoomFunction(algarve.plan, ResidentialRoom::Function::Kitchen));

    // 5) Madeira traditional palheiro.
    auto madeira = make(db, "portugal-madeira", "portuguese-vernacular", "palheiro", {}, 105);
    CHECK(madeira.validation.valid());
    CHECK(madeira.profile.roofForm == ArchitecturalStyleProfile::RoofForm::SteepThatch);
    CHECK(hasMaterial(madeira.plan, static_cast<int>(ArchitecturalMaterialRole::Thatch)));
    CHECK(hasMaterial(madeira.plan, static_cast<int>(ArchitecturalMaterialRole::DarkStone)));
    CHECK(hasLabelContaining(madeira.plan, "thatched-roof"));
    CHECK(hasRoomFunction(madeira.plan, ResidentialRoom::Function::Attic));
    CHECK(madeira.profile.roofPitchMinDeg >= 50.0f);

    // Additional Portuguese regional scenarios.
    auto beira = make(db, "portugal-beira", "portuguese-vernacular", "house", {}, 106);
    CHECK(beira.validation.valid());
    CHECK(hasMaterial(beira.plan, static_cast<int>(ArchitecturalMaterialRole::Whitewash)));
    auto douro = make(db, "portugal-douro", "portuguese-vernacular", "quinta", {}, 107);
    CHECK(douro.validation.valid());
    CHECK(hasGroup(douro.plan, "outbuilding"));
    auto ribatejo = make(db, "portugal-ribatejo", "portuguese-vernacular", "farmhouse", {}, 108);
    CHECK(ribatejo.validation.valid());
    CHECK(hasGroup(ribatejo.plan, "outbuilding"));
    auto estremadura = make(db, "portugal-estremadura", "portuguese-vernacular", "house", {}, 109);
    CHECK(estremadura.validation.valid());
    CHECK(estremadura.profile.roofForm == ArchitecturalStyleProfile::RoofForm::Hip);
    auto azores = make(db, "portugal-azores", "portuguese-vernacular", "casa-acoriana", {}, 110);
    CHECK(azores.validation.valid());
    CHECK(hasMaterial(azores.plan, static_cast<int>(ArchitecturalMaterialRole::DarkStone)));
    CHECK(hasGroup(azores.plan, "veranda"));

    // 6) Roman Iberian courtyard house (domus).
    auto roman = make(db, "portugal", "roman-classical", "domus", "roman-empire", 111);
    CHECK(roman.validation.valid());
    CHECK(hasRoomFunction(roman.plan, ResidentialRoom::Function::Courtyard));
    CHECK(hasGroup(roman.plan, "columns"));
    CHECK(hasGroup(roman.plan, "fountain"));
    CHECK(hasMaterial(roman.plan, static_cast<int>(ArchitecturalMaterialRole::RoofTile)));
    CHECK(roman.resolvedYear > -27 && roman.resolvedYear < 476);
    // Ensure no modern materials anachronistically present.
    bool modernInRoman = false;
    for (const auto& p : roman.plan.primitives)
        if (p.material == ArchitecturalMaterialRole::ModernConcrete) modernInRoman = true;
    CHECK(!modernInRoman);

    // 7) Medieval northern European half-timbered house.
    auto medieval = make(db, "england", "medieval", "house", {}, 112);
    CHECK(medieval.validation.valid());
    CHECK(medieval.profile.halfTimbered);
    CHECK(hasGroup(medieval.plan, "timber-frame"));
    CHECK(medieval.profile.roofForm == ArchitecturalStyleProfile::RoofForm::Gable);
    CHECK(hasMaterial(medieval.plan, static_cast<int>(ArchitecturalMaterialRole::RoofSlate)));
    CHECK(hasGroup(medieval.plan, "shutters"));
    CHECK(medieval.profile.defaultFloors == 2);

    // 8) Renaissance European residence (French and Italian).
    auto renaissance = make(db, "france", "french-renaissance", "manor-house", "european-renaissance", 113);
    CHECK(renaissance.validation.valid());
    CHECK(renaissance.profile.symmetricFacade);
    CHECK(hasGroup(renaissance.plan, "porch"));
    CHECK(hasGroup(renaissance.plan, "columns"));
    CHECK(renaissance.profile.roofForm == ArchitecturalStyleProfile::RoofForm::Hip);
    auto italian = make(db, "italy", "italian-renaissance", "villa", "european-renaissance", 114);
    CHECK(italian.validation.valid());
    CHECK(hasGroup(italian.plan, "balcony"));

    // Modern house smoke test.
    auto modern = make(db, "portugal-estremadura", "modernism", "house", "portuguese-modern", 115);
    CHECK(modern.validation.valid());
    CHECK(modern.profile.roofForm == ArchitecturalStyleProfile::RoofForm::FlatTerrace);
    CHECK(hasMaterial(modern.plan, static_cast<int>(ArchitecturalMaterialRole::ModernConcrete)));
    CHECK(!hasGroup(modern.plan, "chimney"));

    // Determinism: same seed/config -> identical plan hash; different seed varies.
    ResidentialBuildingConfig cfg;
    cfg.regionId = "portugal-alentejo"; cfg.styleId = "portuguese-vernacular";
    cfg.typologyId = "monte"; cfg.seed = 777;
    auto a = ResidentialBuildingGenerator::generate(db, cfg, nullptr);
    auto a2 = ResidentialBuildingGenerator::generate(db, cfg, nullptr);
    CHECK(a.plan.contentHash() == a2.plan.contentHash());
    cfg.seed = 778;
    auto b2 = ResidentialBuildingGenerator::generate(db, cfg, nullptr);
    CHECK(b2.validation.valid());
    CHECK(a.plan.contentHash() != b2.plan.contentHash());

    // Controlled overrides: width/depth/floors/roofType.
    ResidentialBuildingConfig over;
    over.regionId = "portugal-minho"; over.styleId = "portuguese-vernacular";
    over.typologyId = "casa-de-sobrado"; over.width = 9.5f; over.depth = 7.2f;
    over.floors = 2; over.seed = 9;
    auto ov = ResidentialBuildingGenerator::generate(db, over, nullptr);
    CHECK(ov.validation.valid());
    const glm::vec3 lo = ov.plan.boundsMin(), hi = ov.plan.boundsMax();
    CHECK(hi.x - lo.x >= 9.5f);
    CHECK(hi.z - lo.z >= 7.2f);

    // Serialization and .vkmodel compatibility.
    const std::string planJson = a.plan.serialize();
    ArchitecturalPlan round;
    CHECK(round.fromJson(documentJsonParseOrNull(planJson)));
    CHECK(round.primitiveCount() == a.plan.primitiveCount());
    CHECK(round.rooms.size() == a.plan.rooms.size());
    const geojson::Value model = a.plan.toModelDocumentJson();
    CHECK(documentJsonReadString(model, "format", error) && error == "vulkan-model");
    const geojson::Value* ops = model.find("operations");
    CHECK(ops && ops->isArray() && ops->array.size() == a.plan.primitives.size());
    const geojson::Value* mats = model.find("materials");
    CHECK(mats && mats->isObject());
    bool allProcedural = true;
    for (const auto& m : mats->object) {
        bool p = false;
        if (!documentJsonReadBool(m.second, "procedural", p) || !p) allProcedural = false;
    }
    CHECK(allProcedural);
    // Historical checks: crop-style anachronism not relevant, but materials are gated.
    CHECK(a.plan.materialIds.size() >= 4);

    // Cross-style distinctness: Minho vs Alentejo vs Madeira plans differ.
    CHECK(minho.plan.contentHash() != alentejo.plan.contentHash());
    CHECK(alentejo.plan.contentHash() != madeira.plan.contentHash());

    // Evidence/provenance present.
    CHECK(!minho.plan.provenance.empty());
    CHECK(minho.evidence != EvidenceLevel::Unspecified);

    if (gFailures == 0) {
        std::cout << "residential_architecture_test: " << gChecks << " checks, 0 failures\n";
        return 0;
    }
    std::cerr << "residential_architecture_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return 1;
}
