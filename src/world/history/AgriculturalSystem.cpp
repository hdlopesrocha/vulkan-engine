#include "src/world/history/AgriculturalSystem.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

bool AgriculturalSystem::valid() const {
    if (id.empty() || name.empty() || !evidence.valid()) return false;
    for (const auto& a : applicability) if (!a.valid()) return false;
    return true;
}

geojson::Value AgriculturalSystem::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setString(obj, "name", name);
    if (!description.empty()) historyjson::setString(obj, "description", description);
    if (!regionIds.empty()) historyjson::setStringArray(obj, "regionIds", regionIds);
    if (!periodIds.empty()) historyjson::setStringArray(obj, "periodIds", periodIds);
    if (!cultureIds.empty()) historyjson::setStringArray(obj, "cultureIds", cultureIds);
    if (!cropIds.empty()) historyjson::setStringArray(obj, "cropIds", cropIds);
    if (!practiceIds.empty()) historyjson::setStringArray(obj, "practiceIds", practiceIds);
    if (!rotationPatterns.empty()) historyjson::setStringArray(obj, "rotationPatterns", rotationPatterns);
    if (!fieldLayouts.empty()) historyjson::setStringArray(obj, "fieldLayouts", fieldLayouts);
    if (!irrigationMethods.empty()) historyjson::setStringArray(obj, "irrigationMethods", irrigationMethods);
    if (!livestock.empty()) historyjson::setStringArray(obj, "livestock", livestock);
    if (!ruralTypologyIds.empty()) historyjson::setStringArray(obj, "ruralTypologyIds", ruralTypologyIds);
    if (!applicability.empty()) {
        geojson::Value arr = historyjson::makeArray();
        for (const auto& a : applicability) arr.array.push_back(a.toJson());
        historyjson::setMember(obj, "applicability", std::move(arr));
    }
    if (!exampleIds.empty()) historyjson::setStringArray(obj, "exampleIds", exampleIds);
    historyjson::setMember(obj, "evidence", evidence.toJson());
    return obj;
}

bool AgriculturalSystem::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "id", id) ||
        !historyjson::readString(value, "name", name)) return false;
    historyjson::readString(value, "description", description);
    historyjson::readStringArray(value, "regionIds", regionIds);
    historyjson::readStringArray(value, "periodIds", periodIds);
    historyjson::readStringArray(value, "cultureIds", cultureIds);
    historyjson::readStringArray(value, "cropIds", cropIds);
    historyjson::readStringArray(value, "practiceIds", practiceIds);
    historyjson::readStringArray(value, "rotationPatterns", rotationPatterns);
    historyjson::readStringArray(value, "fieldLayouts", fieldLayouts);
    historyjson::readStringArray(value, "irrigationMethods", irrigationMethods);
    historyjson::readStringArray(value, "livestock", livestock);
    historyjson::readStringArray(value, "ruralTypologyIds", ruralTypologyIds);
    applicability.clear();
    if (const geojson::Value* arr = value.find("applicability")) {
        if (arr->isArray()) for (const auto& item : arr->array) {
            RegionDateApplicability a;
            if (a.fromJson(item)) applicability.push_back(a);
        }
    }
    historyjson::readStringArray(value, "exampleIds", exampleIds);
    if (const geojson::Value* ev = value.find("evidence")) evidence.fromJson(*ev);
    return valid();
}
