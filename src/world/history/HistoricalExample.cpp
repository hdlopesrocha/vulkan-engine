#include "src/world/history/HistoricalExample.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

bool HistoricalExample::valid() const {
    return !id.empty() && !name.empty() && !locationName.empty() && !regionId.empty() &&
           dateRange.valid() && evidence.valid();
}

geojson::Value HistoricalExample::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setString(obj, "name", name);
    historyjson::setString(obj, "locationName", locationName);
    historyjson::setString(obj, "regionId", regionId);
    historyjson::setMember(obj, "dateRange", dateRange.toJson());
    if (!styleIds.empty()) historyjson::setStringArray(obj, "styleIds", styleIds);
    if (!typologyId.empty()) historyjson::setString(obj, "typologyId", typologyId);
    if (!gardenTraditionId.empty()) historyjson::setString(obj, "gardenTraditionId", gardenTraditionId);
    if (!agriculturalSystemId.empty()) historyjson::setString(obj, "agriculturalSystemId", agriculturalSystemId);
    if (!cultureIds.empty()) historyjson::setStringArray(obj, "cultureIds", cultureIds);
    if (!significance.empty()) historyjson::setString(obj, "significance", significance);
    if (!heritageStatus.empty()) historyjson::setString(obj, "heritageStatus", heritageStatus);
    if (!sourceRefs.empty()) historyjson::setStringArray(obj, "sourceRefs", sourceRefs);
    historyjson::setMember(obj, "evidence", evidence.toJson());
    return obj;
}

bool HistoricalExample::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "id", id) ||
        !historyjson::readString(value, "name", name)) return false;
    historyjson::readString(value, "locationName", locationName);
    historyjson::readString(value, "regionId", regionId);
    const geojson::Value* range = value.find("dateRange");
    if (!range || !dateRange.fromJson(*range)) return false;
    historyjson::readStringArray(value, "styleIds", styleIds);
    historyjson::readString(value, "typologyId", typologyId);
    historyjson::readString(value, "gardenTraditionId", gardenTraditionId);
    historyjson::readString(value, "agriculturalSystemId", agriculturalSystemId);
    historyjson::readStringArray(value, "cultureIds", cultureIds);
    historyjson::readString(value, "significance", significance);
    historyjson::readString(value, "heritageStatus", heritageStatus);
    historyjson::readStringArray(value, "sourceRefs", sourceRefs);
    if (const geojson::Value* ev = value.find("evidence")) evidence.fromJson(*ev);
    return valid();
}
