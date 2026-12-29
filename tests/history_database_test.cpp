// CPU contract test for the Vulkan-free European historical database.
#include <cmath>
#include <iostream>
#include <string>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

static int gChecks = 0;
static int gFailures = 0;

#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static const HistoricalCompatibility* findCompat(
    const std::vector<HistoricalCompatibility>& list, const std::string& id) {
    for (const auto& c : list) if (c.id == id) return &c;
    return nullptr;
}

static bool accepted(const std::vector<HistoricalCompatibility>& list,
                     const std::string& id) {
    const auto* c = findCompat(list, id);
    return c && !c->hardRejected;
}

int main() {
    HistoricalDatabase db;
    std::string error;
    CHECK(HistoricalDatabase::loadBuiltin(db, &error));
    if (!error.empty()) std::cerr << "load error: " << error << "\n";
    CHECK(db.databaseId == "europe-core-v1");
    CHECK(db.regions.size() >= 30);
    CHECK(db.styles.size() >= 30);
    CHECK(db.crops.size() >= 35);
    CHECK(db.agriculturalPractices.size() >= 22);
    CHECK(db.agriculturalSystems.size() >= 13);
    CHECK(db.examples.size() >= 80);
    CHECK(db.findCrop("alfalfa") != nullptr);
    CHECK(db.findCrop("meadow-hay") != nullptr);
    CHECK(db.findCrop("lavender") != nullptr);
    CHECK(db.findCrop("cabbage") != nullptr);
    CHECK(db.findCrop("hemp") != nullptr);
    CHECK(db.findPractice("ard-ploughing") != nullptr);
    CHECK(db.findPractice("haymaking") != nullptr);
    CHECK(db.findPractice("grain-storage") != nullptr);
    CHECK(db.findPractice("grazing-pasture") != nullptr);
    CHECK(db.findAgriculturalSystem("portuguese-beira-mixed") != nullptr);
    if (const Crop* wheat = db.findCrop("wheat")) {
        CHECK(!wheat->growthStages.empty());
        CHECK(!wheat->plantingDensity.empty());
        CHECK(wheat->rowSpacingMeters > 0.0f && wheat->plantSpacingMeters > 0.0f);
        CHECK(!wheat->rotationCompatibility.empty());
        CHECK(!wheat->cultivationTechniques.empty());
    }
    {
        HistoricalQueryContext cab; cab.regionId="england"; cab.year=1300;
        CHECK(accepted(db.cropsFor(cab), "cabbage"));
        CHECK(accepted(db.cropsFor(cab), "meadow-hay"));
        CHECK(!accepted(db.cropsFor(cab), "maize"));
        HistoricalQueryContext afl; afl.regionId="portugal-alentejo"; afl.year=1700;
        CHECK(accepted(db.cropsFor(afl), "alfalfa"));
    }
    CHECK(db.validate(&error));
    CHECK(db.contentHash() != 0);

    // Serialization round-trip.
    const std::string json = db.serialize();
    HistoricalDatabase parsed;
    const geojson::Value parsedJson = documentJsonParseOrNull(json);
    CHECK(parsed.fromJson(parsedJson, &error));
    CHECK(parsed.contentHash() == db.contentHash());
    CHECK(parsed.styles.size() == db.styles.size());

    // Region hierarchy matching.
    CHECK(db.regionMatches("europe", "portugal-minho"));
    CHECK(db.regionMatches("portugal", "portugal-minho"));
    CHECK(db.regionMatches("portugal-minho", "portugal"));
    CHECK(!db.regionMatches("portugal-alentejo", "portugal-minho"));
    CHECK(db.regionMatches("mediterranean", "italy"));

    HistoricalQueryContext ctx;
    // 1) Medieval Portuguese rural settlement (Minho, 1300).
    ctx = {}; ctx.regionId = "portugal-minho"; ctx.year = 1300;
    CHECK(accepted(db.stylesFor(ctx), "portuguese-romanesque"));
    CHECK(accepted(db.materialsFor(ctx), "granite"));
    CHECK(accepted(db.materialsFor(ctx), "thatch"));
    CHECK(!accepted(db.materialsFor(ctx), "corrugated-iron"));
    CHECK(accepted(db.cropsFor(ctx), "wheat"));
    CHECK(accepted(db.cropsFor(ctx), "rye"));
    CHECK(accepted(db.cropsFor(ctx), "olive"));
    CHECK(accepted(db.cropsFor(ctx), "grapevine"));
    CHECK(!accepted(db.cropsFor(ctx), "maize"));
    CHECK(!accepted(db.cropsFor(ctx), "potato"));
    CHECK(!accepted(db.cropsFor(ctx), "tea"));
    CHECK(accepted(db.typologiesFor(ctx), "farmhouse"));
    CHECK(accepted(db.typologiesFor(ctx), "casa-de-sobrado"));
    CHECK(accepted(db.typologiesFor(ctx), "espigueiro"));
    CHECK(!db.cropAvailableIn("maize", "portugal-minho", 1300));
    CHECK(!db.cropAvailableIn("maize", "portugal-minho", 1490));
    CHECK(db.cropAvailableIn("maize", "portugal-minho", 1600));
    CHECK(!db.cropAvailableIn("potato", "europe", 1700));
    CHECK(db.cropAvailableIn("potato", "europe", 1800));
    // Transition overlap at 1200: both Romanesque and Cistercian/early Gothic.
    ctx = {}; ctx.regionId = "portugal"; ctx.year = 1200;
    CHECK(accepted(db.stylesFor(ctx), "portuguese-romanesque"));
    CHECK(accepted(db.stylesFor(ctx), "cistercian-gothic"));
    CHECK(accepted(db.transitionsAt("portugal", 1200), "portuguese-romanesque"));

    // 2) Portuguese Manueline religious building (1510).
    ctx = {}; ctx.regionId = "portugal-estremadura"; ctx.year = 1510;
    CHECK(accepted(db.stylesFor(ctx), "portuguese-manueline"));
    CHECK(accepted(db.materialsFor(ctx), "azulejo"));
    CHECK(accepted(db.techniquesFor(ctx), "azulejo-cladding"));
    CHECK(accepted(db.typologiesFor(ctx), "monastery"));
    ctx.styleId = "portuguese-manueline"; ctx.typologyId = "monastery";
    CHECK(accepted(db.typologiesFor(ctx), "monastery"));
    CHECK(accepted(db.examplesFor({[](){ HistoricalQueryContext c; c.regionId="portugal-estremadura"; c.year=1510; c.styleId="portuguese-manueline"; c.typologyId="monastery"; return c; }()}), "jerónimos-monastery"));

    // 3) Roman settlement in Iberia (100 CE).
    ctx = {}; ctx.regionId = "iberia"; ctx.year = 100;
    CHECK(accepted(db.stylesFor(ctx), "roman-classical"));
    CHECK(accepted(db.culturesFor(ctx), "roman"));
    CHECK(accepted(db.materialsFor(ctx), "concrete"));
    CHECK(accepted(db.techniquesFor(ctx), "opus-caementicium"));
    CHECK(accepted(db.typologiesFor(ctx), "domus"));
    CHECK(accepted(db.typologiesFor(ctx), "villa-rustica"));
    CHECK(accepted(db.cropsFor(ctx), "wheat"));
    CHECK(accepted(db.cropsFor(ctx), "olive"));
    CHECK(!accepted(db.cropsFor(ctx), "maize"));
    CHECK(!accepted(db.cropsFor(ctx), "rice"));
    CHECK(accepted(db.agriculturalSystemsFor(ctx), "roman-villa-estate"));
    CHECK(accepted(db.gardenTraditionsFor(ctx), "roman-peristyle-garden"));
    ctx.regionId = "portugal"; ctx.year = 100;
    CHECK(accepted(db.examplesFor(ctx), "conimbriga"));
    CHECK(accepted(db.agriculturalSystemsFor(ctx), "roman-villa-estate"));

    // 4) Islamic-influenced Iberian garden (Andalusia, 1300).
    ctx = {}; ctx.regionId = "andalusia"; ctx.year = 1300;
    CHECK(accepted(db.gardenTraditionsFor(ctx), "islamic-iberian-courtyard-garden"));
    CHECK(accepted(db.gardenTraditionsFor(ctx), "mudejar-courtyard-garden"));
    CHECK(accepted(db.gardenPlantsFor(ctx), "garden-citrus"));
    CHECK(accepted(db.gardenPlantsFor(ctx), "garden-myrtle"));
    CHECK(accepted(db.gardenPlantsFor(ctx), "garden-palm"));
    CHECK(!accepted(db.gardenPlantsFor(ctx), "garden-camellia"));
    CHECK(accepted(db.agriculturalSystemsFor(ctx), "islamic-huerta"));
    CHECK(accepted(db.cropsFor(ctx), "rice"));
    CHECK(!accepted(db.cropsFor(ctx), "maize"));
    CHECK(accepted(db.materialsFor(ctx), "azulejo"));
    CHECK(accepted(db.typologiesFor(ctx), "mosque"));
    CHECK(accepted(db.stylesFor(ctx), "islamic-iberian"));
    CHECK(accepted(db.examplesFor(ctx), "alhambra-generalife"));
    ctx.year = 900;
    CHECK(accepted(db.examplesFor(ctx), "cordoba-mosque"));

    // 5) Northern European medieval village (England, 1250).
    ctx = {}; ctx.regionId = "england"; ctx.year = 1250;
    CHECK(accepted(db.agriculturalSystemsFor(ctx), "northern-open-field"));
    CHECK(accepted(db.stylesFor(ctx), "gothic"));
    CHECK(accepted(db.typologiesFor(ctx), "parish-church"));
    CHECK(accepted(db.typologiesFor(ctx), "barn"));
    CHECK(accepted(db.materialsFor(ctx), "timber"));
    CHECK(accepted(db.techniquesFor(ctx), "half-timbering"));
    CHECK(accepted(db.cropsFor(ctx), "rye"));
    CHECK(accepted(db.cropsFor(ctx), "oats"));
    CHECK(accepted(db.cropsFor(ctx), "barley"));
    CHECK(!accepted(db.cropsFor(ctx), "maize"));
    CHECK(!accepted(db.cropsFor(ctx), "potato"));
    ctx.year = 1100;
    CHECK(accepted(db.examplesFor(ctx), "durham-cathedral"));
    ctx.year = 1250;
    CHECK(accepted(db.examplesFor(ctx), "wharram-percy"));

    // 6) Renaissance European garden (France, 1650).
    ctx = {}; ctx.regionId = "france"; ctx.year = 1700;
    CHECK(accepted(db.gardenTraditionsFor(ctx), "french-formal-garden"));
    CHECK(!accepted(db.gardenTraditionsFor(ctx), "english-landscape-garden"));
    CHECK(accepted(db.gardenPlantsFor(ctx), "garden-box"));
    CHECK(accepted(db.gardenPlantsFor(ctx), "garden-citrus"));
    CHECK(accepted(db.gardenPlantsFor(ctx), "garden-cypress"));
    CHECK(!accepted(db.gardenPlantsFor(ctx), "garden-camellia"));
    CHECK(!accepted(db.cropsFor(ctx), "potato"));
    CHECK(accepted(db.stylesFor(ctx), "baroque"));
    CHECK(!accepted(db.stylesFor(ctx), "italian-renaissance"));
    CHECK(accepted(db.examplesFor(ctx), "versailles-gardens"));
    CHECK(accepted(db.examplesFor(ctx), "versailles-palace"));

    // 7) Agricultural landscape with historically appropriate crops (Douro 1800).
    ctx = {}; ctx.regionId = "portugal-douro"; ctx.year = 1800;
    CHECK(accepted(db.agriculturalSystemsFor(ctx), "portuguese-douro-vineyard"));
    CHECK(accepted(db.cropsFor(ctx), "grapevine"));
    CHECK(accepted(db.cropsFor(ctx), "olive"));
    CHECK(accepted(db.cropsFor(ctx), "maize"));
    CHECK(!accepted(db.cropsFor(ctx), "tea"));
    CHECK(accepted(db.practicesFor(ctx), "vineyard-terracing"));
    CHECK(accepted(db.typologiesFor(ctx), "quinta"));
    CHECK(accepted(db.techniquesFor(ctx), "dry-stone"));
    CHECK(accepted(db.materialsFor(ctx), "schist"));
    ctx = {}; ctx.regionId = "portugal-alentejo"; ctx.year = 1850;
    CHECK(accepted(db.agriculturalSystemsFor(ctx), "portuguese-alentejo-montado-cereal"));
    CHECK(accepted(db.cropsFor(ctx), "cork-oak"));
    CHECK(accepted(db.cropsFor(ctx), "holm-oak"));
    CHECK(accepted(db.cropsFor(ctx), "wheat"));
    CHECK(accepted(db.typologiesFor(ctx), "monte"));
    ctx = {}; ctx.regionId = "portugal-algarve"; ctx.year = 1850;
    CHECK(accepted(db.agriculturalSystemsFor(ctx), "portuguese-algarve-orchard"));
    CHECK(accepted(db.cropsFor(ctx), "almond"));
    CHECK(accepted(db.cropsFor(ctx), "carob"));
    CHECK(accepted(db.cropsFor(ctx), "fig"));
    CHECK(accepted(db.cropsFor(ctx), "citrus-crop"));
    CHECK(accepted(db.typologiesFor(ctx), "casa-algarvia"));
    ctx = {}; ctx.regionId = "portugal-madeira"; ctx.year = 1600;
    CHECK(accepted(db.cropsFor(ctx), "sugar-cane"));
    CHECK(accepted(db.agriculturalSystemsFor(ctx), "madeira-terraced-irrigation"));
    CHECK(accepted(db.typologiesFor(ctx), "palheiro"));
    CHECK(accepted(db.materialsFor(ctx), "basalt-volcanic"));
    ctx = {}; ctx.regionId = "portugal-azores"; ctx.year = 1900;
    CHECK(accepted(db.cropsFor(ctx), "tea"));
    CHECK(accepted(db.agriculturalSystemsFor(ctx), "azores-pasture-dairy"));

    // Cultural influences and style typology links.
    ctx = {}; ctx.regionId = "italy"; ctx.year = 1568;
    auto infl = db.influencesFor("roman", ctx);
    CHECK(accepted(infl, "italian-renaissance-culture"));
    CHECK(accepted(db.culturesFor(ctx), "italian-renaissance-culture"));
    CHECK(accepted(db.examplesFor(ctx), "villa-rotonda"));

    // Validation rejects contradictory/invalid data.
    HistoricalDatabase bad = db;
    bad.regions.push_back(bad.regions.front());
    error.clear();
    CHECK(!bad.validate(&error));
    HistoricalDatabase bad2 = db;
    bad2.crops.back().availability.front().dateRange.fromYear = 1600;
    bad2.crops.back().notBeforeYear = 1492;
    error.clear();
    CHECK(!bad2.validate(&error));
    HistoricalDatabase bad3 = db;
    bad3.styles.front().regionIds.push_back("no-such-region");
    error.clear();
    CHECK(!bad3.validate(&error));
    HistoricalDatabase bad4 = db;

    bad4.examples.front().styleIds.push_back("no-such-style");
    error.clear();
    CHECK(!bad4.validate(&error));

    if (gFailures == 0) {
        std::cout << "history_database_test: " << gChecks << " checks, 0 failures\n";
        return 0;
    }
    std::cerr << "history_database_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return 1;
}
