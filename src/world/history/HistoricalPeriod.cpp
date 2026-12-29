#include "src/world/history/HistoricalPeriod.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

bool HistoricalPeriod::valid() const {
    return !id.empty() && !name.empty() && dateRange.valid() && evidence.valid();
}

geojson::Value HistoricalPeriod::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setString(obj, "name", name);
    if (!description.empty()) historyjson::setString(obj, "description", description);
    historyjson::setMember(obj, "dateRange", dateRange.toJson());
    if (!regionIds.empty()) historyjson::setStringArray(obj, "regionIds", regionIds);
    if (!predecessorIds.empty())
        historyjson::setStringArray(obj, "predecessorIds", predecessorIds);
    if (!successorIds.empty())
        historyjson::setStringArray(obj, "successorIds", successorIds);
    if (!transitionNote.empty()) historyjson::setString(obj, "transitionNote", transitionNote);
    historyjson::setMember(obj, "evidence", evidence.toJson());
    return obj;
}

bool HistoricalPeriod::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "id", id) ||
        !historyjson::readString(value, "name", name)) return false;
    historyjson::readString(value, "description", description);
    const geojson::Value* range = value.find("dateRange");
    if (!range || !dateRange.fromJson(*range)) return false;
    historyjson::readStringArray(value, "regionIds", regionIds);
    historyjson::readStringArray(value, "predecessorIds", predecessorIds);
    historyjson::readStringArray(value, "successorIds", successorIds);
    historyjson::readString(value, "transitionNote", transitionNote);
    const geojson::Value* ev = value.find("evidence");
    if (ev) evidence.fromJson(*ev);
    return valid();
}
