#include "src/world/history/StyleCharacteristics.hpp"

#include <cmath>

#include "src/world/history/detail/HistoryJson.hpp"

bool StyleCharacteristics::valid() const {
    for (const auto& entry : proportionRanges) {
        if (entry.first.empty()) return false;
        if (!std::isfinite(entry.second.first) ||
            !std::isfinite(entry.second.second)) return false;
        if (entry.second.second < entry.second.first) return false;
    }
    return true;
}

geojson::Value StyleCharacteristics::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    if (!structuralSystems.empty()) historyjson::setStringArray(obj, "structuralSystems", structuralSystems);
    if (!materialIds.empty()) historyjson::setStringArray(obj, "materialIds", materialIds);
    if (!techniqueIds.empty()) historyjson::setStringArray(obj, "techniqueIds", techniqueIds);
    if (!roofForms.empty()) historyjson::setStringArray(obj, "roofForms", roofForms);
    if (!wallConstruction.empty()) historyjson::setStringArray(obj, "wallConstruction", wallConstruction);
    if (!openingTypes.empty()) historyjson::setStringArray(obj, "openingTypes", openingTypes);
    if (!archAndVaultTypes.empty()) historyjson::setStringArray(obj, "archAndVaultTypes", archAndVaultTypes);
    if (!columnOrders.empty()) historyjson::setStringArray(obj, "columnOrders", columnOrders);
    if (!decorativeElements.empty()) historyjson::setStringArray(obj, "decorativeElements", decorativeElements);
    if (!typicalLayouts.empty()) historyjson::setStringArray(obj, "typicalLayouts", typicalLayouts);
    if (!regionalVariationNotes.empty())
        historyjson::setStringArray(obj, "regionalVariationNotes", regionalVariationNotes);
    if (!proportionRanges.empty()) {
        geojson::Value ranges = historyjson::makeObject();
        for (const auto& entry : proportionRanges) {
            geojson::Value arr = historyjson::makeArray();
            geojson::Value lo; lo.type = geojson::Value::Type::Number; lo.number = entry.second.first;
            geojson::Value hi; hi.type = geojson::Value::Type::Number; hi.number = entry.second.second;
            arr.array.push_back(lo);
            arr.array.push_back(hi);
            historyjson::setMember(ranges, entry.first, std::move(arr));
        }
        historyjson::setMember(obj, "proportionRanges", std::move(ranges));
    }
    return obj;
}

bool StyleCharacteristics::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    historyjson::readStringArray(value, "structuralSystems", structuralSystems);
    historyjson::readStringArray(value, "materialIds", materialIds);
    historyjson::readStringArray(value, "techniqueIds", techniqueIds);
    historyjson::readStringArray(value, "roofForms", roofForms);
    historyjson::readStringArray(value, "wallConstruction", wallConstruction);
    historyjson::readStringArray(value, "openingTypes", openingTypes);
    historyjson::readStringArray(value, "archAndVaultTypes", archAndVaultTypes);
    historyjson::readStringArray(value, "columnOrders", columnOrders);
    historyjson::readStringArray(value, "decorativeElements", decorativeElements);
    historyjson::readStringArray(value, "typicalLayouts", typicalLayouts);
    historyjson::readStringArray(value, "regionalVariationNotes", regionalVariationNotes);
    proportionRanges.clear();
    if (const geojson::Value* ranges = value.find("proportionRanges")) {
        if (ranges->isObject()) {
            for (const auto& entry : ranges->object) {
                if (!entry.second.isArray() || entry.second.array.size() != 2) continue;
                const auto& a = entry.second.array[0];
                const auto& b = entry.second.array[1];
                if (a.type != geojson::Value::Type::Number ||
                    b.type != geojson::Value::Type::Number) continue;
                proportionRanges.push_back({entry.first,
                    {static_cast<float>(a.number), static_cast<float>(b.number)}});
            }
        }
    }
    return valid();
}
