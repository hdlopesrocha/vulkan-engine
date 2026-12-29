#include "src/world/history/HistoricalStyle.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

bool HistoricalStyle::valid() const {
    if (id.empty() || name.empty() || !characteristics.valid() || !evidence.valid()) return false;
    for (const auto& a : applicability) if (!a.valid()) return false;
    return true;
}

geojson::Value HistoricalStyle::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setString(obj, "name", name);
    if (!description.empty()) historyjson::setString(obj, "description", description);
    if (!periodIds.empty()) historyjson::setStringArray(obj, "periodIds", periodIds);
    if (!regionIds.empty()) historyjson::setStringArray(obj, "regionIds", regionIds);
    if (!parentStyleIds.empty()) historyjson::setStringArray(obj, "parentStyleIds", parentStyleIds);
    if (!influenceStyleIds.empty()) historyjson::setStringArray(obj, "influenceStyleIds", influenceStyleIds);
    if (!typologyIds.empty()) historyjson::setStringArray(obj, "typologyIds", typologyIds);
    if (!exampleIds.empty()) historyjson::setStringArray(obj, "exampleIds", exampleIds);
    if (!applicability.empty()) {
        geojson::Value arr = historyjson::makeArray();
        for (const auto& a : applicability) arr.array.push_back(a.toJson());
        historyjson::setMember(obj, "applicability", std::move(arr));
    }
    historyjson::setMember(obj, "characteristics", characteristics.toJson());
    historyjson::setMember(obj, "evidence", evidence.toJson());
    return obj;
}

bool HistoricalStyle::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "id", id) ||
        !historyjson::readString(value, "name", name)) return false;
    historyjson::readString(value, "description", description);
    historyjson::readStringArray(value, "periodIds", periodIds);
    historyjson::readStringArray(value, "regionIds", regionIds);
    historyjson::readStringArray(value, "parentStyleIds", parentStyleIds);
    historyjson::readStringArray(value, "influenceStyleIds", influenceStyleIds);
    historyjson::readStringArray(value, "typologyIds", typologyIds);
    historyjson::readStringArray(value, "exampleIds", exampleIds);
    applicability.clear();
    if (const geojson::Value* arr = value.find("applicability")) {
        if (arr->isArray()) for (const auto& item : arr->array) {
            RegionDateApplicability a;
            if (a.fromJson(item)) applicability.push_back(a);
        }
    }
    if (const geojson::Value* c = value.find("characteristics")) characteristics.fromJson(*c);
    if (const geojson::Value* ev = value.find("evidence")) evidence.fromJson(*ev);
    return valid();
}
