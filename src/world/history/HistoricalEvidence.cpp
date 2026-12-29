#include "src/world/history/HistoricalEvidence.hpp"

#include <cmath>

#include "src/world/history/detail/HistoryJson.hpp"

bool HistoricalEvidence::valid() const {
    if (!std::isfinite(confidence) || confidence < 0.0f || confidence > 1.0f)
        return false;
    for (const std::string& ref : sourceRefs)
        if (ref.empty()) return false;
    return true;
}

geojson::Value HistoricalEvidence::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "level", evidenceLevelName(level));
    historyjson::setNumber(obj, "confidence", confidence);
    if (!note.empty()) historyjson::setString(obj, "note", note);
    if (!sourceRefs.empty())
        historyjson::setStringArray(obj, "sourceRefs", sourceRefs);
    return obj;
}

bool HistoricalEvidence::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    std::string levelName;
    if (historyjson::readString(value, "level", levelName))
        level = evidenceLevelFromName(levelName);
    historyjson::readFloat(value, "confidence", confidence);
    historyjson::readString(value, "note", note);
    historyjson::readStringArray(value, "sourceRefs", sourceRefs);
    return valid();
}
