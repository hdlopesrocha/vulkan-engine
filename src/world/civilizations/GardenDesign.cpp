#include "src/world/civilizations/GardenDesign.hpp"

#include "src/core/io/DocumentJson.hpp"
#include "src/world/civilizations/detail/PlanJson.hpp"

uint64_t GardenDesign::contentHash() const { return documentJsonHash(toJson()); }

geojson::Value GardenDesign::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "typologyId", profile.typologyId);
    planjson::setString(o, "traditionId", profile.traditionId);
    planjson::setString(o, "regionId", profile.regionId);
    planjson::setString(o, "periodId", resolvedPeriodId);
    planjson::setInt(o, "year", resolvedYear);
    planjson::setNumber(o, "seed", static_cast<double>(config.seed));
    planjson::setInt(o, "terraceCount", terraceCount);
    planjson::setNumber(o, "terraceDrop", terraceDrop);
    planjson::setMember(o, "config", config.toJson());
    planjson::setMember(o, "plan", plan.toJson());
    planjson::setMember(o, "validation", validation.toJson());
    geojson::Value arr = planjson::makeArray();
    for (const auto& x : plantings) arr.array.push_back(x.toJson());
    planjson::setMember(o, "plantings", std::move(arr));
    geojson::Value w = planjson::makeArray();
    for (const auto& x : waterFeatures) w.array.push_back(x.toJson());
    planjson::setMember(o, "waterFeatures", std::move(w));
    geojson::Value s = planjson::makeArray();
    for (const auto& x : structures) s.array.push_back(x.toJson());
    planjson::setMember(o, "structures", std::move(s));
    geojson::Value prof = planjson::makeObject();
    planjson::setString(prof, "geometry", profile.geometry);
    planjson::setString(prof, "enclosure", profile.enclosure);
    planjson::setString(prof, "axes", profile.axes);
    planjson::setString(prof, "symmetry", profile.symmetry);
    planjson::setString(prof, "terrainAdaptation", profile.terrainAdaptation);
    planjson::setString(prof, "waterRelationship", profile.waterRelationship);
    planjson::setMember(o, "profile", std::move(prof));
    return o;
}
bool GardenDesign::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    const geojson::Value* cfg = v.find("config");
    if (cfg) config.fromJson(*cfg);
    profile.typologyId = config.typologyId;
    profile.traditionId = config.traditionId;
    planjson::readString(v, "traditionId", profile.traditionId);
    planjson::readString(v, "regionId", profile.regionId);
    planjson::readString(v, "periodId", resolvedPeriodId);
    planjson::readInt(v, "year", resolvedYear);
    planjson::readInt(v, "terraceCount", terraceCount);
    planjson::readFloat(v, "terraceDrop", terraceDrop);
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
    plantings.clear(); waterFeatures.clear(); structures.clear();
    if (const auto* arr = v.find("plantings")) if (arr->isArray()) for (const auto& x : arr->array) {
        GardenPlanting gp; if (gp.fromJson(x)) plantings.push_back(std::move(gp));
    }
    if (const auto* arr = v.find("waterFeatures")) if (arr->isArray()) for (const auto& x : arr->array) {
        GardenWaterFeature wf; if (wf.fromJson(x)) waterFeatures.push_back(std::move(wf));
    }
    if (const auto* arr = v.find("structures")) if (arr->isArray()) for (const auto& x : arr->array) {
        GardenStructure gs; if (gs.fromJson(x)) structures.push_back(std::move(gs));
    }
    if (const auto* prof = v.find("profile")) {
        planjson::readString(*prof, "geometry", profile.geometry);
        planjson::readString(*prof, "enclosure", profile.enclosure);
        planjson::readString(*prof, "axes", profile.axes);
        planjson::readString(*prof, "symmetry", profile.symmetry);
        planjson::readString(*prof, "terrainAdaptation", profile.terrainAdaptation);
        planjson::readString(*prof, "waterRelationship", profile.waterRelationship);
    }
    return true;
}
std::string GardenDesign::serialize() const { return documentJsonString(toJson()); }
std::string GardenDesign::serializeModelDocument() const {
    return plan.serializeModelDocument();
}
