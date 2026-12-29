#include "src/world/civilizations/ArchitectureLabRecipe.hpp"
#include "src/world/civilizations/detail/PlanJson.hpp"

bool ArchitectureLabRecipe::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    entries.clear();
    if (const geojson::Value* arr = v.find("entries")) {
        if (arr->isArray()) {
            for (const auto& item : arr->array) {
                ResidentialBuildingConfig cfg;
                if (cfg.fromJson(item)) entries.push_back(std::move(cfg));
            }
        }
    }
    if (entries.empty()) {
        ResidentialBuildingConfig cfg;
        if (cfg.fromJson(v)) entries.push_back(std::move(cfg));
    }
    planjson::readFloat(v, "spacingMeters", spacingMeters);
    planjson::readBool(v, "includeGround", includeGround);
    spacingMeters = std::max(1.0f, std::min(40.0f, spacingMeters));
    return valid();
}
geojson::Value ArchitectureLabRecipe::toJson() const {
    geojson::Value o = planjson::makeObject();
    geojson::Value arr = planjson::makeArray();
    for (const auto& e : entries) arr.array.push_back(e.toJson());
    planjson::setMember(o, "entries", std::move(arr));
    planjson::setNumber(o, "spacingMeters", spacingMeters);
    planjson::setBool(o, "includeGround", includeGround);
    return o;
}
bool ArchitectureLabRecipe::valid() const {
    return !entries.empty() && entries.size() <= 16;
}
