#include "src/world/civilizations/FieldParcel.hpp"

#include <cmath>

#include "src/world/civilizations/detail/PlanJson.hpp"

bool FieldParcel::valid() const {
    return !id.empty() && !layoutStyle.empty() && size.x > 0.1f && size.z > 0.1f &&
           center.x == center.x && center.y == center.y && center.z == center.z &&
           size.x == size.x && size.z == size.z;
}
geojson::Value FieldParcel::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "id", id);
    if (!cropId.empty()) planjson::setString(o, "cropId", cropId);
    planjson::setString(o, "layoutStyle", layoutStyle);
    if (!soilType.empty()) planjson::setString(o, "soilType", soilType);
    if (!growthStage.empty()) planjson::setString(o, "growthStage", growthStage);
    if (!seasonalState.empty()) planjson::setString(o, "seasonalState", seasonalState);
    planjson::setVec3(o, "center", center);
    planjson::setVec3(o, "size", size);
    planjson::setInt(o, "terraceLevel", terraceLevel);
    planjson::setInt(o, "rotationGroup", rotationGroup);
    planjson::setInt(o, "rowCount", rowCount);
    planjson::setInt(o, "plantCount", plantCount);
    planjson::setBool(o, "fallow", fallow);
    planjson::setBool(o, "pasture", pasture);
    planjson::setBool(o, "irrigated", irrigated);
    planjson::setBool(o, "terraced", terraced);
    return o;
}
bool FieldParcel::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "id", id);
    planjson::readString(v, "cropId", cropId);
    planjson::readString(v, "layoutStyle", layoutStyle);
    planjson::readString(v, "soilType", soilType);
    planjson::readString(v, "growthStage", growthStage);
    planjson::readString(v, "seasonalState", seasonalState);
    planjson::readVec3(v, "center", center);
    planjson::readVec3(v, "size", size);
    planjson::readInt(v, "terraceLevel", terraceLevel);
    planjson::readInt(v, "rotationGroup", rotationGroup);
    planjson::readInt(v, "rowCount", rowCount);
    planjson::readInt(v, "plantCount", plantCount);
    planjson::readBool(v, "fallow", fallow);
    planjson::readBool(v, "pasture", pasture);
    planjson::readBool(v, "irrigated", irrigated);
    planjson::readBool(v, "terraced", terraced);
    return true;
}
