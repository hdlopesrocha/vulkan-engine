#include "src/world/history/HistoricalCulture.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

bool HistoricalCulture::valid() const {
    return !id.empty() && !name.empty() && !kind.empty() && evidence.valid();
}

geojson::Value HistoricalCulture::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setString(obj, "name", name);
    historyjson::setString(obj, "kind", kind);
    if (!description.empty()) historyjson::setString(obj, "description", description);
    if (!regionIds.empty()) historyjson::setStringArray(obj, "regionIds", regionIds);
    if (!periodIds.empty()) historyjson::setStringArray(obj, "periodIds", periodIds);
    if (!styleIds.empty()) historyjson::setStringArray(obj, "styleIds", styleIds);
    if (!agriculturalSystemIds.empty())
        historyjson::setStringArray(obj, "agriculturalSystemIds", agriculturalSystemIds);
    if (!gardenTraditionIds.empty())
        historyjson::setStringArray(obj, "gardenTraditionIds", gardenTraditionIds);
    if (!cropIds.empty()) historyjson::setStringArray(obj, "cropIds", cropIds);
    if (!influencedByIds.empty())
        historyjson::setStringArray(obj, "influencedByIds", influencedByIds);
    if (!influencesIds.empty())
        historyjson::setStringArray(obj, "influencesIds", influencesIds);
    if (!notes.empty()) historyjson::setString(obj, "notes", notes);
    historyjson::setMember(obj, "evidence", evidence.toJson());
    return obj;
}

bool HistoricalCulture::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "id", id) ||
        !historyjson::readString(value, "name", name)) return false;
    historyjson::readString(value, "kind", kind);
    historyjson::readString(value, "description", description);
    historyjson::readStringArray(value, "regionIds", regionIds);
    historyjson::readStringArray(value, "periodIds", periodIds);
    historyjson::readStringArray(value, "styleIds", styleIds);
    historyjson::readStringArray(value, "agriculturalSystemIds", agriculturalSystemIds);
    historyjson::readStringArray(value, "gardenTraditionIds", gardenTraditionIds);
    historyjson::readStringArray(value, "cropIds", cropIds);
    historyjson::readStringArray(value, "influencedByIds", influencedByIds);
    historyjson::readStringArray(value, "influencesIds", influencesIds);
    historyjson::readString(value, "notes", notes);
    const geojson::Value* ev = value.find("evidence");
    if (ev) evidence.fromJson(*ev);
    return valid();
}
