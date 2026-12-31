#include "src/world/civilizations/AgriculturalLandscapeConfig.hpp"

#include <algorithm>

#include "src/world/civilizations/detail/PlanJson.hpp"

geojson::Value AgriculturalLandscapeConfig::toJson() const {
    geojson::Value o = planjson::makeObject();
    if (!systemId.empty()) planjson::setString(o, "systemId", systemId);
    if (!tradition.empty()) planjson::setString(o, "tradition", tradition);
    planjson::setString(o, "regionId", regionId);
    if (!periodId.empty()) planjson::setString(o, "periodId", periodId);
    planjson::setStringArray(o, "cultureIds", cultureIds);
    planjson::setInt(o, "year", year);
    planjson::setNumber(o, "seed", static_cast<double>(seed));
    if (!terrainType.empty()) planjson::setString(o, "terrainType", terrainType);
    planjson::setNumber(o, "slopeDeg", slopeDeg);
    planjson::setNumber(o, "width", width);
    planjson::setNumber(o, "depth", depth);
    planjson::setStringArray(o, "cropIds", cropIds);
    planjson::setStringArray(o, "preferredTrees", preferredTrees);
    if (!fieldLayout.empty()) planjson::setString(o, "fieldLayout", fieldLayout);
    planjson::setNumber(o, "parcelSizeScale", parcelSizeScale);
    planjson::setNumber(o, "cropDensity", cropDensity);
    planjson::setBool(o, "irrigationEnabled", irrigationEnabled);
    planjson::setBool(o, "livestockEnabled", livestockEnabled);
    planjson::setBool(o, "includeFarmBuildings", includeFarmBuildings);
    planjson::setBool(o, "includeBoundaries", includeBoundaries);
    planjson::setString(o, "season", season);
    planjson::setInt(o, "growthMonth", growthMonth);
    planjson::setInt(o, "detailLevel", detailLevel);
    planjson::setBool(o, "includeResidentialBuildings", includeResidentialBuildings);
    planjson::setBool(o, "orchardEnabled", orchardEnabled);
    planjson::setBool(o, "vineyardEnabled", vineyardEnabled);
    return o;
}
bool AgriculturalLandscapeConfig::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "systemId", systemId);
    planjson::readString(v, "tradition", tradition);
    planjson::readString(v, "regionId", regionId);
    planjson::readString(v, "periodId", periodId);
    planjson::readStringArray(v, "cultureIds", cultureIds);
    planjson::readInt(v, "year", year);
    int s = 0; if (planjson::readInt(v, "seed", s)) seed = static_cast<uint64_t>(std::max(0, s));
    planjson::readString(v, "terrainType", terrainType);
    planjson::readFloat(v, "slopeDeg", slopeDeg);
    planjson::readFloat(v, "width", width);
    planjson::readFloat(v, "depth", depth);
    planjson::readStringArray(v, "cropIds", cropIds);
    planjson::readStringArray(v, "preferredTrees", preferredTrees);
    planjson::readString(v, "fieldLayout", fieldLayout);
    planjson::readFloat(v, "parcelSizeScale", parcelSizeScale);
    planjson::readFloat(v, "cropDensity", cropDensity);
    planjson::readBool(v, "irrigationEnabled", irrigationEnabled);
    planjson::readBool(v, "livestockEnabled", livestockEnabled);
    planjson::readBool(v, "includeFarmBuildings", includeFarmBuildings);
    planjson::readBool(v, "includeBoundaries", includeBoundaries);
    planjson::readString(v, "season", season);
    planjson::readInt(v, "growthMonth", growthMonth);
    planjson::readInt(v, "detailLevel", detailLevel);
    planjson::readBool(v, "includeResidentialBuildings", includeResidentialBuildings);
    planjson::readBool(v, "orchardEnabled", orchardEnabled);
    planjson::readBool(v, "vineyardEnabled", vineyardEnabled);
    parcelSizeScale = std::max(0.25f, std::min(4.0f, parcelSizeScale));
    cropDensity = std::max(0.05f, std::min(1.0f, cropDensity));
    if (growthMonth < -1 || growthMonth > 12) growthMonth = -1;
    detailLevel = std::max(0, std::min(2, detailLevel));
    return true;
}
