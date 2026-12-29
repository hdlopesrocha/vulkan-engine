#include "src/world/civilizations/GardenConfig.hpp"
#include <algorithm>
#include "src/world/civilizations/detail/PlanJson.hpp"

geojson::Value GardenConfig::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "typologyId", typologyId);
    if (!traditionId.empty()) planjson::setString(o, "traditionId", traditionId);
    if (!styleId.empty()) planjson::setString(o, "styleId", styleId);
    if (!periodId.empty()) planjson::setString(o, "periodId", periodId);
    planjson::setString(o, "regionId", regionId);
    planjson::setStringArray(o, "cultureIds", cultureIds);
    planjson::setInt(o, "year", year);
    planjson::setNumber(o, "seed", static_cast<double>(seed));
    planjson::setNumber(o, "width", width);
    planjson::setNumber(o, "depth", depth);
    planjson::setNumber(o, "slopeDeg", slopeDeg);
    planjson::setBool(o, "waterEnabled", waterEnabled);
    planjson::setNumber(o, "waterFeatureDensity", waterFeatureDensity);
    planjson::setNumber(o, "plantingDensity", plantingDensity);
    planjson::setStringArray(o, "preferredTrees", preferredTrees);
    planjson::setStringArray(o, "preferredShrubs", preferredShrubs);
    planjson::setStringArray(o, "preferredFlowers", preferredFlowers);
    planjson::setString(o, "season", season);
    planjson::setInt(o, "detailLevel", detailLevel);
    planjson::setBool(o, "includeArchitecture", includeArchitecture);
    if (!layoutStyle.empty()) planjson::setString(o, "layoutStyle", layoutStyle);
    return o;
}
bool GardenConfig::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "typologyId", typologyId);
    planjson::readString(v, "traditionId", traditionId);
    planjson::readString(v, "styleId", styleId);
    planjson::readString(v, "periodId", periodId);
    planjson::readString(v, "regionId", regionId);
    planjson::readStringArray(v, "cultureIds", cultureIds);
    planjson::readInt(v, "year", year);
    int s = 0; if (planjson::readInt(v, "seed", s)) seed = static_cast<uint64_t>(s);
    planjson::readFloat(v, "width", width);
    planjson::readFloat(v, "depth", depth);
    planjson::readFloat(v, "slopeDeg", slopeDeg);
    planjson::readBool(v, "waterEnabled", waterEnabled);
    planjson::readFloat(v, "waterFeatureDensity", waterFeatureDensity);
    planjson::readFloat(v, "plantingDensity", plantingDensity);
    planjson::readStringArray(v, "preferredTrees", preferredTrees);
    planjson::readStringArray(v, "preferredShrubs", preferredShrubs);
    planjson::readStringArray(v, "preferredFlowers", preferredFlowers);
    planjson::readString(v, "season", season);
    planjson::readInt(v, "detailLevel", detailLevel);
    planjson::readBool(v, "includeArchitecture", includeArchitecture);
    planjson::readString(v, "layoutStyle", layoutStyle);
    return true;
}
