#include "src/world/civilizations/GardenStyleCatalog.hpp"

#include <algorithm>

std::vector<std::string> GardenStyleCatalog::supportedTypologies() {
    return {"roman-peristyle", "greek-courtyard", "medieval-cloister",
            "islamic-courtyard", "mudejar-courtyard", "portuguese-renaissance",
            "portuguese-baroque", "portuguese-estate", "italian-renaissance",
            "french-formal", "english-landscape", "romantic-picturesque",
            "victorian-public", "botanical", "mediterranean-terraced",
            "kitchen-garden"};
}
std::string GardenStyleCatalog::traditionForTypology(const std::string& t) {
    if (t == "roman-peristyle") return "roman-peristyle-garden";
    if (t == "greek-courtyard") return "greek-courtyard-garden";
    if (t == "medieval-cloister") return "medieval-monastic-garden";
    if (t == "islamic-courtyard") return "islamic-iberian-courtyard-garden";
    if (t == "mudejar-courtyard") return "mudejar-courtyard-garden";
    if (t == "portuguese-renaissance") return "portuguese-renaissance-garden";
    if (t == "portuguese-baroque") return "portuguese-baroque-garden";
    if (t == "portuguese-estate") return "portuguese-baroque-garden";
    if (t == "italian-renaissance") return "italian-renaissance-garden";
    if (t == "french-formal") return "french-formal-garden";
    if (t == "english-landscape") return "english-landscape-garden";
    if (t == "romantic-picturesque") return "portuguese-romantic-garden";
    if (t == "victorian-public") return "victorian-public-park";
    if (t == "botanical") return "botanical-garden";
    if (t == "mediterranean-terraced") return "mediterranean-terraced-garden";
    if (t == "kitchen-garden") return "kitchen-garden";
    return "portuguese-baroque-garden";
}

GardenLayoutProfile GardenStyleCatalog::resolve(const HistoricalDatabase& db,
                                                const GardenConfig& cfg) {
    GardenLayoutProfile p;
    p.typologyId = cfg.typologyId.empty() ? "portuguese-baroque" : cfg.typologyId;
    p.traditionId = cfg.traditionId.empty() ? traditionForTypology(p.typologyId)
                                            : cfg.traditionId;
    p.styleId = cfg.styleId;
    p.regionId = cfg.regionId.empty() ? "portugal-estremadura" : cfg.regionId;
    if (!cfg.cultureIds.empty()) {
        for (const auto& c : cfg.cultureIds) p.provenance.push_back("culture:" + c);
    }
    const GardenTradition* trad = db.findGardenTradition(p.traditionId);
    if (trad) {
        p.geometry = trad->geometry;
        p.enclosure = trad->enclosure;
        p.axes = trad->axes;
        p.symmetry = trad->symmetry;
        p.terrainAdaptation = trad->terrainAdaptation;
        p.waterRelationship = trad->waterRelationship;
        p.elementTypes = trad->elementTypes;
        p.plantingSystems = trad->plantingSystems;
        p.allowedPlantIds = trad->plantIds;
        p.provenance.push_back("gardenTradition:" + trad->id);
    } else {
        p.warnings.push_back("Unknown garden tradition '" + p.traditionId +
                             "'; using fallback layout");
        p.geometry = "geometric";
        p.allowedPlantIds = {"garden-box", "garden-rose", "garden-citrus", "garden-olive"};
    }
    const bool isCourtyard = p.typologyId == "roman-peristyle" ||
        p.typologyId == "greek-courtyard" ||
        p.typologyId == "islamic-courtyard" || p.typologyId == "mudejar-courtyard";
    const bool isCloister = p.typologyId == "medieval-cloister";
    const bool isFormal = p.typologyId == "portuguese-renaissance" ||
        p.typologyId == "portuguese-baroque" || p.typologyId == "portuguese-estate" ||
        p.typologyId == "italian-renaissance" || p.typologyId == "french-formal";
    const bool isOrganic = p.typologyId == "english-landscape" ||
        p.typologyId == "romantic-picturesque";
    const bool isTerraced = p.typologyId == "italian-renaissance" ||
        p.typologyId == "mediterranean-terraced" || p.typologyId == "portuguese-baroque" ||
        p.typologyId == "portuguese-estate" || p.typologyId == "portuguese-renaissance";
    const bool isPublic = p.typologyId == "victorian-public";
    const bool isBotanical = p.typologyId == "botanical";
    const bool isKitchen = p.typologyId == "kitchen-garden";
    p.courtyard = isCourtyard;
    p.cloister = isCloister;
    p.formal = isFormal;
    p.organic = isOrganic;
    p.terraced = isTerraced || cfg.slopeDeg > 5.0f;
    p.publicPark = isPublic;
    p.botanical = isBotanical;
    p.productive = isKitchen || isCloister || p.typologyId == "portuguese-estate" ||
                   p.typologyId == "portuguese-baroque" ||
                   p.typologyId == "portuguese-renaissance" ||
                   p.typologyId == "mediterranean-terraced";
    p.hasWaterCentre = isCourtyard || isCloister || isFormal || p.typologyId == "portuguese-estate";
    p.hasCanal = p.typologyId == "french-formal" || p.typologyId == "portuguese-baroque" ||
                 p.typologyId == "portuguese-estate" || p.typologyId == "italian-renaissance";
    p.hasArcade = p.typologyId == "roman-peristyle" || p.typologyId == "islamic-courtyard" ||
                  p.typologyId == "mudejar-courtyard" || p.typologyId == "medieval-cloister" ||
                  p.typologyId == "portuguese-renaissance";
    p.hasParterre = isFormal || p.typologyId == "mudejar-courtyard" ||
                    p.typologyId == "islamic-courtyard";
    p.hasGrove = isFormal || isOrganic || isBotanical || p.typologyId == "portuguese-renaissance" ||
                 p.typologyId == "portuguese-baroque" || p.typologyId == "portuguese-estate" ||
                 p.typologyId == "mediterranean-terraced";
    p.hasOrchard = p.productive || isCloister || p.typologyId == "portuguese-baroque" ||
                   p.typologyId == "portuguese-renaissance" ||
                   p.typologyId == "portuguese-estate" ||
                   p.typologyId == "mediterranean-terraced";
    p.includesKitchenGarden = isCloister || isKitchen || p.typologyId == "portuguese-estate" ||
                              p.typologyId == "portuguese-baroque" ||
                              p.typologyId == "portuguese-renaissance" ||
                              p.typologyId == "medieval-cloister";
    p.azulejoFeatures = p.typologyId == "portuguese-baroque" ||
                        p.typologyId == "portuguese-estate" ||
                        p.typologyId == "portuguese-renaissance" ||
                        p.typologyId == "mudejar-courtyard" ||
                        p.typologyId == "islamic-courtyard";
    p.rusticStone = p.typologyId == "mediterranean-terraced" ||
                    p.typologyId == "portuguese-estate" || isCloister;
    p.defaultTerraces = (isTerraced || cfg.slopeDeg > 5.0f) ? 3 : 1;
    if (p.typologyId == "portuguese-baroque" || p.typologyId == "portuguese-estate")
        p.defaultTerraces = std::max(2, p.defaultTerraces);
    if (cfg.slopeDeg > 10.0f) p.defaultTerraces = std::max(3, p.defaultTerraces);
    p.targetPlantDensity = cfg.plantingDensity;

    // Size ranges per typology.
    auto setSize = [&](float wMin, float wMax, float dMin, float dMax) {
        p.widthMin = wMin; p.widthMax = wMax; p.depthMin = dMin; p.depthMax = dMax;
    };
    if (p.typologyId == "french-formal") setSize(95.0f, 140.0f, 70.0f, 100.0f);
    else if (p.typologyId == "english-landscape") setSize(130.0f, 190.0f, 90.0f, 140.0f);
    else if (p.typologyId == "victorian-public") setSize(75.0f, 110.0f, 55.0f, 80.0f);
    else if (p.typologyId == "botanical") setSize(55.0f, 80.0f, 45.0f, 65.0f);
    else if (p.typologyId == "italian-renaissance") setSize(45.0f, 65.0f, 32.0f, 48.0f);
    else if (p.typologyId == "romantic-picturesque") setSize(45.0f, 70.0f, 35.0f, 55.0f);
    else if (p.typologyId == "portuguese-baroque" || p.typologyId == "portuguese-estate")
        setSize(36.0f, 55.0f, 28.0f, 42.0f);
    else if (p.typologyId == "portuguese-renaissance") setSize(24.0f, 36.0f, 18.0f, 28.0f);
    else if (p.typologyId == "medieval-cloister") setSize(26.0f, 36.0f, 26.0f, 36.0f);
    else if (p.typologyId == "mediterranean-terraced") setSize(32.0f, 48.0f, 22.0f, 34.0f);
    else if (p.typologyId == "kitchen-garden") setSize(18.0f, 28.0f, 14.0f, 22.0f);
    else if (p.typologyId == "roman-peristyle") setSize(15.0f, 22.0f, 12.0f, 18.0f);
    else setSize(10.0f, 16.0f, 8.0f, 14.0f);

    if (p.typologyId == "portuguese-estate" && cfg.year > 1820) {
        p.traditionId = "portuguese-romantic-garden";
        p.geometry = "organic/picturesque";
        p.provenance.push_back("estate:romantic-phase");
    }
    // Validate tradition availability at region/year; warning on mismatch.
    HistoricalQueryContext ctx;
    ctx.regionId = p.regionId; ctx.periodId = cfg.periodId; ctx.year = cfg.year;
    ctx.cultureIds = cfg.cultureIds;
    bool found = false;
    for (const auto& c : db.gardenTraditionsFor(ctx)) {
        if (c.id == p.traditionId) {
            found = true;
            if (c.hardRejected) {
                p.warnings.push_back("Garden tradition not documented for region/year: " + c.reason);
            }
            break;
        }
    }
    if (!found && !p.traditionId.empty())
        p.warnings.push_back("Garden tradition '" + p.traditionId + "' not found in database");
    return p;
}
