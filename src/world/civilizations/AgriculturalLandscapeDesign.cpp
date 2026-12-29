#include "src/world/civilizations/AgriculturalLandscapeDesign.hpp"

#include "src/core/io/DocumentJson.hpp"
#include "src/world/civilizations/detail/PlanJson.hpp"

uint64_t AgriculturalLandscapeDesign::contentHash() const { return documentJsonHash(toJson()); }

geojson::Value AgriculturalLandscapeDesign::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "systemId", profile.systemId);
    planjson::setString(o, "systemName", profile.systemName);
    planjson::setString(o, "regionId", resolvedRegionId);
    planjson::setString(o, "periodId", resolvedPeriodId);
    planjson::setInt(o, "year", resolvedYear);
    planjson::setString(o, "season", season);
    planjson::setInt(o, "growthMonth", growthMonth);
    planjson::setInt(o, "terraceCount", terraceCount);
    planjson::setNumber(o, "terraceDrop", terraceDrop);
    planjson::setMember(o, "config", config.toJson());
    planjson::setMember(o, "plan", plan.toJson());
    planjson::setMember(o, "validation", validation.toJson());
    auto addArr = [&](const char* key, const auto& vec) {
        geojson::Value arr = planjson::makeArray();
        for (const auto& x : vec) arr.array.push_back(x.toJson());
        planjson::setMember(o, key, std::move(arr));
    };
    addArr("parcels", parcels);
    addArr("plantings", plantings);
    addArr("irrigation", irrigation);
    addArr("structures", structures);
    addArr("buildings", buildings);
    addArr("livestock", livestock);
    geojson::Value prof = planjson::makeObject();
    planjson::setString(prof, "terrainType", profile.terrainType);
    planjson::setString(prof, "houseStyleId", profile.houseStyleId);
    planjson::setString(prof, "houseTypologyId", profile.houseTypologyId);
    planjson::setStringArray(prof, "fieldLayouts", profile.fieldLayouts);
    planjson::setStringArray(prof, "irrigationMethods", profile.irrigationMethods);
    planjson::setStringArray(prof, "livestockSpecies", profile.livestockSpecies);
    planjson::setMember(o, "profile", std::move(prof));
    return o;
}
bool AgriculturalLandscapeDesign::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    if (const auto* cfg = v.find("config")) config.fromJson(*cfg);
    profile = {};
    profile.systemId = config.systemId;
    planjson::readString(v, "systemId", profile.systemId);
    planjson::readString(v, "systemName", profile.systemName);
    planjson::readString(v, "regionId", resolvedRegionId);
    planjson::readString(v, "periodId", resolvedPeriodId);
    planjson::readInt(v, "year", resolvedYear);
    planjson::readString(v, "season", season);
    planjson::readInt(v, "growthMonth", growthMonth);
    planjson::readInt(v, "terraceCount", terraceCount);
    planjson::readFloat(v, "terraceDrop", terraceDrop);
    profile.regionId = resolvedRegionId;
    profile.periodId = resolvedPeriodId;
    if (const auto* p = v.find("plan")) plan.fromJson(*p);
    validation = {};
    if (const auto* val = v.find("validation")) {
        if (val->isObject()) {
            if (const auto* arr = val->find("issues")) {
                if (arr->isArray()) for (const auto& item : arr->array) {
                    if (!item.isObject()) continue;
                    std::string sev, code, message, subject;
                    planjson::readString(item, "severity", sev);
                    planjson::readString(item, "code", code);
                    planjson::readString(item, "message", message);
                    planjson::readString(item, "subject", subject);
                    if (sev == "error")
                        validation.issues.push_back({ArchitecturalValidationIssue::Severity::Error, code, message, subject});
                    else if (sev == "warning")
                        validation.issues.push_back({ArchitecturalValidationIssue::Severity::Warning, code, message, subject});
                    else
                        validation.issues.push_back({ArchitecturalValidationIssue::Severity::Info, code, message, subject});
                }
            }
        }
    }
    auto readArr = [&](const char* key, auto& vec, auto parse) {
        vec.clear();
        if (const auto* arr = v.find(key)) if (arr->isArray()) for (const auto& x : arr->array) {
            typename std::remove_reference_t<decltype(vec)>::value_type item;
            if (parse(item, x)) vec.push_back(std::move(item));
        }
    };
    readArr("parcels", parcels, [](FieldParcel& x, const geojson::Value& j) { return x.fromJson(j); });
    readArr("plantings", plantings, [](AgriculturalPlanting& x, const geojson::Value& j) { return x.fromJson(j); });
    readArr("irrigation", irrigation, [](IrrigationFeature& x, const geojson::Value& j) { return x.fromJson(j); });
    readArr("structures", structures, [](AgriculturalStructure& x, const geojson::Value& j) { return x.fromJson(j); });
    readArr("buildings", buildings, [](AgriculturalBuilding& x, const geojson::Value& j) { return x.fromJson(j); });
    readArr("livestock", livestock, [](LivestockHerd& x, const geojson::Value& j) { return x.fromJson(j); });
    if (const auto* prof = v.find("profile")) {
        planjson::readString(*prof, "terrainType", profile.terrainType);
        planjson::readString(*prof, "houseStyleId", profile.houseStyleId);
        planjson::readString(*prof, "houseTypologyId", profile.houseTypologyId);
        planjson::readStringArray(*prof, "fieldLayouts", profile.fieldLayouts);
        planjson::readStringArray(*prof, "irrigationMethods", profile.irrigationMethods);
        planjson::readStringArray(*prof, "livestockSpecies", profile.livestockSpecies);
    }
    return true;
}
std::string AgriculturalLandscapeDesign::serialize() const {
    return documentJsonString(toJson());
}
std::string AgriculturalLandscapeDesign::serializeModelDocument() const {
    return plan.serializeModelDocument();
}
