#include "src/world/history/HistoricalCompatibility.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

geojson::Value HistoricalCompatibility::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setNumber(obj, "score", score);
    historyjson::setBool(obj, "hardRejected", hardRejected);
    if (!reason.empty()) historyjson::setString(obj, "reason", reason);
    historyjson::setString(obj, "evidence", evidenceLevelName(evidence));
    historyjson::setNumber(obj, "confidence", confidence);
    if (!provenance.empty()) historyjson::setStringArray(obj, "provenance", provenance);
    return obj;
}
