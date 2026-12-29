#include "src/world/history/RegionDateApplicability.hpp"

#include "src/world/history/detail/HistoryJson.hpp"

bool RegionDateApplicability::valid() const {
    return !regionId.empty() && dateRange.valid() && evidence.valid();
}

geojson::Value RegionDateApplicability::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "regionId", regionId);
    historyjson::setMember(obj, "dateRange", dateRange.toJson());
    if (!periodId.empty()) historyjson::setString(obj, "periodId", periodId);
    if (evidence.level != EvidenceLevel::Unspecified || !evidence.note.empty() ||
        !evidence.sourceRefs.empty()) {
        historyjson::setMember(obj, "evidence", evidence.toJson());
    }
    return obj;
}

bool RegionDateApplicability::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "regionId", regionId) ||
        regionId.empty())
        return false;
    const geojson::Value* range = value.find("dateRange");
    if (!range || !dateRange.fromJson(*range)) return false;
    historyjson::readString(value, "periodId", periodId);
    const geojson::Value* ev = value.find("evidence");
    if (ev) evidence.fromJson(*ev);
    return valid();
}
