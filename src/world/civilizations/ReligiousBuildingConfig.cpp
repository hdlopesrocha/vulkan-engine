#include "src/world/civilizations/ReligiousBuildingConfig.hpp"
#include "src/world/civilizations/detail/PlanJson.hpp"

geojson::Value ReligiousBuildingConfig::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "typologyId", typologyId);
    planjson::setString(o, "styleId", styleId);
    if (!periodId.empty()) planjson::setString(o, "periodId", periodId);
    planjson::setString(o, "regionId", regionId);
    planjson::setStringArray(o, "cultureIds", cultureIds);
    planjson::setString(o, "tradition", religiousTraditionName(tradition));
    planjson::setInt(o, "year", year);
    planjson::setNumber(o, "seed", static_cast<double>(seed));
    planjson::setInt(o, "towers", towers);
    planjson::setInt(o, "naveBays", naveBays);
    planjson::setInt(o, "aisles", aisles);
    planjson::setBool(o, "transept", transept);
    planjson::setBool(o, "choir", choir);
    planjson::setBool(o, "dome", dome);
    planjson::setBool(o, "monastery", monastery);
    planjson::setBool(o, "cloister", cloister);
    planjson::setBool(o, "crypt", crypt);
    planjson::setNumber(o, "width", width);
    planjson::setNumber(o, "length", length);
    planjson::setNumber(o, "naveHeight", naveHeight);
    planjson::setNumber(o, "decorationDensity", decorationDensity);
    planjson::setInt(o, "detailLevel", detailLevel);
    planjson::setBool(o, "includeInterior", includeInterior);
    return o;
}
bool ReligiousBuildingConfig::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "typologyId", typologyId);
    planjson::readString(v, "styleId", styleId);
    planjson::readString(v, "periodId", periodId);
    planjson::readString(v, "regionId", regionId);
    planjson::readStringArray(v, "cultureIds", cultureIds);
    std::string t;
    if (planjson::readString(v, "tradition", t)) tradition = religiousTraditionFromName(t);
    planjson::readInt(v, "year", year);
    int s = 0; if (planjson::readInt(v, "seed", s)) seed = static_cast<uint64_t>(s);
    planjson::readInt(v, "towers", towers);
    planjson::readInt(v, "naveBays", naveBays);
    planjson::readInt(v, "aisles", aisles);
    planjson::readBool(v, "transept", transept);
    planjson::readBool(v, "choir", choir);
    planjson::readBool(v, "dome", dome);
    planjson::readBool(v, "monastery", monastery);
    planjson::readBool(v, "cloister", cloister);
    planjson::readBool(v, "crypt", crypt);
    planjson::readFloat(v, "width", width);
    planjson::readFloat(v, "length", length);
    planjson::readFloat(v, "naveHeight", naveHeight);
    planjson::readFloat(v, "decorationDensity", decorationDensity);
    planjson::readInt(v, "detailLevel", detailLevel);
    planjson::readBool(v, "includeInterior", includeInterior);
    return true;
}
