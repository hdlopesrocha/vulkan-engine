#include "src/world/history/GardenTradition.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

bool GardenTradition::valid() const {
    if (id.empty() || name.empty() || geometry.empty() || !evidence.valid()) return false;
    for (const auto& a : availability) if (!a.valid()) return false;
    return true;
}

geojson::Value GardenTradition::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setString(obj, "name", name);
    if (!description.empty()) historyjson::setString(obj, "description", description);
    if (!periodIds.empty()) historyjson::setStringArray(obj, "periodIds", periodIds);
    if (!regionIds.empty()) historyjson::setStringArray(obj, "regionIds", regionIds);
    if (!cultureIds.empty()) historyjson::setStringArray(obj, "cultureIds", cultureIds);
    historyjson::setString(obj, "geometry", geometry);
    if (!enclosure.empty()) historyjson::setString(obj, "enclosure", enclosure);
    if (!axes.empty()) historyjson::setString(obj, "axes", axes);
    if (!symmetry.empty()) historyjson::setString(obj, "symmetry", symmetry);
    if (!terrainAdaptation.empty()) historyjson::setString(obj, "terrainAdaptation", terrainAdaptation);
    if (!waterRelationship.empty()) historyjson::setString(obj, "waterRelationship", waterRelationship);
    if (!elementTypes.empty()) historyjson::setStringArray(obj, "elementTypes", elementTypes);
    if (!plantingSystems.empty()) historyjson::setStringArray(obj, "plantingSystems", plantingSystems);
    if (!plantIds.empty()) historyjson::setStringArray(obj, "plantIds", plantIds);
    if (!availability.empty()) {
        geojson::Value arr = historyjson::makeArray();
        for (const auto& a : availability) arr.array.push_back(a.toJson());
        historyjson::setMember(obj, "availability", std::move(arr));
    }
    if (!exampleIds.empty()) historyjson::setStringArray(obj, "exampleIds", exampleIds);
    historyjson::setMember(obj, "evidence", evidence.toJson());
    return obj;
}

bool GardenTradition::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "id", id) ||
        !historyjson::readString(value, "name", name)) return false;
    historyjson::readString(value, "description", description);
    historyjson::readStringArray(value, "periodIds", periodIds);
    historyjson::readStringArray(value, "regionIds", regionIds);
    historyjson::readStringArray(value, "cultureIds", cultureIds);
    historyjson::readString(value, "geometry", geometry);
    historyjson::readString(value, "enclosure", enclosure);
    historyjson::readString(value, "axes", axes);
    historyjson::readString(value, "symmetry", symmetry);
    historyjson::readString(value, "terrainAdaptation", terrainAdaptation);
    historyjson::readString(value, "waterRelationship", waterRelationship);
    historyjson::readStringArray(value, "elementTypes", elementTypes);
    historyjson::readStringArray(value, "plantingSystems", plantingSystems);
    historyjson::readStringArray(value, "plantIds", plantIds);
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
