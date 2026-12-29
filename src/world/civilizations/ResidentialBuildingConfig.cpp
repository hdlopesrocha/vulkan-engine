#include "src/world/civilizations/ResidentialBuildingConfig.hpp"
#include "src/world/civilizations/detail/PlanJson.hpp"

geojson::Value ResidentialBuildingConfig::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "typologyId", typologyId);
    planjson::setString(o, "styleId", styleId);
    if (!periodId.empty()) planjson::setString(o, "periodId", periodId);
    planjson::setString(o, "regionId", regionId);
    planjson::setStringArray(o, "cultureIds", cultureIds);
    planjson::setInt(o, "year", year);
    planjson::setNumber(o, "seed", static_cast<double>(seed));
    planjson::setInt(o, "floors", floors);
    planjson::setNumber(o, "width", width);
    planjson::setNumber(o, "depth", depth);
    planjson::setNumber(o, "wallThickness", wallThickness);
    planjson::setNumber(o, "roofPitchDeg", roofPitchDeg);
    if (!roofType.empty()) planjson::setString(o, "roofType", roofType);
    planjson::setInt(o, "detailLevel", detailLevel);
    planjson::setBool(o, "includeInterior", includeInterior);
    planjson::setBool(o, "includeOutbuilding", includeOutbuilding);
    planjson::setBool(o, "allowSpeculative", allowSpeculative);
    return o;
}
bool ResidentialBuildingConfig::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "typologyId", typologyId);
    planjson::readString(v, "styleId", styleId);
    planjson::readString(v, "periodId", periodId);
    planjson::readString(v, "regionId", regionId);
    planjson::readStringArray(v, "cultureIds", cultureIds);
    planjson::readInt(v, "year", year);
    int s = 0; if (planjson::readInt(v, "seed", s)) seed = static_cast<uint64_t>(s);
    planjson::readInt(v, "floors", floors);
    planjson::readFloat(v, "width", width);
    planjson::readFloat(v, "depth", depth);
    planjson::readFloat(v, "wallThickness", wallThickness);
    planjson::readFloat(v, "roofPitchDeg", roofPitchDeg);
    planjson::readString(v, "roofType", roofType);
    planjson::readInt(v, "detailLevel", detailLevel);
    planjson::readBool(v, "includeInterior", includeInterior);
    planjson::readBool(v, "includeOutbuilding", includeOutbuilding);
    planjson::readBool(v, "allowSpeculative", allowSpeculative);
    return true;
}
