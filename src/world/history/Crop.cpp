#include "src/world/history/Crop.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

bool Crop::valid() const {
    if (id.empty() || name.empty() || category.empty() || !evidence.valid()) return false;
    for (const auto& a : availability) {
        if (!a.valid()) return false;
        if (a.hardConstraint && a.dateRange.fromYear < notBeforeYear) return false;
    }
    for (int m : sowMonths) if (m < 1 || m > 12) return false;
    for (int m : harvestMonths) if (m < 1 || m > 12) return false;
    if (rowSpacingMeters < 0.0f || plantSpacingMeters < 0.0f) return false;
    return true;
}

geojson::Value Crop::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setString(obj, "name", name);
    if (!scientificName.empty()) historyjson::setString(obj, "scientificName", scientificName);
    historyjson::setString(obj, "category", category);
    if (!description.empty()) historyjson::setString(obj, "description", description);
    if (!originRegionIds.empty()) historyjson::setStringArray(obj, "originRegionIds", originRegionIds);
    if (notBeforeYear > -1000000) {
        historyjson::setNumber(obj, "notBeforeYear", notBeforeYear);
        if (!notBeforeNote.empty()) historyjson::setString(obj, "notBeforeNote", notBeforeNote);
    }
    if (!availability.empty()) {
        geojson::Value arr = historyjson::makeArray();
        for (const auto& a : availability) arr.array.push_back(a.toJson());
        historyjson::setMember(obj, "availability", std::move(arr));
    }
    if (!climateSuitability.empty()) historyjson::setString(obj, "climateSuitability", climateSuitability);
    if (!soilNotes.empty()) historyjson::setString(obj, "soilNotes", soilNotes);
    if (!waterNeeds.empty()) historyjson::setString(obj, "waterNeeds", waterNeeds);
    if (!sowMonths.empty()) {
        geojson::Value arr = historyjson::makeArray();
        for (int m : sowMonths) { geojson::Value v; v.type = geojson::Value::Type::Number; v.number = m; arr.array.push_back(v); }
        historyjson::setMember(obj, "sowMonths", std::move(arr));
    }
    if (!harvestMonths.empty()) {
        geojson::Value arr = historyjson::makeArray();
        for (int m : harvestMonths) { geojson::Value v; v.type = geojson::Value::Type::Number; v.number = m; arr.array.push_back(v); }
        historyjson::setMember(obj, "harvestMonths", std::move(arr));
    }
    if (!growthStages.empty()) historyjson::setStringArray(obj, "growthStages", growthStages);
    if (!plantingDensity.empty()) historyjson::setString(obj, "plantingDensity", plantingDensity);
    if (rowSpacingMeters > 0.0f) historyjson::setNumber(obj, "rowSpacingMeters", rowSpacingMeters);
    if (plantSpacingMeters > 0.0f) historyjson::setNumber(obj, "plantSpacingMeters", plantSpacingMeters);
    if (!rotationRole.empty()) historyjson::setStringArray(obj, "rotationRole", rotationRole);
    if (!rotationCompatibility.empty())
        historyjson::setStringArray(obj, "rotationCompatibility", rotationCompatibility);
    if (!cultivationTechniques.empty())
        historyjson::setStringArray(obj, "cultivationTechniques", cultivationTechniques);
    if (!landscapeForms.empty()) historyjson::setStringArray(obj, "landscapeForms", landscapeForms);
    historyjson::setMember(obj, "evidence", evidence.toJson());
    return obj;
}

bool Crop::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "id", id) ||
        !historyjson::readString(value, "name", name)) return false;
    historyjson::readString(value, "scientificName", scientificName);
    historyjson::readString(value, "category", category);
    historyjson::readString(value, "description", description);
    historyjson::readStringArray(value, "originRegionIds", originRegionIds);
    historyjson::readInt(value, "notBeforeYear", notBeforeYear);
    historyjson::readString(value, "notBeforeNote", notBeforeNote);
    availability.clear();
    if (const geojson::Value* arr = value.find("availability")) {
        if (arr->isArray()) for (const auto& item : arr->array) {
            CropAvailability a;
            if (a.fromJson(item)) availability.push_back(a);
        }
    }
    historyjson::readString(value, "climateSuitability", climateSuitability);
    historyjson::readString(value, "soilNotes", soilNotes);
    historyjson::readString(value, "waterNeeds", waterNeeds);
    sowMonths.clear(); harvestMonths.clear();
    if (const geojson::Value* arr = value.find("sowMonths")) {
        if (arr->isArray()) for (const auto& item : arr->array)
            if (item.type == geojson::Value::Type::Number) sowMonths.push_back(static_cast<int>(item.number));
    }
    if (const geojson::Value* arr = value.find("harvestMonths")) {
        if (arr->isArray()) for (const auto& item : arr->array)
            if (item.type == geojson::Value::Type::Number) harvestMonths.push_back(static_cast<int>(item.number));
    }
    historyjson::readStringArray(value, "growthStages", growthStages);
    historyjson::readString(value, "plantingDensity", plantingDensity);
    historyjson::readFloat(value, "rowSpacingMeters", rowSpacingMeters);
    historyjson::readFloat(value, "plantSpacingMeters", plantSpacingMeters);
    historyjson::readStringArray(value, "rotationRole", rotationRole);
    historyjson::readStringArray(value, "rotationCompatibility", rotationCompatibility);
    historyjson::readStringArray(value, "cultivationTechniques", cultivationTechniques);
    historyjson::readStringArray(value, "landscapeForms", landscapeForms);
    if (const geojson::Value* ev = value.find("evidence")) evidence.fromJson(*ev);
    return valid();
}
