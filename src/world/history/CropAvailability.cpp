#include "src/world/history/CropAvailability.hpp"

#include <cmath>

#include "src/world/history/detail/HistoryJson.hpp"

bool CropAvailability::valid() const {
    if (regionId.empty() || !dateRange.valid()) return false;
    if (!std::isfinite(confidence) || confidence < 0.0f || confidence > 1.0f) return false;
    return true;
}

bool CropAvailability::contains(const std::string& region, int year) const {
    return regionId == region && dateRange.contains(year);
}

geojson::Value CropAvailability::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "regionId", regionId);
    historyjson::setMember(obj, "dateRange", dateRange.toJson());
    if (!note.empty()) historyjson::setString(obj, "note", note);
    historyjson::setString(obj, "evidence", evidenceLevelName(evidence));
    historyjson::setNumber(obj, "confidence", confidence);
    if (!hardConstraint) historyjson::setBool(obj, "hardConstraint", false);
    return obj;
}

bool CropAvailability::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "regionId", regionId)) return false;
    const geojson::Value* range = value.find("dateRange");
    if (!range || !dateRange.fromJson(*range)) return false;
    historyjson::readString(value, "note", note);
    std::string ev;
    if (historyjson::readString(value, "evidence", ev)) evidence = evidenceLevelFromName(ev);
    historyjson::readFloat(value, "confidence", confidence);
    historyjson::readBool(value, "hardConstraint", hardConstraint);
    return valid();
}
