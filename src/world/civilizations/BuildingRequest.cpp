#include "src/world/civilizations/BuildingRequest.hpp"

#include "src/core/io/DocumentJson.hpp"

namespace {
void applyCommonFields(const BuildingRequest& request, std::string& typologyId,
                       std::string& styleId, std::string& regionId,
                       std::string& periodId, std::vector<std::string>& cultureIds,
                       int& year, uint64_t& seed, int& detailLevel) {
    if (!request.typologyId.empty()) typologyId = request.typologyId;
    if (!request.styleId.empty()) styleId = request.styleId;
    if (!request.regionId.empty()) regionId = request.regionId;
    if (!request.periodId.empty()) periodId = request.periodId;
    if (!request.cultureIds.empty()) cultureIds = request.cultureIds;
    if (request.year > -1000000) year = request.year;
    seed = request.seed;
    if (request.detailLevel >= 0) detailLevel = request.detailLevel;
}
}  // namespace

ResidentialBuildingConfig BuildingRequest::toResidentialConfig() const {
    ResidentialBuildingConfig cfg = residential.value_or(ResidentialBuildingConfig{});
    applyCommonFields(*this, cfg.typologyId, cfg.styleId, cfg.regionId,
                      cfg.periodId, cfg.cultureIds, cfg.year, cfg.seed,
                      cfg.detailLevel);
    if (includeInterior.has_value()) cfg.includeInterior = *includeInterior;
    if (includeOutbuilding.has_value()) cfg.includeOutbuilding = *includeOutbuilding;
    if (allowSpeculative.has_value()) cfg.allowSpeculative = *allowSpeculative;
    return cfg;
}

ReligiousBuildingConfig BuildingRequest::toReligiousConfig() const {
    ReligiousBuildingConfig cfg = religious.value_or(ReligiousBuildingConfig{});
    applyCommonFields(*this, cfg.typologyId, cfg.styleId, cfg.regionId,
                      cfg.periodId, cfg.cultureIds, cfg.year, cfg.seed,
                      cfg.detailLevel);
    if (includeInterior.has_value()) cfg.includeInterior = *includeInterior;
    return cfg;
}

AgriculturalLandscapeConfig BuildingRequest::toAgriculturalConfig() const {
    AgriculturalLandscapeConfig cfg =
        agriculture.value_or(AgriculturalLandscapeConfig{});
    if (!regionId.empty()) cfg.regionId = regionId;
    if (!periodId.empty()) cfg.periodId = periodId;
    if (!cultureIds.empty()) cfg.cultureIds = cultureIds;
    if (year > -1000000) cfg.year = year;
    cfg.seed = seed;
    if (detailLevel >= 0) cfg.detailLevel = detailLevel;
    // AgriculturalLandscapeConfig has no typology/style field; region,
    // explicit systemId or tradition alias resolution is performed by
    // AgriculturalSystemCatalog from the common region/period/culture/year/
    // seed fields and optional agricultural config.
    return cfg;
}

geojson::Value BuildingRequest::toJson() const {
    geojson::Value o;
    o.type = geojson::Value::Type::Object;
    auto str = [](const std::string& s) {
        geojson::Value v; v.type = geojson::Value::Type::String; v.string = s; return v;
    };
    auto boolean = [](bool b) {
        geojson::Value v; v.type = geojson::Value::Type::Bool; v.boolean = b; return v;
    };
    documentJsonSetMember(o, "typologyId", str(typologyId));
    documentJsonSetMember(o, "styleId", str(styleId));
    documentJsonSetMember(o, "regionId", str(regionId));
    if (!periodId.empty()) documentJsonSetMember(o, "periodId", str(periodId));
    geojson::Value cultures;
    cultures.type = geojson::Value::Type::Array;
    for (const auto& c : cultureIds) cultures.array.push_back(str(c));
    documentJsonSetMember(o, "cultureIds", std::move(cultures));
    geojson::Value yearVal; yearVal.type = geojson::Value::Type::Number;
    yearVal.number = static_cast<double>(year);
    documentJsonSetMember(o, "year", std::move(yearVal));
    geojson::Value seedVal; seedVal.type = geojson::Value::Type::Number;
    seedVal.number = static_cast<double>(seed);
    documentJsonSetMember(o, "seed", std::move(seedVal));
    if (detailLevel >= 0) {
        geojson::Value d; d.type = geojson::Value::Type::Number;
        d.number = static_cast<double>(detailLevel);
        documentJsonSetMember(o, "detailLevel", std::move(d));
    }
    if (includeInterior) documentJsonSetMember(o, "includeInterior", boolean(*includeInterior));
    if (includeOutbuilding) documentJsonSetMember(o, "includeOutbuilding", boolean(*includeOutbuilding));
    if (allowSpeculative) documentJsonSetMember(o, "allowSpeculative", boolean(*allowSpeculative));
    if (residential) documentJsonSetMember(o, "residential", residential->toJson());
    if (religious) documentJsonSetMember(o, "religious", religious->toJson());
    if (agriculture) documentJsonSetMember(o, "agriculture", agriculture->toJson());
    return o;
}

bool BuildingRequest::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    documentJsonReadString(v, "typologyId", typologyId);
    documentJsonReadString(v, "styleId", styleId);
    documentJsonReadString(v, "regionId", regionId);
    documentJsonReadString(v, "periodId", periodId);
    cultureIds.clear();
    if (const geojson::Value* c = v.find("cultureIds")) {
        if (c->isArray()) {
            for (const auto& item : c->array) {
                if (item.type == geojson::Value::Type::String)
                    cultureIds.push_back(item.string);
            }
        }
    }
    double number = 0.0;
    if (documentJsonReadNumber(v, "year", number))
        year = static_cast<int>(number);
    if (documentJsonReadNumber(v, "seed", number))
        seed = static_cast<uint64_t>(number < 0.0 ? 0.0 : number);
    if (documentJsonReadNumber(v, "detailLevel", number))
        detailLevel = static_cast<int>(number);
    bool flag = false;
    if (documentJsonReadBool(v, "includeInterior", flag)) includeInterior = flag;
    if (documentJsonReadBool(v, "includeOutbuilding", flag)) includeOutbuilding = flag;
    if (documentJsonReadBool(v, "allowSpeculative", flag)) allowSpeculative = flag;
    if (const geojson::Value* r = v.find("residential")) {
        ResidentialBuildingConfig cfg;
        if (cfg.fromJson(*r)) residential = cfg;
    }
    if (const geojson::Value* r = v.find("religious")) {
        ReligiousBuildingConfig cfg;
        if (cfg.fromJson(*r)) religious = cfg;
    }
    if (const geojson::Value* a = v.find("agriculture")) {
        AgriculturalLandscapeConfig cfg;
        if (cfg.fromJson(*a)) agriculture = cfg;
    }
    return true;
}
