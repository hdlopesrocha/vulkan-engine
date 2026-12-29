#include "src/world/civilizations/AgricultureLabRecipe.hpp"

#include <algorithm>

#include "src/world/civilizations/detail/PlanJson.hpp"

bool AgricultureLabRecipe::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    entries.clear();
    const bool hasEntries = v.find("entries") != nullptr;
    if (const geojson::Value* arr = v.find("entries")) {
        if (arr->isArray()) for (const auto& item : arr->array) {
            AgriculturalLandscapeConfig c;
            if (c.fromJson(item)) entries.push_back(std::move(c));
        }
    }
    if (entries.empty() && !hasEntries) {
        AgriculturalLandscapeConfig c;
        if (c.fromJson(v)) entries.push_back(std::move(c));
    }
    planjson::readFloat(v, "spacingMeters", spacingMeters);
    planjson::readBool(v, "includeGround", includeGround);
    spacingMeters = std::max(2.0f, std::min(160.0f, spacingMeters));
    return valid();
}
geojson::Value AgricultureLabRecipe::toJson() const {
    geojson::Value o = planjson::makeObject();
    geojson::Value arr = planjson::makeArray();
    for (const auto& e : entries) arr.array.push_back(e.toJson());
    planjson::setMember(o, "entries", std::move(arr));
    planjson::setNumber(o, "spacingMeters", spacingMeters);
    planjson::setBool(o, "includeGround", includeGround);
    return o;
}
bool AgricultureLabRecipe::valid() const { return !entries.empty() && entries.size() <= 12; }
