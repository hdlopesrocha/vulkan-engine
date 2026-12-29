#include "src/world/civilizations/LivestockHerd.hpp"

#include <cmath>

#include "src/world/civilizations/detail/PlanJson.hpp"

bool LivestockHerd::valid() const {
    return !id.empty() && !species.empty() && count > 0 && pastureArea > 0.0f &&
           pastureSize.x > 0.5f && pastureSize.z > 0.5f &&
           std::isfinite(pastureCenter.x) && std::isfinite(pastureCenter.z);
}
geojson::Value LivestockHerd::toJson() const {
    geojson::Value o = planjson::makeObject();
    planjson::setString(o, "id", id);
    planjson::setString(o, "species", species);
    planjson::setInt(o, "count", count);
    planjson::setNumber(o, "pastureArea", pastureArea);
    planjson::setString(o, "enclosureType", enclosureType);
    planjson::setVec3(o, "pastureCenter", pastureCenter);
    planjson::setVec3(o, "pastureSize", pastureSize);
    if (!shelterId.empty()) planjson::setString(o, "shelterId", shelterId);
    if (!waterSourceId.empty()) planjson::setString(o, "waterSourceId", waterSourceId);
    if (!seasonalNote.empty()) planjson::setString(o, "seasonalNote", seasonalNote);
    return o;
}
bool LivestockHerd::fromJson(const geojson::Value& v) {
    if (!v.isObject()) return false;
    planjson::readString(v, "id", id);
    planjson::readString(v, "species", species);
    planjson::readInt(v, "count", count);
    planjson::readFloat(v, "pastureArea", pastureArea);
    planjson::readString(v, "enclosureType", enclosureType);
    planjson::readVec3(v, "pastureCenter", pastureCenter);
    planjson::readVec3(v, "pastureSize", pastureSize);
    planjson::readString(v, "shelterId", shelterId);
    planjson::readString(v, "waterSourceId", waterSourceId);
    planjson::readString(v, "seasonalNote", seasonalNote);
    return true;
}
