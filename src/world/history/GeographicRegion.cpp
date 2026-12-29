#include "src/world/history/GeographicRegion.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

bool GeographicRegion::valid() const {
    return !id.empty() && !name.empty() && !kind.empty();
}

geojson::Value GeographicRegion::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setString(obj, "name", name);
    historyjson::setString(obj, "kind", kind);
    if (!parentId.empty()) historyjson::setString(obj, "parentId", parentId);
    if (!description.empty()) historyjson::setString(obj, "description", description);
    if (hasCenter) {
        historyjson::setNumber(obj, "centerLatDeg", centerLatDeg);
        historyjson::setNumber(obj, "centerLonDeg", centerLonDeg);
    }
    return obj;
}

bool GeographicRegion::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "id", id) ||
        !historyjson::readString(value, "name", name)) return false;
    historyjson::readString(value, "kind", kind);
    historyjson::readString(value, "parentId", parentId);
    historyjson::readString(value, "description", description);
    if (historyjson::readFloat(value, "centerLatDeg", centerLatDeg) &&
        historyjson::readFloat(value, "centerLonDeg", centerLonDeg)) {
        hasCenter = true;
    }
    return valid();
}
