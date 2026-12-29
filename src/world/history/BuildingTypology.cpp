#include "src/world/history/BuildingTypology.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

bool BuildingTypology::valid() const {
    if (id.empty() || name.empty() || category.empty() || !evidence.valid()) return false;
    for (const auto& a : availability) if (!a.valid()) return false;
    return true;
}

geojson::Value BuildingTypology::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setString(obj, "name", name);
    historyjson::setString(obj, "category", category);
    if (!description.empty()) historyjson::setString(obj, "description", description);
    if (!parentId.empty()) historyjson::setString(obj, "parentId", parentId);
    if (!compatibleStyleIds.empty()) historyjson::setStringArray(obj, "compatibleStyleIds", compatibleStyleIds);
    if (!typicalSpaces.empty()) historyjson::setStringArray(obj, "typicalSpaces", typicalSpaces);
    if (!planTraits.empty()) historyjson::setStringArray(obj, "planTraits", planTraits);
    if (!structuralTraits.empty()) historyjson::setStringArray(obj, "structuralTraits", structuralTraits);
    if (!availability.empty()) {
        geojson::Value arr = historyjson::makeArray();
        for (const auto& a : availability) arr.array.push_back(a.toJson());
        historyjson::setMember(obj, "availability", std::move(arr));
    }
    if (!exampleIds.empty()) historyjson::setStringArray(obj, "exampleIds", exampleIds);
    historyjson::setMember(obj, "evidence", evidence.toJson());
    return obj;
}

bool BuildingTypology::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "id", id) ||
        !historyjson::readString(value, "name", name)) return false;
    historyjson::readString(value, "category", category);
    historyjson::readString(value, "description", description);
    historyjson::readString(value, "parentId", parentId);
    historyjson::readStringArray(value, "compatibleStyleIds", compatibleStyleIds);
    historyjson::readStringArray(value, "typicalSpaces", typicalSpaces);
    historyjson::readStringArray(value, "planTraits", planTraits);
    historyjson::readStringArray(value, "structuralTraits", structuralTraits);
    availability.clear();
    if (const geojson::Value* arr = value.find("availability")) {
        if (arr->isArray()) for (const auto& item : arr->array) {
            RegionDateApplicability a;
            if (a.fromJson(item)) availability.push_back(a);
        }
    }
    historyjson::readStringArray(value, "exampleIds", exampleIds);
    if (const geojson::Value* ev = value.find("evidence")) evidence.fromJson(*ev);
    return valid();
}
