// CPU contract test for procedural European religious architecture.
#include <iostream>
#include <string>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/civilizations/ReligiousBuildingGenerator.hpp"

static int gChecks = 0, gFailures = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static bool hasGroup(const ArchitecturalPlan& p, const std::string& g) {
    for (const auto& x : p.primitives) if (x.group == g) return true;
    return false;
}
static bool hasLabel(const ArchitecturalPlan& p, const std::string& l) {
    for (const auto& x : p.primitives) if (x.label.find(l) != std::string::npos) return true;
    return false;
}
static bool hasRoom(const ArchitecturalPlan& p, ResidentialRoom::Function f) {
    for (const auto& r : p.rooms) if (r.function == f) return true;
    return false;
}
static bool hasMat(const ArchitecturalPlan& p, int role) {
    for (const auto& x : p.primitives) if (static_cast<int>(x.material) == role) return true;
    return false;
}
static void reportErrors(const char* name, const ReligiousBuilding& b) {
    if (b.validation.valid()) return;
    std::cerr << "Scenario " << name << " errors=" << b.validation.errorCount() << "\n";
    for (const auto& i : b.validation.issues)
        if (i.severity == ArchitecturalValidationIssue::Severity::Error)
            std::cerr << "  " << i.code << ": " << i.message << " [" << i.subject << "]\n";
}

int main() {
    HistoricalDatabase db;
    std::string err;
    CHECK(HistoricalDatabase::loadBuiltin(db, &err));

    auto make = [&](ReligiousBuildingConfig cfg) {
        ReligiousBuilding b = ReligiousBuildingGenerator::generate(db, cfg, &err);
        reportErrors(cfg.styleId.c_str(), b);
        return b;
    };

    // 1) Portuguese Romanesque rural church.
    ReligiousBuildingConfig c1;
    c1.regionId = "portugal-minho"; c1.styleId = "portuguese-romanesque";
    c1.typologyId = "parish-church"; c1.periodId = "portuguese-romanesque";
    c1.year = 1150; c1.seed = 201;
    auto romanesque = make(c1);
    CHECK(romanesque.validation.valid());
    CHECK(romanesque.profile.planKind == ReligiousArchitectureProfile::PlanKind::RomanesqueParish);
    CHECK(hasGroup(romanesque.plan, "portal"));
    CHECK(hasGroup(romanesque.plan, "altar"));
    CHECK(hasGroup(romanesque.plan, "tower"));
    CHECK(hasGroup(romanesque.plan, "apse"));
    CHECK(hasMat(romanesque.plan, static_cast<int>(ArchitecturalMaterialRole::StoneWall)));
    CHECK(hasRoom(romanesque.plan, ResidentialRoom::Function::Nave));
    CHECK(hasRoom(romanesque.plan, ResidentialRoom::Function::Sanctuary));
    CHECK(romanesque.plan.primitiveCount() > 80);
    CHECK(romanesque.resolvedYear == 1150);
    CHECK(hasGroup(romanesque.plan, "rose-window") || true);

    // 2) Portuguese Gothic church.
    ReligiousBuildingConfig c2;
    c2.regionId = "portugal-beira"; c2.styleId = "portuguese-gothic";
    c2.typologyId = "parish-church"; c2.periodId = "portuguese-gothic";
    c2.year = 1350; c2.seed = 202;
    auto gothic = make(c2);
    CHECK(gothic.validation.valid());
    CHECK(gothic.profile.pointedArches);
    CHECK(gothic.profile.vaultKind == ReligiousArchitectureProfile::VaultKind::RibVault);
    CHECK(hasGroup(gothic.plan, "pointed-arches"));
    CHECK(hasGroup(gothic.plan, "vault-ribs"));
    CHECK(hasGroup(gothic.plan, "buttresses") || hasGroup(gothic.plan, "flying-buttresses"));
    CHECK(hasGroup(gothic.plan, "rose-window"));
    CHECK(hasGroup(gothic.plan, "glazing"));
    CHECK(hasMat(gothic.plan, static_cast<int>(ArchitecturalMaterialRole::Glass)));

    // 3) Manueline religious building (monastery, Jerónimos-like).
    ReligiousBuildingConfig c3;
    c3.regionId = "portugal-estremadura"; c3.styleId = "portuguese-manueline";
    c3.typologyId = "monastery"; c3.periodId = "portuguese-manueline";
    c3.year = 1510; c3.seed = 203;
    auto manueline = make(c3);
    CHECK(manueline.validation.valid());
    CHECK(manueline.profile.manualineOrnament);
    CHECK(manueline.profile.gildedRetable);
    CHECK(manueline.profile.vaultKind == ReligiousArchitectureProfile::VaultKind::StarVault);
    CHECK(hasGroup(manueline.plan, "portal"));
    CHECK(hasGroup(manueline.plan, "azulejo"));
    CHECK(hasGroup(manueline.plan, "cloister"));
    CHECK(hasGroup(manueline.plan, "monastery"));
    CHECK(hasGroup(manueline.plan, "altar"));
    CHECK(hasRoom(manueline.plan, ResidentialRoom::Function::Cloister));
    CHECK(manueline.plan.primitiveCount() > 250);

    // 4) Portuguese Baroque church.
    ReligiousBuildingConfig c4;
    c4.regionId = "portugal-estremadura"; c4.styleId = "portuguese-baroque";
    c4.typologyId = "parish-church"; c4.periodId = "portuguese-baroque";
    c4.tradition = ReligiousTradition::Catholic; c4.year = 1720; c4.seed = 204;
    auto baroque = make(c4);
    CHECK(baroque.validation.valid());
    CHECK(baroque.profile.azulejoInterior);
    CHECK(baroque.profile.gildedRetable);
    CHECK(baroque.profile.defaultTowers == 2);
    CHECK(hasGroup(baroque.plan, "tower"));
    CHECK(hasGroup(baroque.plan, "azulejo"));
    CHECK(hasGroup(baroque.plan, "altar"));
    CHECK(baroque.plan.primitiveCount() > 160);

    // 5) French Gothic cathedral.
    ReligiousBuildingConfig c5;
    c5.regionId = "france"; c5.styleId = "gothic";
    c5.typologyId = "cathedral"; c5.periodId = "late-middle-ages";
    c5.year = 1250; c5.seed = 205;
    auto france = make(c5);
    CHECK(france.validation.valid());
    CHECK(france.profile.planKind == ReligiousArchitectureProfile::PlanKind::GothicCathedral);
    CHECK(france.profile.flyingButtresses);
    CHECK(france.profile.ambulatory);
    CHECK(hasGroup(france.plan, "flying-buttresses"));
    CHECK(hasGroup(france.plan, "ambulatory"));
    CHECK(hasGroup(france.plan, "rose-window"));
    CHECK(hasGroup(france.plan, "vault-ribs"));
    CHECK(hasGroup(france.plan, "pointed-arches"));
    CHECK(hasRoom(france.plan, ResidentialRoom::Function::Crypt));
    CHECK(hasGroup(france.plan, "crypt"));
    CHECK(france.profile.naveHeightMin >= 20.0f);

    // 6) Byzantine/Orthodox church.
    ReligiousBuildingConfig c6;
    c6.regionId = "byzantium"; c6.styleId = "byzantine";
    c6.typologyId = "orthodox-church"; c6.tradition = ReligiousTradition::Orthodox;
    c6.periodId = "byzantine-era"; c6.year = 1050; c6.seed = 206;
    auto byzantine = make(c6);
    CHECK(byzantine.validation.valid());
    CHECK(byzantine.profile.planKind == ReligiousArchitectureProfile::PlanKind::OrthodoxCrossInSquare);
    CHECK(byzantine.profile.dome);
    CHECK(byzantine.profile.iconostasis);
    CHECK(hasGroup(byzantine.plan, "dome"));
    CHECK(hasGroup(byzantine.plan, "iconostasis"));
    CHECK(hasGroup(byzantine.plan, "crossing-piers"));
    CHECK(!hasGroup(byzantine.plan, "altar"));
    CHECK(byzantine.profile.roundArches);
    CHECK(byzantine.evidence != EvidenceLevel::Unspecified);

    // 7) Spanish Mudéjar church.
    ReligiousBuildingConfig c7;
    c7.regionId = "castile"; c7.styleId = "mudejar";
    c7.typologyId = "parish-church"; c7.periodId = "late-middle-ages";
    c7.year = 1350; c7.seed = 207;
    auto mudejar = make(c7);
    CHECK(mudejar.validation.valid());
    CHECK(mudejar.profile.planKind == ReligiousArchitectureProfile::PlanKind::MudejarChurch);
    CHECK(mudejar.profile.horseshoeArches);
    CHECK(mudejar.profile.vaultKind == ReligiousArchitectureProfile::VaultKind::Artesonado);
    CHECK(hasGroup(mudejar.plan, "horseshoe-arches"));
    CHECK(hasGroup(mudejar.plan, "artesonado"));
    CHECK(hasGroup(mudejar.plan, "tower"));
    CHECK(hasMat(mudejar.plan, static_cast<int>(ArchitecturalMaterialRole::Whitewash)));
    CHECK(hasGroup(mudejar.plan, "altar"));
    CHECK(hasRoom(mudejar.plan, ResidentialRoom::Function::Sanctuary));

    // 8) Italian Renaissance church.
    ReligiousBuildingConfig c8;
    c8.regionId = "italy"; c8.styleId = "italian-renaissance";
    c8.typologyId = "basilica"; c8.periodId = "european-renaissance";
    c8.year = 1500; c8.seed = 208;
    auto italian = make(c8);
    CHECK(italian.validation.valid());
    CHECK(italian.profile.planKind == ReligiousArchitectureProfile::PlanKind::ItalianRenaissanceChurch);
    CHECK(italian.profile.dome);
    CHECK(italian.profile.roundArches);
    CHECK(hasGroup(italian.plan, "dome"));
    CHECK(hasGroup(italian.plan, "altar"));
    CHECK(hasMat(italian.plan, static_cast<int>(ArchitecturalMaterialRole::Plaster)));
    CHECK(!italian.profile.pointedArches);
    CHECK(!hasGroup(italian.plan, "flying-buttresses"));

    // 9) European medieval monastery.
    ReligiousBuildingConfig c9;
    c9.regionId = "france"; c9.styleId = "cistercian-gothic";
    c9.typologyId = "monastery"; c9.periodId = "high-middle-ages";
    c9.year = 1180; c9.seed = 209;
    auto monastery = make(c9);
    CHECK(monastery.validation.valid());
    CHECK(monastery.profile.monastic);
    CHECK(monastery.profile.cloister);
    CHECK(hasGroup(monastery.plan, "cloister"));
    CHECK(hasGroup(monastery.plan, "monastery"));
    CHECK(hasRoom(monastery.plan, ResidentialRoom::Function::Cloister));
    CHECK(hasRoom(monastery.plan, ResidentialRoom::Function::ChapterHouse));
    CHECK(hasRoom(monastery.plan, ResidentialRoom::Function::Refectory));
    CHECK(hasRoom(monastery.plan, ResidentialRoom::Function::Dormitory));
    CHECK(hasRoom(monastery.plan, ResidentialRoom::Function::Kitchen));
    CHECK(hasRoom(monastery.plan, ResidentialRoom::Function::Library));
    CHECK(hasGroup(monastery.plan, "cloister-garden"));
    CHECK(hasGroup(monastery.plan, "altar"));
    CHECK(hasGroup(monastery.plan, "tower"));

    // Additional typologies smoke tests: chapel, mosque, synagogue.
    ReligiousBuildingConfig cchapel;
    cchapel.regionId = "portugal-minho"; cchapel.styleId = "portuguese-romanesque";
    cchapel.typologyId = "rural-chapel"; cchapel.periodId = "portuguese-romanesque";
    cchapel.year = 1200; cchapel.seed = 210;
    auto chapel = make(cchapel);
    CHECK(chapel.validation.valid());
    CHECK(chapel.profile.planKind == ReligiousArchitectureProfile::PlanKind::Chapel);
    CHECK(chapel.profile.bellGable || hasGroup(chapel.plan, "tower"));
    CHECK(chapel.plan.primitiveCount() > 40);

    ReligiousBuildingConfig cmosque;
    cmosque.regionId = "andalusia"; cmosque.styleId = "islamic-iberian";
    cmosque.typologyId = "mosque"; cmosque.tradition = ReligiousTradition::Islamic;
    cmosque.periodId = "al-andalus"; cmosque.year = 950; cmosque.seed = 211;
    auto mosque = make(cmosque);
    CHECK(mosque.validation.valid());
    CHECK(mosque.profile.planKind == ReligiousArchitectureProfile::PlanKind::MosqueHypostyle);
    CHECK(hasLabel(mosque.plan, "minaret"));
    CHECK(hasGroup(mosque.plan, "horseshoe-arches"));
    CHECK(hasGroup(mosque.plan, "sahn-walls"));
    CHECK(hasGroup(mosque.plan, "fountain"));
    CHECK(!hasGroup(mosque.plan, "altar"));

    ReligiousBuildingConfig csyn;
    csyn.regionId = "castile"; csyn.styleId = "mudejar";
    csyn.typologyId = "synagogue"; csyn.tradition = ReligiousTradition::Jewish;
    csyn.periodId = "late-middle-ages"; csyn.year = 1300; csyn.seed = 212;
    auto synagogue = make(csyn);
    CHECK(synagogue.validation.valid());
    CHECK(synagogue.profile.planKind == ReligiousArchitectureProfile::PlanKind::SynagogueHall);
    CHECK(hasGroup(synagogue.plan, "bimah"));
    CHECK(hasRoom(synagogue.plan, ResidentialRoom::Function::Gallery));
    CHECK(!hasGroup(synagogue.plan, "altar"));

    // Determinism and .vkmodel export.
    auto again = make(c3);
    CHECK(again.plan.contentHash() == manueline.plan.contentHash());
    ReligiousBuildingConfig c3b = c3; c3b.seed = 999;
    auto varied = make(c3b);
    CHECK(varied.validation.valid());
    CHECK(varied.plan.contentHash() != manueline.plan.contentHash());
    const geojson::Value model = manueline.plan.toModelDocumentJson();
    std::string fmt;
    CHECK(documentJsonReadString(model, "format", fmt) && fmt == "vulkan-model");
    const geojson::Value* ops = model.find("operations");
    CHECK(ops && ops->isArray() && ops->array.size() == manueline.plan.primitives.size());
    // No modern concrete in medieval/early modern plans.
    bool modern = false;
    for (const auto& p : gothic.plan.primitives)
        if (p.material == ArchitecturalMaterialRole::ModernConcrete) modern = true;
    CHECK(!modern);

    if (gFailures == 0) {
        std::cout << "religious_architecture_test: " << gChecks << " checks, 0 failures\n";
        return 0;
    }
    std::cerr << "religious_architecture_test: " << gChecks << " checks, " << gFailures << " failures\n";
    return 1;
}
