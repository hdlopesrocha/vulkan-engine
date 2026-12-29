#include "src/world/civilizations/AgriculturalSystemCatalog.hpp"

#include <algorithm>
#include <cctype>

namespace {
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
bool contains(const std::string& text, const char* needle) {
    return text.find(needle) != std::string::npos;
}
}  // namespace

std::vector<std::string> AgriculturalSystemCatalog::supportedSystems() {
    return {"portuguese-douro-vineyard", "portuguese-minho-mixed", "portuguese-beira-mixed",
            "portuguese-tras-os-montes-olive-cereal", "portuguese-alentejo-montado-cereal",
            "portuguese-algarve-orchard", "portuguese-ribatejo-estate",
            "madeira-terraced-irrigation", "azores-pasture-dairy", "northern-open-field",
            "roman-villa-estate", "islamic-huerta", "mediterranean-triad"};
}
std::vector<std::string> AgriculturalSystemCatalog::aliases() {
    return {"douro", "minho", "beira", "tras-os-montes", "alentejo", "algarve",
            "ribatejo", "madeira", "azores", "open-field", "medieval-open-field",
            "roman-estate", "roman-iberian-estate", "portuguese-farm", "huerta",
            "mediterranean-triad"};
}
std::string AgriculturalSystemCatalog::systemForAlias(const std::string& alias) {
    const std::string a = lower(alias);
    if (a == "douro" || a == "portugal-douro" || a == "portuguese-douro-vineyard")
        return "portuguese-douro-vineyard";
    if (a == "minho" || a == "portugal-minho" || a == "portuguese-minho-mixed")
        return "portuguese-minho-mixed";
    if (a == "beira" || a == "portugal-beira" || a == "portuguese-beira-mixed")
        return "portuguese-beira-mixed";
    if (a == "tras-os-montes" || a == "tras_os_montes" || a == "portugal-tras-os-montes" ||
        a == "portuguese-tras-os-montes-olive-cereal")
        return "portuguese-tras-os-montes-olive-cereal";
    if (a == "alentejo" || a == "portugal-alentejo" || a == "montado" ||
        a == "portuguese-alentejo-montado-cereal")
        return "portuguese-alentejo-montado-cereal";
    if (a == "algarve" || a == "portugal-algarve" || a == "portuguese-algarve-orchard")
        return "portuguese-algarve-orchard";
    if (a == "ribatejo" || a == "portugal-ribatejo" || a == "portuguese-ribatejo-estate")
        return "portuguese-ribatejo-estate";
    if (a == "madeira" || a == "portugal-madeira" || a == "madeira-terraced-irrigation")
        return "madeira-terraced-irrigation";
    if (a == "azores" || a == "portugal-azores" || a == "azores-pasture-dairy")
        return "azores-pasture-dairy";
    if (a == "open-field" || a == "medieval-open-field" || a == "northern-open-field" ||
        a == "medieval")
        return "northern-open-field";
    if (a == "roman-estate" || a == "roman-iberian-estate" || a == "roman-villa-estate" ||
        a == "roman")
        return "roman-villa-estate";
    if (a == "huerta" || a == "islamic-huerta" || a == "islamic")
        return "islamic-huerta";
    if (a == "portuguese-farm" || a == "traditional-farm" || a == "farm-complex") {
        // Traditional farm complex uses the Minho/Beira mixed grammar; region
        // resolution selects the closest documented system.
        return "portuguese-minho-mixed";
    }
    if (a == "mediterranean-triad" || a == "mediterranean")
        return "mediterranean-triad";
    return "portuguese-douro-vineyard";
}
std::string AgriculturalSystemCatalog::systemForRegion(const std::string& regionId) {
    const std::string r = lower(regionId);
    if (r == "portugal-douro" || r == "douro") return "portuguese-douro-vineyard";
    if (r == "portugal-minho" || r == "minho") return "portuguese-minho-mixed";
    if (r == "portugal-beira" || r == "beira") return "portuguese-beira-mixed";
    if (r == "portugal-tras-os-montes" || r == "tras-os-montes")
        return "portuguese-tras-os-montes-olive-cereal";
    if (r == "portugal-alentejo" || r == "alentejo")
        return "portuguese-alentejo-montado-cereal";
    if (r == "portugal-algarve" || r == "algarve") return "portuguese-algarve-orchard";
    if (r == "portugal-ribatejo" || r == "ribatejo") return "portuguese-ribatejo-estate";
    if (r == "portugal-madeira" || r == "madeira") return "madeira-terraced-irrigation";
    if (r == "portugal-azores" || r == "azores") return "azores-pasture-dairy";
    if (r == "england" || r == "france" || r == "flanders-low-countries" ||
        r == "germany-central-europe" || r == "scandinavia" || r == "british-isles")
        return "northern-open-field";
    if (r == "al-andalus" || r == "gharb-al-andalus") return "islamic-huerta";
    if (r == "lusitania" || r == "italy" || r == "greece") return "roman-villa-estate";
    if (r == "portugal" || r == "iberia" || r == "europe" || r == "mediterranean")
        return "mediterranean-triad";
    return "mediterranean-triad";
}

AgriculturalProfile AgriculturalSystemCatalog::resolve(const HistoricalDatabase& db,
                                                       const AgriculturalLandscapeConfig& cfg) {
    AgriculturalProfile p;
    p.regionId = cfg.regionId.empty() ? "portugal-douro" : cfg.regionId;
    std::string systemId = cfg.systemId;
    if (systemId.empty() && !cfg.tradition.empty()) systemId = systemForAlias(cfg.tradition);
    if (systemId.empty()) systemId = systemForRegion(p.regionId);
    p.systemId = systemId;
    p.cultureIds = cfg.cultureIds;

    HistoricalQueryContext ctx;
    ctx.regionId = p.regionId;
    ctx.periodId = cfg.periodId;
    ctx.year = cfg.year;
    ctx.cultureIds = cfg.cultureIds;
    const AgriculturalSystem* sys = db.findAgriculturalSystem(systemId);
    bool verified = false;
    if (sys) {
        p.systemName = sys->name;
        p.cropIds = sys->cropIds;
        p.practiceIds = sys->practiceIds;
        p.rotationPatterns = sys->rotationPatterns;
        p.fieldLayouts = sys->fieldLayouts;
        p.irrigationMethods = sys->irrigationMethods;
        p.livestockSpecies = sys->livestock;
        p.ruralTypologyIds = sys->ruralTypologyIds;
        p.provenance.push_back("agriculturalSystem:" + sys->id);
        if (!sys->cultureIds.empty()) p.cultureIds = sys->cultureIds;
        for (const auto& c : db.agriculturalSystemsFor(ctx)) {
            if (c.id == sys->id) {
                verified = !c.hardRejected;
                p.provenance.push_back("system-compatibility:" + c.reason);
                if (c.hardRejected)
                    p.warnings.push_back("Agricultural system outside documented region/year window: " +
                                         c.reason);
                break;
            }
        }
        if (!verified)
            p.warnings.push_back("Agricultural system '" + sys->id +
                                 "' not verified for requested region/year");
    } else {
        p.systemName = systemId;
        p.warnings.push_back("Unknown agricultural system '" + systemId + "'; using regional fallback");
        p.cropIds = {"wheat", "barley", "grapevine", "olive", "fig"};
        p.practiceIds = {"mixed-polyculture", "manuring"};
        p.livestockSpecies = {"sheep", "goats", "cattle"};
        p.provenance.push_back("agriculturalSystem:fallback:" + systemId);
    }
    if (cfg.periodId.empty() && sys && !sys->periodIds.empty())
        p.periodId = sys->periodIds.front();

    // Regional/system-specific spatial and architectural flags.
    const std::string& id = p.systemId;
    p.terrainType = "plain";
    p.houseStyleId = "portuguese-vernacular";
    p.houseTypologyId = "farmhouse";
    if (id == "portuguese-douro-vineyard") {
        p.terrainType = "hillside"; p.terraced = true; p.vineyardDominant = true;
        p.oliveDominant = true; p.addLagares = true; p.addAdega = true;
        p.addEira = true; p.addMill = true; p.houseStyleId = "portuguese-vernacular";
        p.houseTypologyId = "quinta"; p.widthMin = 80; p.widthMax = 120;
        p.depthMin = 55; p.depthMax = 80; p.defaultSlopeDeg = 14.0f;
    } else if (id == "portuguese-minho-mixed") {
        p.terrainType = "valley"; p.smallholder = true; p.addEspigueiro = true;
        p.addEira = true; p.addMill = true; p.addWaterMill = true;
        p.houseTypologyId = "casa-de-sobrado"; p.widthMin = 55; p.widthMax = 75;
        p.depthMin = 45; p.depthMax = 65; p.defaultSlopeDeg = 3.0f;
        p.defaultRotationGroups = 3;
    } else if (id == "portuguese-beira-mixed") {
        p.terrainType = "hillside"; p.smallholder = true; p.terraced = true;
        p.addEspigueiro = true; p.addEira = true; p.addLagares = true;
        p.addMill = true; p.addWaterMill = true; p.widthMin = 65; p.widthMax = 85;
        p.depthMin = 55; p.depthMax = 75; p.defaultSlopeDeg = 6.0f;
        p.defaultRotationGroups = 3;
    } else if (id == "portuguese-tras-os-montes-olive-cereal") {
        p.terrainType = "hillside"; p.terraced = true; p.oliveDominant = true;
        p.cerealDominant = true; p.orchardDominant = true; p.addLagares = true;
        p.addPombal = true; p.addEira = true; p.addDovecote = true;
        p.houseTypologyId = "casa-de-sobrado"; p.widthMin = 70; p.widthMax = 95;
        p.depthMin = 55; p.depthMax = 75; p.defaultSlopeDeg = 10.0f;
    } else if (id == "portuguese-alentejo-montado-cereal") {
        p.terrainType = "plain"; p.cerealDominant = true; p.montado = true;
        p.oliveDominant = true; p.addCorkOak = true; p.addLagares = true;
        p.addAdega = true; p.addEira = true; p.addPombal = true; p.addDovecote = true;
        p.addMill = true; p.houseStyleId = "portuguese-vernacular";
        p.houseTypologyId = "monte"; p.widthMin = 130; p.widthMax = 190;
        p.depthMin = 95; p.depthMax = 140; p.defaultSlopeDeg = 2.0f;
    } else if (id == "portuguese-algarve-orchard") {
        p.terrainType = "coastal"; p.terraced = true; p.orchardDominant = true;
        p.irrigated = true; p.addAcequias = true; p.addEira = true; p.addMill = true;
        p.houseTypologyId = "casa-algarvia"; p.widthMin = 55; p.widthMax = 75;
        p.depthMin = 45; p.depthMax = 60; p.defaultSlopeDeg = 6.0f;
    } else if (id == "portuguese-ribatejo-estate") {
        p.terrainType = "alluvial"; p.alluvial = true; p.irrigated = true;
        p.cerealDominant = true; p.addAcequias = true; p.addEira = true;
        p.addMill = true; p.addWaterMill = true; p.houseTypologyId = "quinta";
        p.widthMin = 110; p.widthMax = 150; p.depthMin = 80; p.depthMax = 110;
        p.defaultSlopeDeg = 0.8f;
    } else if (id == "madeira-terraced-irrigation") {
        p.terrainType = "mountain"; p.terraced = true; p.volcanic = true;
        p.irrigated = true; p.addLevadas = true; p.addEira = true;
        p.addMill = true; p.addLagares = true; p.houseTypologyId = "palheiro";
        p.widthMin = 45; p.widthMax = 65; p.depthMin = 35; p.depthMax = 55;
        p.defaultSlopeDeg = 16.0f;
    } else if (id == "azores-pasture-dairy") {
        p.terrainType = "volcanic"; p.pastureDominant = true; p.volcanic = true;
        p.addEira = true; p.addMill = true; p.houseTypologyId = "casa-acoriana";
        p.widthMin = 90; p.widthMax = 130; p.depthMin = 70; p.depthMax = 100;
        p.defaultSlopeDeg = 5.0f;
    } else if (id == "northern-open-field") {
        p.terrainType = "plain"; p.openField = true; p.stripFields = true;
        p.medievalOpenField = true; p.cerealDominant = true; p.addMill = true;
        p.addWaterMill = true; p.addWindMill = true; p.houseStyleId = "medieval";
        p.houseTypologyId = "farmhouse"; p.widthMin = 120; p.widthMax = 170;
        p.depthMin = 90; p.depthMax = 130; p.defaultSlopeDeg = 1.5f;
        p.defaultRotationGroups = 3;
    } else if (id == "roman-villa-estate") {
        p.romanEstate = true; p.terraced = true; p.oliveDominant = true;
        p.vineyardDominant = true; p.cerealDominant = true; p.irrigated = true;
        p.addLagares = true; p.addAdega = true; p.addEira = true;
        p.houseStyleId = "roman-classical"; p.houseTypologyId = "villa-rustica";
        p.widthMin = 90; p.widthMax = 130; p.depthMin = 70; p.depthMax = 100;
        p.defaultSlopeDeg = 2.5f;
    } else if (id == "islamic-huerta") {
        p.huerta = true; p.irrigated = true; p.orchardDominant = true;
        p.terraced = true; p.addAcequias = true; p.houseStyleId = "islamic-iberian";
        p.widthMin = 65; p.widthMax = 90; p.depthMin = 55; p.depthMax = 75;
        p.defaultSlopeDeg = 2.0f;
    } else if (id == "mediterranean-triad") {
        p.terrainType = "hillside"; p.oliveDominant = true; p.vineyardDominant = true;
        p.cerealDominant = true; p.addLagares = true; p.addEira = true;
        p.widthMin = 65; p.widthMax = 95; p.depthMin = 50; p.depthMax = 75;
        p.defaultSlopeDeg = 5.0f;
    }
    // Generic keyword-driven flags for any other/database-extended system.
    const std::string joinedLayouts = [&] {
        std::string s;
        for (const auto& l : p.fieldLayouts) s += l + "|";
        return s;
    }();
    if (contains(joinedLayouts, "terrac") || contains(joinedLayouts, "socalco") ||
        contains(joinedLayouts, "poio")) p.terraced = true;
    if (contains(joinedLayouts, "open-field") || contains(joinedLayouts, "strip")) {
        p.openField = true; p.stripFields = true;
    }
    if (contains(joinedLayouts, "irrigat") || contains(joinedLayouts, "levada") ||
        contains(joinedLayouts, "acequia")) p.irrigated = true;
    if (contains(joinedLayouts, "montado")) p.montado = true;
    if (contains(joinedLayouts, "orchard")) p.orchardDominant = true;
    for (const auto& m : p.irrigationMethods) {
        if (contains(m, "acequia") || contains(m, "noria")) p.addAcequias = true;
        if (contains(m, "levada")) p.addLevadas = true;
        if (contains(m, "aqueduct")) p.irrigated = true;
    }
    for (const auto& l : p.livestockSpecies) {
        if (contains(l, "dairy")) p.pastureDominant = true;
    }
    // Apply config overrides that are not typology-specific.
    if (!cfg.terrainType.empty()) p.terrainType = cfg.terrainType;
    if (cfg.slopeDeg >= 0.0f) p.defaultSlopeDeg = cfg.slopeDeg;
    if (!cfg.fieldLayout.empty()) p.fieldLayouts = {cfg.fieldLayout};
    p.targetCropDensity = cfg.cropDensity;
    if (p.provenance.empty()) p.provenance.push_back("agriculturalSystem:" + p.systemId);
    return p;
}
