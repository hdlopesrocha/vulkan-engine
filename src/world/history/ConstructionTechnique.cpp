#include "src/world/history/ConstructionTechnique.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

bool ConstructionTechnique::valid() const {
    if (id.empty() || name.empty() || category.empty() || !evidence.valid()) return false;
    for (const auto& a : availability) if (!a.valid()) return false;
    return true;
}

geojson::Value ConstructionTechnique::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setString(obj, "name", name);
    historyjson::setString(obj, "category", category);
    if (!description.empty()) historyjson::setString(obj, "description", description);
    if (!materialIds.empty()) historyjson::setStringArray(obj, "materialIds", materialIds);
    if (!availability.empty()) {
        geojson::Value arr = historyjson::makeArray();
        for (const auto& a : availability) arr.array.push_back(a.toJson());
        historyjson::setMember(obj, "availability", std::move(arr));
    }
    historyjson::setMember(obj, "evidence", evidence.toJson());
    return obj;
}

bool ConstructionTechnique::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "id", id) ||
        !historyjson::readString(value, "name", name)) return false;
    historyjson::readString(value, "category", category);
    historyjson::readString(value, "description", description);
    historyjson::readStringArray(value, "materialIds", materialIds);
    availability.clear();
    if (const geojson::Value* arr = value.find("availability")) {
        if (arr->isArray()) for (const auto& item : arr->array) {
            RegionDateApplicability a;
            if (a.fromJson(item)) availability.push_back(a);
        }
    }
    if (const geojson::Value* ev = value.find("evidence")) evidence.fromJson(*ev);
    return valid();
}
