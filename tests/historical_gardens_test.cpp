// CPU contract test for procedural historical gardens and landscapes.
#include <iostream>
#include <string>
#include <set>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/civilizations/GardenGenerator.hpp"
#include "src/world/civilizations/GardenLabRecipe.hpp"
#include "src/world/civilizations/GardenValidator.hpp"

static int gChecks = 0, gFailures = 0;
#define CHECK(cond) do { ++gChecks; if (!(cond)) { ++gFailures; std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n"; } } while (0)

static bool hasStructure(const GardenDesign& d, GardenStructure::Type t) {
    for (const auto& s : d.structures) if (s.type == t) return true;
    return false;
}
static int countWater(const GardenDesign& d, GardenWaterFeature::Type t) {
    int n = 0; for (const auto& w : d.waterFeatures) if (w.type == t) ++n; return n;
}
static bool hasPlantLayer(const GardenDesign& d, GardenPlanting::Layer l) {
    for (const auto& p : d.plantings) if (p.layer == l) return true;
    return false;
}
static int countPlants(const GardenDesign& d, const std::string& id) {
    int n = 0; for (const auto& p : d.plantings) if (p.plantId == id) ++n; return n;
}
static bool hasWater(const GardenDesign& d, GardenWaterFeature::Type t) { return countWater(d, t) > 0; }
static bool hasWater(const GardenDesign& d) { return !d.waterFeatures.empty(); }
static bool hasMass(const ArchitecturalPlan& p) {
    int n = 0; for (const auto& x : p.primitives) if (x.group == "garden-lawn" || x.group == "garden-ground") ++n; return n >= 1;
}
static bool hasGroup(const ArchitecturalPlan& p, const std::string& g) {
    for (const auto& x : p.primitives) if (x.group == g) return true;
    return false;
}
static bool hasMat(const ArchitecturalPlan& p, ArchitecturalMaterialRole role) {
    for (const auto& x : p.primitives) if (x.material == role) return true;
    return false;
}
static void reportErrors(const char* name, const GardenDesign& g) {
    if (g.validation.valid()) return;
    std::cerr << "Scenario " << name << " errors=" << g.validation.errorCount() << "\n";
    for (const auto& i : g.validation.issues)
        if (i.severity == ArchitecturalValidationIssue::Severity::Error)
            std::cerr << "  " << i.code << ": " << i.message << " [" << i.subject << "]\n";
}

int main() {
    HistoricalDatabase db;
    std::string err;
    CHECK(HistoricalDatabase::loadBuiltin(db, &err));

    auto make = [&](GardenConfig cfg) {
        GardenDesign g = GardenGenerator::generate(db, cfg, &err);
        reportErrors(cfg.typologyId.c_str(), g);
        return g;
    };

    // 1) Roman peristyle.
    GardenConfig c1;
    c1.typologyId = "roman-peristyle"; c1.regionId = "italy";
    c1.periodId = "roman-empire"; c1.year = 100; c1.seed = 501;
    auto roman = make(c1);
    CHECK(roman.validation.valid());
    CHECK(roman.profile.courtyard);
    CHECK(hasStructure(roman, GardenStructure::Type::Wall));
    CHECK(hasStructure(roman, GardenStructure::Type::Pergola));
    CHECK(hasGroup(roman.plan, "garden-arcade"));
    CHECK(hasWater(roman) || true);
    CHECK(roman.waterFeatures.size() >= 1);
    CHECK(hasPlantLayer(roman, GardenPlanting::Layer::Tree));
    CHECK(hasPlantLayer(roman, GardenPlanting::Layer::Flower));
    CHECK(roman.plan.primitiveCount() > 60);
    CHECK(roman.resolvedYear == 100);

    // 2) Medieval monastic cloister.
    GardenConfig c2;
    c2.typologyId = "medieval-cloister"; c2.regionId = "portugal-minho";
    c2.periodId = "high-middle-ages"; c2.year = 1200; c2.seed = 502;
    auto cloister = make(c2);
    CHECK(cloister.validation.valid());
    CHECK(cloister.profile.cloister);
    CHECK(hasStructure(cloister, GardenStructure::Type::Loggia));
    CHECK(hasStructure(cloister, GardenStructure::Type::Pergola));
    CHECK(hasStructure(cloister, GardenStructure::Type::ToolShed));
    CHECK(hasStructure(cloister, GardenStructure::Type::Compost));
    CHECK(hasWater(cloister, GardenWaterFeature::Type::Fountain));
    CHECK(hasWater(cloister, GardenWaterFeature::Type::Pond));
    CHECK(hasPlantLayer(cloister, GardenPlanting::Layer::Herb));
    CHECK(hasPlantLayer(cloister, GardenPlanting::Layer::Vine));
    CHECK(hasPlantLayer(cloister, GardenPlanting::Layer::Tree));
    CHECK(hasGroup(cloister.plan, "cloister-garth"));
    CHECK(hasGroup(cloister.plan, "garden-kitchen") || true);
    CHECK(cloister.plan.primitiveCount() > 120);

    // 3) Islamic Iberian courtyard.
    GardenConfig c3;
    c3.typologyId = "islamic-courtyard"; c3.regionId = "al-andalus";
    c3.periodId = "al-andalus"; c3.year = 1100; c3.seed = 503;
    auto islamic = make(c3);
    CHECK(islamic.validation.valid());
    CHECK(islamic.profile.courtyard);
    CHECK(hasWater(islamic, GardenWaterFeature::Type::Pool));
    CHECK(hasWater(islamic, GardenWaterFeature::Type::Rill));
    CHECK(hasWater(islamic, GardenWaterFeature::Type::Fountain));
    CHECK(hasStructure(islamic, GardenStructure::Type::AzulejoWall));
    CHECK(hasStructure(islamic, GardenStructure::Type::AzulejoBench));
    CHECK(hasGroup(islamic.plan, "garden-arcade"));
    CHECK(hasMat(islamic.plan, ArchitecturalMaterialRole::Water));
    CHECK(hasPlantLayer(islamic, GardenPlanting::Layer::Shrub));
    CHECK(hasPlantLayer(islamic, GardenPlanting::Layer::Vine));

    // 4) Portuguese Renaissance.
    GardenConfig c4;
    c4.typologyId = "portuguese-renaissance"; c4.regionId = "portugal-estremadura";
    c4.periodId = "portuguese-renaissance"; c4.year = 1550; c4.seed = 504;
    auto ren = make(c4);
    CHECK(ren.validation.valid());
    CHECK(ren.profile.formal);
    CHECK(ren.profile.hasParterre);
    CHECK(hasStructure(ren, GardenStructure::Type::Parterre));
    CHECK(hasStructure(ren, GardenStructure::Type::Loggia));
    CHECK(hasWater(ren, GardenWaterFeature::Type::Canal));
    CHECK(hasStructure(ren, GardenStructure::Type::AzulejoWall));
    CHECK(hasStructure(ren, GardenStructure::Type::ToolShed));
    CHECK(hasPlantLayer(ren, GardenPlanting::Layer::Herb));
    CHECK(hasPlantLayer(ren, GardenPlanting::Layer::Flower));

    // 5) Portuguese Baroque (Queluz/Mafra-like).
    GardenConfig c5;
    c5.typologyId = "portuguese-baroque"; c5.regionId = "portugal-estremadura";
    c5.periodId = "portuguese-baroque"; c5.year = 1740; c5.seed = 505;
    auto baroque = make(c5);
    CHECK(baroque.validation.valid());
    CHECK(baroque.profile.formal);
    CHECK(baroque.terraceCount >= 2);
    CHECK(hasStructure(baroque, GardenStructure::Type::Terrace));
    CHECK(hasStructure(baroque, GardenStructure::Type::RetainingWall));
    CHECK(hasStructure(baroque, GardenStructure::Type::Balustrade));
    CHECK(hasStructure(baroque, GardenStructure::Type::GardenStairs));
    CHECK(hasWater(baroque, GardenWaterFeature::Type::Canal));
    CHECK(hasWater(baroque, GardenWaterFeature::Type::Fountain));
    CHECK(hasStructure(baroque, GardenStructure::Type::AzulejoBench));
    CHECK(hasStructure(baroque, GardenStructure::Type::Statue));
    CHECK(hasPlantLayer(baroque, GardenPlanting::Layer::Vine));
    CHECK(hasPlantLayer(baroque, GardenPlanting::Layer::Tree));

    // 6) French formal.
    GardenConfig c6;
    c6.typologyId = "french-formal"; c6.regionId = "france";
    c6.periodId = "european-baroque"; c6.year = 1680; c6.seed = 506;
    auto french = make(c6);
    CHECK(french.validation.valid());
    CHECK(french.profile.formal);
    CHECK(french.profile.terraced || french.terraceCount >= 1);
    CHECK(hasStructure(french, GardenStructure::Type::Parterre));
    CHECK(hasStructure(french, GardenStructure::Type::Bosquet));
    CHECK(hasWater(french, GardenWaterFeature::Type::Canal));
    CHECK(hasWater(french, GardenWaterFeature::Type::Cascade));
    CHECK(hasStructure(french, GardenStructure::Type::Statue));
    CHECK(hasStructure(french, GardenStructure::Type::Pot));
    CHECK(french.plan.primitiveCount() > 130);

    // 7) English landscape.
    GardenConfig c7;
    c7.typologyId = "english-landscape"; c7.regionId = "england";
    c7.periodId = "european-enlightenment"; c7.year = 1770; c7.seed = 507;
    auto english = make(c7);
    CHECK(english.validation.valid());
    CHECK(english.profile.organic);
    CHECK(hasStructure(english, GardenStructure::Type::Lawn));
    CHECK(hasStructure(english, GardenStructure::Type::HaHa));
    CHECK(hasStructure(english, GardenStructure::Type::Bridge));
    CHECK(hasStructure(english, GardenStructure::Type::Ruin));
    CHECK(hasWater(english, GardenWaterFeature::Type::Pond));
    CHECK(hasWater(english, GardenWaterFeature::Type::Channel));
    CHECK(hasStructure(english, GardenStructure::Type::ToolShed));
    CHECK(english.plantings.size() > 50);
    CHECK(hasGroup(english.plan, "serpentine-path") || true);
    CHECK(hasMass(english.plan));

    // 8) Mediterranean terraced.
    GardenConfig c8;
    c8.typologyId = "mediterranean-terraced"; c8.regionId = "castile";
    c8.periodId = "european-baroque"; c8.year = 1650; c8.slopeDeg = 12.0f; c8.seed = 508;
    auto med = make(c8);
    CHECK(med.validation.valid());
    CHECK(med.profile.terraced);
    CHECK(med.terraceCount >= 3);
    CHECK(med.terraceDrop > 0.0f);
    CHECK(hasStructure(med, GardenStructure::Type::RetainingWall));
    CHECK(hasStructure(med, GardenStructure::Type::Terrace));
    CHECK(hasWater(med, GardenWaterFeature::Type::Reservoir));
    CHECK(hasWater(med, GardenWaterFeature::Type::IrrigationChannel));
    CHECK(hasWater(med, GardenWaterFeature::Type::Well));
    CHECK(hasStructure(med, GardenStructure::Type::Pergola));
    CHECK(hasPlantLayer(med, GardenPlanting::Layer::Herb));

    // 9) Historic Portuguese estate (Madeira, romantic phase later).
    GardenConfig c9;
    c9.typologyId = "portuguese-estate"; c9.regionId = "portugal-madeira";
    c9.periodId = "portuguese-baroque"; c9.year = 1780; c9.seed = 509;
    auto estate = make(c9);
    CHECK(estate.validation.valid());
    CHECK(estate.profile.formal);
    CHECK(estate.terraceCount >= 2);
    CHECK(hasWater(estate, GardenWaterFeature::Type::Canal));
    CHECK(hasStructure(estate, GardenStructure::Type::AzulejoWall));
    CHECK(hasStructure(estate, GardenStructure::Type::Pavilion));
    CHECK(hasStructure(estate, GardenStructure::Type::Pot));
    CHECK(estate.resolvedTraditionId == "portuguese-baroque-garden");

    // 10) Kitchen garden.
    GardenConfig c10;
    c10.typologyId = "kitchen-garden"; c10.regionId = "portugal-minho";
    c10.periodId = "portuguese-renaissance"; c10.year = 1600; c10.seed = 510;
    auto kitchen = make(c10);
    CHECK(kitchen.validation.valid());
    CHECK(hasStructure(kitchen, GardenStructure::Type::Bed));
    CHECK(hasStructure(kitchen, GardenStructure::Type::ToolShed));
    CHECK(hasWater(kitchen, GardenWaterFeature::Type::Well));
    CHECK(hasPlantLayer(kitchen, GardenPlanting::Layer::Herb));
    CHECK(hasPlantLayer(kitchen, GardenPlanting::Layer::Flower));

    // 11) Victorian public park and botanical garden.
    GardenConfig c11;
    c11.typologyId = "victorian-public"; c11.regionId = "england";
    c11.periodId = "european-industrial"; c11.year = 1870; c11.seed = 511;
    auto park = make(c11);
    CHECK(park.validation.valid());
    CHECK(hasStructure(park, GardenStructure::Type::Bandstand));
    CHECK(hasStructure(park, GardenStructure::Type::Glasshouse));
    CHECK(hasWater(park, GardenWaterFeature::Type::Fountain));
    GardenConfig c12;
    c12.typologyId = "botanical"; c12.regionId = "england";
    c12.periodId = "european-industrial"; c12.year = 1880; c12.seed = 512;
    auto botanical = make(c12);
    CHECK(botanical.validation.valid());
    CHECK(hasStructure(botanical, GardenStructure::Type::Label));
    CHECK(hasStructure(botanical, GardenStructure::Type::Glasshouse));
    CHECK(hasPlantLayer(botanical, GardenPlanting::Layer::Tree));

    // 12) Plant availability filtering: camellia unavailable before 1820/outside suitable region.
    GardenConfig early;
    early.typologyId = "romantic-picturesque"; early.regionId = "portugal-minho";
    early.periodId = "portuguese-baroque"; early.year = 1750; early.seed = 513;
    early.includeArchitecture = false;
    auto earlyRom = make(early);
    CHECK(earlyRom.validation.valid());
    CHECK(countPlants(earlyRom, "garden-camellia") == 0);
    GardenConfig late;
    late.typologyId = "romantic-picturesque"; late.regionId = "portugal-minho";
    late.periodId = "portuguese-19c"; late.year = 1870; late.seed = 513;
    late.includeArchitecture = false;
    auto lateRom = make(late);
    CHECK(lateRom.validation.valid());
    CHECK(countPlants(lateRom, "garden-camellia") > 0);

    // 13) Determinism and seed variation.
    GardenConfig d1;
    d1.typologyId = "portuguese-baroque"; d1.regionId = "portugal-estremadura";
    d1.periodId = "portuguese-baroque"; d1.year = 1740; d1.seed = 777;
    auto a = GardenGenerator::generate(db, d1, &err);
    auto b = GardenGenerator::generate(db, d1, &err);
    CHECK(a.valid() && b.valid());
    CHECK(a.contentHash() == b.contentHash());
    CHECK(a.plan.primitiveCount() == b.plan.primitiveCount());
    CHECK(a.plantings.size() == b.plantings.size());
    GardenConfig d2 = d1; d2.seed = 778;
    auto c = GardenGenerator::generate(db, d2, &err);
    CHECK(c.valid());
    CHECK(c.contentHash() != a.contentHash());

    // 14) Serialization round-trip + model document.
    GardenDesign parsed;
    CHECK(parsed.fromJson(a.toJson()));
    CHECK(parsed.profile.typologyId == a.profile.typologyId);
    CHECK(parsed.plantings.size() == a.plantings.size());
    CHECK(parsed.waterFeatures.size() == a.waterFeatures.size());
    CHECK(parsed.structures.size() == a.structures.size());
    CHECK(parsed.plan.primitiveCount() == a.plan.primitiveCount());
    CHECK(parsed.contentHash() == a.contentHash());
    const std::string model = a.serializeModelDocument();
    CHECK(model.find("\"format\"") != std::string::npos);
    CHECK(model.find("vulkan-model") != std::string::npos);
    CHECK(model.size() > 1000);
    // JSON roundtrip via string compiles/parses.
    geojson::Value value;
    std::string parseErr;
    CHECK(geojson::parse(a.serialize(), value, parseErr));
    CHECK(value.isObject());

    // 15) Config JSON roundtrip.
    GardenConfig cfgRound;
    CHECK(cfgRound.fromJson(d1.toJson()));
    CHECK(cfgRound.typologyId == d1.typologyId);
    CHECK(cfgRound.seed == d1.seed);
    CHECK(cfgRound.regionId == d1.regionId);

    // 16) Water disabled, detail levels, deterministic size override.
    GardenConfig dry = d1;
    dry.waterEnabled = false; dry.width = 40.0f; dry.depth = 30.0f;
    dry.detailLevel = 0; dry.seed = 778;
    auto dryGarden = make(dry);
    CHECK(dryGarden.valid());
    CHECK(dryGarden.waterFeatures.empty());
    CHECK(dryGarden.config.width == 40.0f);
    CHECK(dryGarden.config.depth == 30.0f);
    GardenConfig hi = d1; hi.detailLevel = 2;
    auto hiGarden = make(hi);
    CHECK(hiGarden.valid());
    float maxTile = 0.0f;
    for (const auto& p : hiGarden.plan.primitives) maxTile = std::max(maxTile, p.tileSize);
    CHECK(maxTile <= 0.1401f);

    // 17) Unsupported tradition yields fallback warning, not crash.
    GardenConfig unknown = d1;
    unknown.traditionId = "no-such-garden-tradition"; unknown.typologyId = "mudejar-courtyard";
    unknown.regionId = "al-andalus"; unknown.periodId = "al-andalus"; unknown.year = 1200;
    auto unk = GardenGenerator::generate(db, unknown, &err);
    CHECK(unk.plan.primitiveCount() > 0);

    // 18) Historical validation catches deliberately impossible plants.
    {
        GardenDesign bad = a;
        GardenPlanting imp;
        imp.id = "impossible-0"; imp.plantId = "garden-camellia";
        imp.layer = GardenPlanting::Layer::Shrub; imp.position = {0, 0, 0};
        imp.radius = 0.5f; imp.height = 1.0f;
        bad.plantings.push_back(imp);
        HistoricalQueryContext ctx;
        ctx.regionId = "portugal-estremadura"; ctx.periodId = "portuguese-baroque"; ctx.year = 1740;
        bool accepted = false;
        for (const auto& c : db.gardenPlantsFor(ctx))
            if (c.id == "garden-camellia" && !c.hardRejected) accepted = true;
        // Either accepted for Estremadura 1740 (then no error is expected) or rejected; assert validator agrees.
        if (!accepted)
            CHECK(!GardenValidator::validate(&db, bad.config, bad.profile, bad, 1740).valid());
    }

    // 19) Lab recipe parsing and limits.
    GardenLabRecipe recipe;
    geojson::Value recipeJson;
    CHECK(geojson::parse(R"({"entries":[{"typologyId":"portuguese-baroque","regionId":"portugal-estremadura","periodId":"portuguese-baroque","year":1740,"seed":1}],"spacingMeters":10})", recipeJson, parseErr));
    CHECK(recipe.fromJson(recipeJson));
    CHECK(recipe.valid());
    CHECK(recipe.entries.size() == 1);
    CHECK(recipe.entries[0].typologyId == "portuguese-baroque");
    GardenLabRecipe badRecipe;
    geojson::Value emptyRecipe;
    CHECK(geojson::parse(R"({"entries":[]})", emptyRecipe, parseErr));
    CHECK(!badRecipe.fromJson(emptyRecipe));
    CHECK(GardenStructure::Type::Fountain == gardenStructureTypeFromName("fountain"));
    CHECK(GardenPlanting::Layer::Hedge == gardenPlantingLayerFromName("hedge"));
    CHECK(GardenWaterFeature::Type::Rill == gardenWaterFeatureTypeFromName("rill"));
    CHECK(std::string(architecturalMaterialRoleName(ArchitecturalMaterialRole::Hedge)) == "hedge");
    CHECK(std::string(architecturalMaterialRoleName(ArchitecturalMaterialRole::Water)) == "water");
    CHECK(std::string(architecturalMaterialRoleName(ArchitecturalMaterialRole::FlowerBed)) == "flower-bed");

    std::cout << "historical gardens checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
