// CPU contract test for procedural historical agriculture and rural landscapes.
#include <algorithm>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <string>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/civilizations/AgricultureGenerator.hpp"
#include "src/world/civilizations/AgricultureLabRecipe.hpp"
#include "src/world/civilizations/AgricultureValidator.hpp"

static int gChecks = 0, gFailures = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static bool hasStructure(const AgriculturalLandscapeDesign& d, AgriculturalStructure::Type t) {
    for (const auto& s : d.structures) if (s.type == t) return true;
    return false;
}
static bool hasBuilding(const AgriculturalLandscapeDesign& d, AgriculturalBuilding::Type t) {
    for (const auto& b : d.buildings) if (b.type == t) return true;
    return false;
}
static bool hasIrrigation(const AgriculturalLandscapeDesign& d, IrrigationFeature::Type t) {
    for (const auto& f : d.irrigation) if (f.type == t) return true;
    return false;
}
static int countPlantings(const AgriculturalLandscapeDesign& d, const std::string& cropId) {
    int n = 0; for (const auto& p : d.plantings) if (p.cropId == cropId) ++n; return n;
}
static int countLayer(const AgriculturalLandscapeDesign& d, AgriculturalPlanting::Layer l) {
    int n = 0; for (const auto& p : d.plantings) if (p.layer == l) ++n; return n;
}
static bool hasParcelCrop(const AgriculturalLandscapeDesign& d, const std::string& cropId) {
    for (const auto& p : d.parcels) if (p.cropId == cropId && !p.fallow) return true;
    return false;
}
static int countFallow(const AgriculturalLandscapeDesign& d) {
    int n = 0; for (const auto& p : d.parcels) if (p.fallow) ++n; return n;
}
static int countHerdSpecies(const AgriculturalLandscapeDesign& d, const std::string& species) {
    int n = 0; for (const auto& h : d.livestock) if (h.species == species) ++n; return n;
}
static bool hasParcelLayout(const AgriculturalLandscapeDesign& d, const std::string& sub) {
    for (const auto& p : d.parcels) if (p.layoutStyle.find(sub) != std::string::npos) return true;
    return false;
}
static int countResidentialBuildings(const AgriculturalLandscapeDesign& d) {
    int n = 0; for (const auto& b : d.buildings) if (b.generatedByResidential) ++n; return n;
}
static int countTerraceParcels(const AgriculturalLandscapeDesign& d) {
    int n = 0; for (const auto& p : d.parcels) if (p.terraced || p.terraceLevel > 0) ++n; return n;
}
static void reportErrors(const char* name, const AgriculturalLandscapeDesign& d) {
    if (d.validation.valid()) return;
    std::cerr << "Scenario " << name << " errors=" << d.validation.errorCount() << "\n";
    for (const auto& i : d.validation.issues)
        if (i.severity == ArchitecturalValidationIssue::Severity::Error)
            std::cerr << "  " << i.code << ": " << i.message << " [" << i.subject << "]\n";
}

int main() {
    HistoricalDatabase db;
    std::string err;
    CHECK(HistoricalDatabase::loadBuiltin(db, &err));

    // Extended historical database content (Prompt 6).
    CHECK(db.crops.size() >= 35);
    CHECK(db.agriculturalPractices.size() >= 22);
    CHECK(db.agriculturalSystems.size() >= 13);
    CHECK(db.findCrop("cabbage") != nullptr);
    CHECK(db.findCrop("alfalfa") != nullptr);
    CHECK(db.findCrop("lavender") != nullptr);
    CHECK(db.findCrop("meadow-hay") != nullptr);
    CHECK(db.findCrop("hemp") != nullptr);
    CHECK(db.findPractice("ard-ploughing") != nullptr);
    CHECK(db.findPractice("manual-cultivation") != nullptr);
    CHECK(db.findPractice("haymaking") != nullptr);
    CHECK(db.findPractice("grain-storage") != nullptr);
    CHECK(db.findPractice("grazing-pasture") != nullptr);
    CHECK(db.findAgriculturalSystem("portuguese-beira-mixed") != nullptr);
    const Crop* wheat = db.findCrop("wheat");
    CHECK(wheat != nullptr);
    if (wheat) {
        CHECK(!wheat->growthStages.empty());
        CHECK(!wheat->plantingDensity.empty());
        CHECK(wheat->rowSpacingMeters > 0.0f);
        CHECK(!wheat->rotationCompatibility.empty());
        CHECK(!wheat->cultivationTechniques.empty());
        CHECK(wheat->sowMonths.size() >= 2);
        CHECK(wheat->harvestMonths.size() >= 1);
    }
    const Crop* vine = db.findCrop("grapevine");
    CHECK(vine && vine->rowSpacingMeters > 0.0f && vine->plantSpacingMeters > 0.0f);
    const Crop* maize = db.findCrop("maize");
    CHECK(maize && maize->notBeforeYear == 1492);
    CHECK(!db.cropAvailableIn("maize", "england", 1250));
    CHECK(!db.cropAvailableIn("potato", "portugal-minho", 1700));
    CHECK(db.cropAvailableIn("cabbage", "england", 1300));
    CHECK(db.cropAvailableIn("alfalfa", "portugal-alentejo", 1500));

    auto make = [&](AgriculturalLandscapeConfig cfg) {
        AgriculturalLandscapeDesign d = AgricultureGenerator::generate(db, cfg, &err);
        reportErrors(cfg.tradition.c_str(), d);
        return d;
    };

    // 1) Historic Douro vineyard landscape.
    AgriculturalLandscapeConfig c1;
    c1.tradition = "douro"; c1.regionId = "portugal-douro";
    c1.periodId = "portuguese-baroque"; c1.year = 1800; c1.slopeDeg = 14.0f;
    c1.season = "autumn"; c1.seed = 601;
    auto douro = make(c1);
    CHECK(douro.validation.valid());
    CHECK(douro.terraceCount >= 3);
    CHECK(douro.terraceDrop > 0.5f);
    CHECK(hasParcelCrop(douro, "grapevine"));
    CHECK(countPlantings(douro, "grapevine") > 60);
    CHECK(hasParcelLayout(douro, "terraced"));
    CHECK(countTerraceParcels(douro) >= 4);
    CHECK(hasStructure(douro, AgriculturalStructure::Type::DryStoneTerrace));
    CHECK(hasBuilding(douro, AgriculturalBuilding::Type::WineCellar));
    CHECK(hasBuilding(douro, AgriculturalBuilding::Type::OlivePress));
    CHECK(hasBuilding(douro, AgriculturalBuilding::Type::EstateHouse));
    CHECK(countResidentialBuildings(douro) >= 1);
    CHECK(hasStructure(douro, AgriculturalStructure::Type::AccessTrack));
    CHECK(hasStructure(douro, AgriculturalStructure::Type::StoneWall));
    CHECK(douro.irrigation.size() >= 2);
    CHECK(!douro.livestock.empty());
    CHECK(douro.season == "autumn");
    CHECK(douro.resolvedYear == 1800);

    // 2) Traditional Minho mixed-farming landscape.
    AgriculturalLandscapeConfig c2;
    c2.tradition = "minho"; c2.regionId = "portugal-minho";
    c2.periodId = "portuguese-19c"; c2.year = 1850; c2.season = "summer"; c2.seed = 602;
    auto minho = make(c2);
    CHECK(minho.validation.valid());
    CHECK(hasParcelLayout(minho, "irregular"));
    CHECK(hasBuilding(minho, AgriculturalBuilding::Type::Espigueiro));
    CHECK(hasBuilding(minho, AgriculturalBuilding::Type::WaterMill));
    CHECK(hasBuilding(minho, AgriculturalBuilding::Type::Eira));
    CHECK(hasStructure(minho, AgriculturalStructure::Type::StoneWall));
    CHECK(hasParcelCrop(minho, "maize"));
    CHECK(countLayer(minho, AgriculturalPlanting::Layer::Vine) > 0);
    CHECK(countLayer(minho, AgriculturalPlanting::Layer::Tree) > 0);
    CHECK(countLayer(minho, AgriculturalPlanting::Layer::Pasture) > 0);
    CHECK(hasIrrigation(minho, IrrigationFeature::Type::WaterWheel));
    CHECK(!minho.livestock.empty());
    CHECK(minho.plantings.size() > 80);

    // 3) Trás-os-Montes olive/cereal terraced landscape.
    AgriculturalLandscapeConfig c3;
    c3.tradition = "tras-os-montes"; c3.regionId = "portugal-tras-os-montes";
    c3.periodId = "portuguese-19c"; c3.year = 1880; c3.slopeDeg = 10.0f;
    c3.season = "summer"; c3.seed = 603;
    auto tras = make(c3);
    CHECK(tras.validation.valid());
    CHECK(tras.terraceCount >= 3);
    CHECK(hasParcelCrop(tras, "olive"));
    CHECK(countPlantings(tras, "olive") > 8);
    CHECK(hasBuilding(tras, AgriculturalBuilding::Type::OlivePress));
    CHECK(hasBuilding(tras, AgriculturalBuilding::Type::Pombal));
    CHECK(hasStructure(tras, AgriculturalStructure::Type::DryStoneTerrace));
    CHECK(hasParcelLayout(tras, "terraced"));
    bool hasCereal = hasParcelCrop(tras, "wheat") || hasParcelCrop(tras, "rye") ||
                     hasParcelCrop(tras, "barley");
    CHECK(hasCereal);
    CHECK(!tras.livestock.empty());
    CHECK(hasIrrigation(tras, IrrigationFeature::Type::Well));

    // 4) Alentejo cereal/cork-oak montado landscape.
    AgriculturalLandscapeConfig c4;
    c4.tradition = "alentejo"; c4.regionId = "portugal-alentejo";
    c4.periodId = "portuguese-19c"; c4.year = 1850; c4.season = "summer"; c4.seed = 604;
    auto alentejo = make(c4);
    CHECK(alentejo.validation.valid());
    CHECK(hasParcelCrop(alentejo, "wheat") || hasParcelCrop(alentejo, "barley"));
    CHECK(countFallow(alentejo) >= 1);
    CHECK(hasParcelCrop(alentejo, "cork-oak") || hasParcelCrop(alentejo, "holm-oak"));
    CHECK(countPlantings(alentejo, "cork-oak") + countPlantings(alentejo, "holm-oak") > 0);
    CHECK(hasBuilding(alentejo, AgriculturalBuilding::Type::EstateHouse));
    CHECK(hasBuilding(alentejo, AgriculturalBuilding::Type::OlivePress));
    CHECK(hasBuilding(alentejo, AgriculturalBuilding::Type::Pombal));
    CHECK(hasBuilding(alentejo, AgriculturalBuilding::Type::Eira));
    CHECK(alentejo.livestock.size() >= 2);
    CHECK(hasIrrigation(alentejo, IrrigationFeature::Type::Cistern));
    CHECK(hasIrrigation(alentejo, IrrigationFeature::Type::Well));
    CHECK(hasParcelLayout(alentejo, "montado"));
    CHECK(alentejo.config.width > 100.0f);

    // 5) Algarve Mediterranean orchard.
    AgriculturalLandscapeConfig c5;
    c5.tradition = "algarve"; c5.regionId = "portugal-algarve";
    c5.periodId = "portuguese-19c"; c5.year = 1880; c5.slopeDeg = 6.0f;
    c5.season = "spring"; c5.seed = 605;
    auto algarve = make(c5);
    CHECK(algarve.validation.valid());
    CHECK(hasParcelCrop(algarve, "fig"));
    CHECK(countPlantings(algarve, "fig") > 0);
    bool hasOrchardTree = hasParcelCrop(algarve, "almond") || hasParcelCrop(algarve, "carob") ||
                          hasParcelCrop(algarve, "citrus-crop") || hasParcelCrop(algarve, "olive");
    CHECK(hasOrchardTree);
    CHECK(hasIrrigation(algarve, IrrigationFeature::Type::Acequia));
    CHECK(hasIrrigation(algarve, IrrigationFeature::Type::WaterWheel));
    CHECK(hasIrrigation(algarve, IrrigationFeature::Type::WaterTank));
    CHECK(hasStructure(algarve, AgriculturalStructure::Type::StoneWall));
    CHECK(algarve.terraceCount >= 2);
    bool anyIrrigated = false; for (const auto& p : algarve.parcels) if (p.irrigated) anyIrrigated = true;
    CHECK(anyIrrigated);
    CHECK(!algarve.livestock.empty());

    // 6) Historic Ribatejo agricultural estate.
    AgriculturalLandscapeConfig c6;
    c6.tradition = "ribatejo"; c6.regionId = "portugal-ribatejo";
    c6.periodId = "portuguese-19c"; c6.year = 1850; c6.season = "summer"; c6.seed = 606;
    auto ribatejo = make(c6);
    CHECK(ribatejo.validation.valid());
    CHECK(hasParcelLayout(ribatejo, "alluvial"));
    CHECK(hasParcelCrop(ribatejo, "wheat") || hasParcelCrop(ribatejo, "barley"));
    CHECK(hasParcelCrop(ribatejo, "grapevine"));
    CHECK(hasBuilding(ribatejo, AgriculturalBuilding::Type::EstateHouse));
    CHECK(hasBuilding(ribatejo, AgriculturalBuilding::Type::WineCellar));
    CHECK(hasBuilding(ribatejo, AgriculturalBuilding::Type::WaterMill));
    CHECK(hasBuilding(ribatejo, AgriculturalBuilding::Type::Eira));
    CHECK(hasIrrigation(ribatejo, IrrigationFeature::Type::Reservoir));
    CHECK(hasIrrigation(ribatejo, IrrigationFeature::Type::IrrigationChannel));
    CHECK(hasIrrigation(ribatejo, IrrigationFeature::Type::Acequia));
    bool anyIrr = false; for (const auto& p : ribatejo.parcels) if (p.irrigated) anyIrr = true;
    CHECK(anyIrr);
    CHECK(!ribatejo.livestock.empty());
    CHECK(ribatejo.config.width > 100.0f);

    // 7) Medieval northern European open-field system.
    AgriculturalLandscapeConfig c7;
    c7.tradition = "open-field"; c7.regionId = "england";
    c7.periodId = "high-middle-ages"; c7.year = 1250; c7.season = "summer"; c7.seed = 607;
    auto openField = make(c7);
    CHECK(openField.validation.valid());
    CHECK(hasParcelLayout(openField, "open-field"));
    CHECK(countFallow(openField) >= 2);
    std::set<int> groups;
    for (const auto& p : openField.parcels) if (p.rotationGroup > 0) groups.insert(p.rotationGroup);
    CHECK(groups.size() >= 3);
    CHECK(hasParcelCrop(openField, "wheat") || hasParcelCrop(openField, "rye"));
    CHECK(hasBuilding(openField, AgriculturalBuilding::Type::Barn));
    CHECK(hasBuilding(openField, AgriculturalBuilding::Type::Granary));
    CHECK(hasBuilding(openField, AgriculturalBuilding::Type::WindMill));
    CHECK(hasBuilding(openField, AgriculturalBuilding::Type::WaterMill));
    CHECK(!hasBuilding(openField, AgriculturalBuilding::Type::Espigueiro));
    CHECK(!openField.livestock.empty());
    CHECK(openField.livestock.size() >= 2);
    CHECK(!hasParcelCrop(openField, "maize"));
    CHECK(!hasParcelCrop(openField, "potato"));
    CHECK(!hasParcelCrop(openField, "tomato"));
    CHECK(countFallow(openField) > 0);
    // Open fields should not be fully enclosed by hedges/stone walls.
    CHECK(!hasStructure(openField, AgriculturalStructure::Type::Hedge));
    CHECK(hasStructure(openField, AgriculturalStructure::Type::BoundaryMarker));

    // 8) Roman Iberian agricultural estate.
    AgriculturalLandscapeConfig c8;
    c8.tradition = "roman-estate"; c8.regionId = "portugal";
    c8.periodId = "roman-empire"; c8.year = 150; c8.season = "summer"; c8.seed = 608;
    auto roman = make(c8);
    CHECK(roman.validation.valid());
    CHECK(hasBuilding(roman, AgriculturalBuilding::Type::VillaRustica));
    CHECK(countResidentialBuildings(roman) >= 1);
    CHECK(hasBuilding(roman, AgriculturalBuilding::Type::OlivePress));
    CHECK(hasBuilding(roman, AgriculturalBuilding::Type::WineCellar));
    CHECK(hasBuilding(roman, AgriculturalBuilding::Type::Granary));
    CHECK(hasBuilding(roman, AgriculturalBuilding::Type::Eira));
    CHECK(hasParcelCrop(roman, "wheat") || hasParcelCrop(roman, "barley"));
    CHECK(hasParcelCrop(roman, "grapevine"));
    CHECK(hasParcelCrop(roman, "olive"));
    CHECK(countTerraceParcels(roman) >= 2);
    CHECK(roman.terraceCount >= 2);
    CHECK(hasIrrigation(roman, IrrigationFeature::Type::Aqueduct));
    CHECK(hasIrrigation(roman, IrrigationFeature::Type::Cistern));
    CHECK(hasIrrigation(roman, IrrigationFeature::Type::Well));
    CHECK(roman.livestock.size() >= 2);
    CHECK(!hasParcelCrop(roman, "maize"));
    CHECK(!hasParcelCrop(roman, "potato"));
    CHECK(!hasParcelCrop(roman, "rice"));

    // 9) Traditional Portuguese farm complex.
    AgriculturalLandscapeConfig c9;
    c9.tradition = "portuguese-farm"; c9.regionId = "portugal-minho";
    c9.periodId = "portuguese-19c"; c9.year = 1850; c9.season = "summer"; c9.seed = 609;
    auto farm = make(c9);
    CHECK(farm.validation.valid());
    CHECK(hasBuilding(farm, AgriculturalBuilding::Type::Farmhouse));
    CHECK(hasBuilding(farm, AgriculturalBuilding::Type::Espigueiro));
    CHECK(hasBuilding(farm, AgriculturalBuilding::Type::Eira));
    CHECK(hasBuilding(farm, AgriculturalBuilding::Type::Barn));
    CHECK(hasBuilding(farm, AgriculturalBuilding::Type::Stable));
    CHECK(hasBuilding(farm, AgriculturalBuilding::Type::Granary));
    CHECK(hasParcelCrop(farm, "maize") || hasParcelCrop(farm, "rye") ||
          hasParcelCrop(farm, "wheat") || hasParcelCrop(farm, "cabbage"));
    CHECK(countLayer(farm, AgriculturalPlanting::Layer::Tree) > 0);
    CHECK(countLayer(farm, AgriculturalPlanting::Layer::Vine) > 0);
    CHECK(!farm.livestock.empty());
    CHECK(hasStructure(farm, AgriculturalStructure::Type::StoneWall));
    CHECK(hasStructure(farm, AgriculturalStructure::Type::AccessTrack));
    CHECK(farm.config.width < 60.0f);

    // Additional regional systems: Beira, Madeira, Azores, Islamic huerta, Mediterranean triad.
    AgriculturalLandscapeConfig cBeira;
    cBeira.tradition = "beira"; cBeira.regionId = "portugal-beira";
    cBeira.periodId = "portuguese-19c"; cBeira.year = 1850; cBeira.seed = 610;
    auto beira = make(cBeira);
    CHECK(beira.validation.valid());
    CHECK(beira.resolvedSystemId == "portuguese-beira-mixed");
    CHECK(hasParcelLayout(beira, "terraced"));
    CHECK(beira.terraceCount >= 2);
    CHECK(hasBuilding(beira, AgriculturalBuilding::Type::Espigueiro));
    CHECK(hasBuilding(beira, AgriculturalBuilding::Type::OlivePress));
    CHECK(hasParcelCrop(beira, "potato"));
    CHECK(beira.plantings.size() > 60);

    AgriculturalLandscapeConfig cMadeira;
    cMadeira.tradition = "madeira"; cMadeira.regionId = "portugal-madeira";
    cMadeira.periodId = "portuguese-baroque"; cMadeira.year = 1600;
    cMadeira.slopeDeg = 16.0f; cMadeira.seed = 611;
    auto madeira = make(cMadeira);
    CHECK(madeira.validation.valid());
    CHECK(madeira.terraceCount >= 4);
    CHECK(hasIrrigation(madeira, IrrigationFeature::Type::Levada));
    CHECK(hasParcelCrop(madeira, "sugar-cane"));
    CHECK(hasParcelCrop(madeira, "grapevine"));
    CHECK(!hasParcelCrop(madeira, "potato"));
    CHECK(hasBuilding(madeira, AgriculturalBuilding::Type::Mill));
    CHECK(hasBuilding(madeira, AgriculturalBuilding::Type::Eira));
    bool irrigatedMadeira = false;
    for (const auto& p : madeira.parcels) if (p.irrigated) irrigatedMadeira = true;
    CHECK(irrigatedMadeira);

    AgriculturalLandscapeConfig cAzores;
    cAzores.tradition = "azores"; cAzores.regionId = "portugal-azores";
    cAzores.periodId = "portuguese-19c"; cAzores.year = 1850; cAzores.seed = 612;
    auto azores = make(cAzores);
    CHECK(azores.validation.valid());
    CHECK(azores.resolvedSystemId == "azores-pasture-dairy");
    CHECK(azores.livestock.size() >= 3);
    CHECK(countHerdSpecies(azores, "dairy cattle") >= 1);
    CHECK(hasStructure(azores, AgriculturalStructure::Type::StoneWall));
    CHECK(hasBuilding(azores, AgriculturalBuilding::Type::Farmhouse));
    CHECK(hasBuilding(azores, AgriculturalBuilding::Type::Eira));
    CHECK(hasParcelLayout(azores, "pasture"));
    bool hasCultivated = false;
    for (const auto& p : azores.parcels) if (!p.pasture && !p.fallow && !p.cropId.empty()) hasCultivated = true;
    CHECK(hasCultivated);

    AgriculturalLandscapeConfig cHuerta;
    cHuerta.tradition = "huerta"; cHuerta.regionId = "al-andalus";
    cHuerta.periodId = "al-andalus"; cHuerta.year = 1100; cHuerta.seed = 613;
    auto huerta = make(cHuerta);
    CHECK(huerta.validation.valid());
    CHECK(hasIrrigation(huerta, IrrigationFeature::Type::Acequia));
    CHECK(hasIrrigation(huerta, IrrigationFeature::Type::WaterWheel));
    CHECK(hasParcelCrop(huerta, "rice") || hasParcelCrop(huerta, "wheat") ||
          hasParcelCrop(huerta, "fig"));
    CHECK(hasParcelLayout(huerta, "terraced"));
    bool anyHuertaIrr = false;
    for (const auto& p : huerta.parcels) if (!p.pasture && p.irrigated) anyHuertaIrr = true;
    CHECK(anyHuertaIrr);

    AgriculturalLandscapeConfig cMed;
    cMed.tradition = "mediterranean-triad"; cMed.regionId = "italy";
    cMed.periodId = "roman-empire"; cMed.year = 100; cMed.seed = 614;
    auto med = make(cMed);
    CHECK(med.validation.valid());
    CHECK(hasParcelCrop(med, "grapevine") || hasParcelCrop(med, "olive"));
    CHECK(!hasParcelCrop(med, "maize"));

    // Location-specific crop availability and introduction filtering.
    AgriculturalLandscapeConfig early;
    early.tradition = "minho"; early.regionId = "portugal-minho";
    early.periodId = "late-middle-ages"; early.year = 1400; early.seed = 620;
    auto earlyMinho = make(early);
    CHECK(earlyMinho.validation.valid());
    CHECK(!hasParcelCrop(earlyMinho, "maize"));
    CHECK(!hasParcelCrop(earlyMinho, "potato"));
    CHECK(countPlantings(earlyMinho, "maize") == 0);
    CHECK(hasParcelCrop(earlyMinho, "rye") || hasParcelCrop(earlyMinho, "wheat") ||
          hasParcelCrop(earlyMinho, "peas") || hasParcelCrop(earlyMinho, "cabbage"));
    AgriculturalLandscapeConfig requested = early;
    requested.year = 1400;
    requested.cropIds = {"maize", "rye"};
    auto reqMinho = make(requested);
    CHECK(reqMinho.validation.valid());
    CHECK(!hasParcelCrop(reqMinho, "maize"));
    CHECK(countPlantings(reqMinho, "maize") == 0);
    // Requested unavailable crop should be recorded as a warning.
    bool warned = false;
    for (const auto& i : reqMinho.validation.issues)
        if (i.code == "requested") warned = true;
    for (const auto& w : reqMinho.plan.warnings)
        if (w.find("maize") != std::string::npos) warned = true;
    CHECK(warned);

    // Seasonal representation: different seasons produce different stages/states.
    AgriculturalLandscapeConfig winter = c2;
    winter.season = "winter"; winter.growthMonth = 1; winter.seed = 621;
    auto winterMinho = make(winter);
    CHECK(winterMinho.validation.valid());
    CHECK(winterMinho.growthMonth == 1);
    CHECK(winterMinho.season == "winter");
    AgriculturalLandscapeConfig harvest = c2;
    harvest.season = "harvest"; harvest.growthMonth = 7; harvest.seed = 622;
    auto harvestMinho = make(harvest);
    CHECK(harvestMinho.validation.valid());
    CHECK(harvestMinho.growthMonth == 7);
    bool stageDiff = false;
    for (const auto& p : winterMinho.plantings) {
        for (const auto& q : harvestMinho.plantings)
            if (p.cropId == q.cropId && p.growthStage != q.growthStage) { stageDiff = true; break; }
        if (stageDiff) break;
    }
    CHECK(stageDiff);
    bool stateDiff = false;
    for (const auto& p : winterMinho.parcels) {
        for (const auto& q : harvestMinho.parcels)
            if (p.cropId == q.cropId && !p.cropId.empty() && p.seasonalState != q.seasonalState) {
                stateDiff = true; break;
            }
        if (stateDiff) break;
    }
    CHECK(stateDiff || winterMinho.growthMonth != harvestMinho.growthMonth);
    CHECK(!harvestMinho.season.empty());

    // Determinism and seed variation.
    AgriculturalLandscapeConfig det = c1;
    auto dA = AgricultureGenerator::generate(db, det, &err);
    auto dB = AgricultureGenerator::generate(db, det, &err);
    CHECK(dA.valid() && dB.valid());
    CHECK(dA.contentHash() == dB.contentHash());
    CHECK(dA.plan.primitiveCount() == dB.plan.primitiveCount());
    CHECK(dA.plantings.size() == dB.plantings.size());
    CHECK(dA.parcels.size() == dB.parcels.size());
    AgriculturalLandscapeConfig det2 = det; det2.seed = 602;
    auto dC = AgricultureGenerator::generate(db, det2, &err);
    CHECK(dC.valid());
    CHECK(dC.contentHash() != dA.contentHash());

    // Serialization round-trip.
    AgriculturalLandscapeDesign parsed;
    CHECK(parsed.fromJson(dA.toJson()));
    CHECK(parsed.profile.systemId == dA.profile.systemId);
    CHECK(parsed.parcels.size() == dA.parcels.size());
    CHECK(parsed.plantings.size() == dA.plantings.size());
    CHECK(parsed.irrigation.size() == dA.irrigation.size());
    CHECK(parsed.structures.size() == dA.structures.size());
    CHECK(parsed.buildings.size() == dA.buildings.size());
    CHECK(parsed.livestock.size() == dA.livestock.size());
    CHECK(parsed.plan.primitiveCount() == dA.plan.primitiveCount());
    CHECK(parsed.contentHash() == dA.contentHash());
    const std::string model = dA.serializeModelDocument();
    CHECK(model.find("vulkan-model") != std::string::npos);
    CHECK(model.size() > 2000);
    geojson::Value value;
    std::string parseErr;
    CHECK(geojson::parse(dA.serialize(), value, parseErr));
    CHECK(value.isObject());
    AgriculturalLandscapeConfig cfgRound;
    CHECK(cfgRound.fromJson(det.toJson()));
    CHECK(cfgRound.tradition == det.tradition);
    CHECK(cfgRound.seed == det.seed);
    CHECK(cfgRound.regionId == det.regionId);

    // Overrides: no buildings, no irrigation, no boundaries, detail levels, fixed dimensions.
    AgriculturalLandscapeConfig minimal = c2;
    minimal.includeFarmBuildings = false;
    minimal.irrigationEnabled = false;
    minimal.includeBoundaries = false;
    minimal.livestockEnabled = false;
    minimal.width = 60.0f; minimal.depth = 46.0f;
    minimal.seed = 630;
    auto minDesign = make(minimal);
    CHECK(minDesign.validation.valid());
    CHECK(minDesign.buildings.empty());
    CHECK(minDesign.irrigation.empty());
    CHECK(minDesign.livestock.empty());
    CHECK(minDesign.config.width == 60.0f);
    CHECK(minDesign.config.depth == 46.0f);
    AgriculturalLandscapeConfig hi = c4;
    hi.detailLevel = 2; hi.seed = 631;
    auto hiDesign = make(hi);
    CHECK(hiDesign.validation.valid());
    float maxTile = 0.0f;
    for (const auto& p : hiDesign.plan.primitives) maxTile = std::max(maxTile, p.tileSize);
    CHECK(maxTile <= 0.1601f);
    AgriculturalLandscapeConfig lo = c4;
    lo.detailLevel = 0; lo.seed = 631;
    auto loDesign = make(lo);
    CHECK(loDesign.validation.valid());
    bool coarse = false;
    for (const auto& p : loDesign.plan.primitives) if (p.tileSize >= 0.5f) coarse = true;
    CHECK(coarse);

    // Historical/spatial validation catches impossible crops and bad states.
    {
        AgriculturalLandscapeDesign bad = openField;
        FieldParcel impossible;
        impossible.id = "impossible-maize";
        impossible.cropId = "maize";
        impossible.layoutStyle = "open-field-strip";
        impossible.center = {0.0f, 0.0f, 0.0f};
        impossible.size = {8.0f, 0.18f, 4.0f};
        impossible.growthStage = "flowering";
        impossible.seasonalState = "growth";
        bad.parcels.push_back(impossible);
        auto report = AgricultureValidator::validate(&db, bad.config, bad.profile, bad, 1250);
        CHECK(!report.valid());
        bool cropError = false;
        for (const auto& i : report.issues)
            if (i.code == "crop-unavailable" || i.code == "crop-anachronism") cropError = true;
        CHECK(cropError);

        AgriculturalLandscapeDesign blocked = algarve;
        blocked.config.irrigationEnabled = false;
        auto report2 = AgricultureValidator::validate(&db, blocked.config, blocked.profile, blocked, 1880);
        CHECK(!report2.valid());
        bool irrError = false;
        for (const auto& i : report2.issues)
            if (i.code == "irrigated-without-water") irrError = true;
        CHECK(irrError);

        AgriculturalLandscapeDesign noPath = farm;
        noPath.structures.erase(std::remove_if(noPath.structures.begin(), noPath.structures.end(),
            [](const AgriculturalStructure& st) {
                return st.type == AgriculturalStructure::Type::Path ||
                       st.type == AgriculturalStructure::Type::AccessTrack;
            }), noPath.structures.end());
        auto report3 = AgricultureValidator::validate(&db, noPath.config, noPath.profile, noPath, 1850);
        CHECK(!report3.valid());
        bool pathError = false;
        for (const auto& i : report3.issues) if (i.code == "missing-access-path") pathError = true;
        CHECK(pathError);
    }

    // Lab recipe parsing and built-in scene asset.
    {
        AgricultureLabRecipe recipe;
        geojson::Value recipeJson;
        std::string parseErr2;
        CHECK(geojson::parse(R"({"entries":[{"tradition":"douro","regionId":"portugal-douro","year":1800,"seed":1}],"spacingMeters":12})", recipeJson, parseErr2));
        CHECK(recipe.fromJson(recipeJson));
        CHECK(recipe.valid());
        CHECK(recipe.entries.size() == 1);
        CHECK(recipe.entries[0].tradition == "douro");
        AgricultureLabRecipe badRecipe;
        geojson::Value emptyRecipe;
        CHECK(geojson::parse(R"({"entries":[]})", emptyRecipe, parseErr2));
        CHECK(!badRecipe.fromJson(emptyRecipe));
        AgricultureLabRecipe single;
        geojson::Value singleJson;
        CHECK(geojson::parse(R"({"tradition":"alentejo","regionId":"portugal-alentejo","year":1850,"seed":2})", singleJson, parseErr2));
        CHECK(single.fromJson(singleJson));
        CHECK(single.entries.size() == 1);
        // Read built-in lab scene asset.
        std::ifstream f("assets/scenes/agriculture-lab.vkscene");
        CHECK(f.good());
        std::stringstream ss; ss << f.rdbuf();
        geojson::Value sceneJson;
        CHECK(geojson::parse(ss.str(), sceneJson, parseErr2));
        const geojson::Value* cfgObj = sceneJson.find("sceneConfiguration");
        CHECK(cfgObj && cfgObj->isObject());
        if (cfgObj) {
            const geojson::Value* lab = cfgObj->find("agricultureLab");
            CHECK(lab && lab->isObject());
            if (lab) {
                AgricultureLabRecipe assetRecipe;
                CHECK(assetRecipe.fromJson(*lab));
                CHECK(assetRecipe.entries.size() == 9);
                CHECK(assetRecipe.includeGround);
                CHECK(assetRecipe.spacingMeters >= 2.0f);
            }
        }
        CHECK(AgriculturalStructure::Type::DryStoneTerrace ==
              agriculturalStructureTypeFromName("dry-stone-terrace"));
        CHECK(AgriculturalBuilding::Type::WineCellar ==
              agriculturalBuildingTypeFromName("wine-cellar"));
        CHECK(IrrigationFeature::Type::Levada == irrigationFeatureTypeFromName("levada"));
        CHECK(AgriculturalPlanting::Layer::Vine == agriculturalPlantingLayerFromName("vine"));
    }

    std::cout << "historical agriculture checks=" << gChecks
              << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
