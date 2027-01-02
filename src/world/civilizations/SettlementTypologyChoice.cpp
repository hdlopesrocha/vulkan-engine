#include "src/world/civilizations/SettlementTypologyChoice.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value jstr(const std::string& value) {
    geojson::Value out;
    out.type = geojson::Value::Type::String;
    out.string = value;
    return out;
}

geojson::Value jarray() {
    geojson::Value out;
    out.type = geojson::Value::Type::Array;
    return out;
}

geojson::Value jnum(double value) {
    geojson::Value out;
    out.type = geojson::Value::Type::Number;
    out.number = value;
    return out;
}

} // namespace

geojson::Value SettlementTypologyChoice::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "typologyId", jstr(typologyId));
    documentJsonSetMember(out, "styleId", jstr(styleId));
    documentJsonSetMember(out, "regionId", jstr(regionId));
    documentJsonSetMember(out, "periodId", jstr(periodId));
    geojson::Value cultures = jarray();
    for (const std::string& id : cultureIds)
        cultures.array.push_back(jstr(id));
    documentJsonSetMember(out, "cultureIds", std::move(cultures));
    documentJsonSetMember(out, "year", jnum(year));
    documentJsonSetMember(out, "detailLevel", jnum(detailLevel));
    documentJsonSetMember(out, "weight", jnum(weight));
    return out;
}

bool SettlementTypologyChoice::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    documentJsonReadString(value, "typologyId", typologyId);
    documentJsonReadString(value, "styleId", styleId);
    documentJsonReadString(value, "regionId", regionId);
    documentJsonReadString(value, "periodId", periodId);
    cultureIds.clear();
    if (const geojson::Value* cultures = documentJsonMember(value, "cultureIds");
        cultures && cultures->isArray()) {
        for (const geojson::Value& entry : cultures->array) {
            if (entry.type == geojson::Value::Type::String &&
                !entry.string.empty())
                cultureIds.push_back(entry.string);
        }
    }
    double number = 0.0;
    if (documentJsonReadNumber(value, "year", number))
        year = static_cast<int>(std::llround(number));
    if (documentJsonReadNumber(value, "detailLevel", number))
        detailLevel = static_cast<int>(std::llround(number));
    if (documentJsonReadNumber(value, "weight", number))
        weight = static_cast<int>(std::llround(number));
    return true;
}
