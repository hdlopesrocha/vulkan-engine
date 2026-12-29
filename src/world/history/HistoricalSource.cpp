#include "src/world/history/HistoricalSource.hpp"
#include "src/world/history/detail/HistoryJson.hpp"

bool HistoricalSource::valid() const {
    return !id.empty() && !title.empty();
}

geojson::Value HistoricalSource::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "id", id);
    historyjson::setString(obj, "title", title);
    if (!author.empty()) historyjson::setString(obj, "author", author);
    if (year != 0) historyjson::setNumber(obj, "year", year);
    if (!type.empty()) historyjson::setString(obj, "type", type);
    if (!url.empty()) historyjson::setString(obj, "url", url);
    if (!notes.empty()) historyjson::setString(obj, "notes", notes);
    return obj;
}

bool HistoricalSource::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readString(value, "id", id) ||
        !historyjson::readString(value, "title", title)) return false;
    historyjson::readString(value, "author", author);
    historyjson::readInt(value, "year", year);
    historyjson::readString(value, "type", type);
    historyjson::readString(value, "url", url);
    historyjson::readString(value, "notes", notes);
    return valid();
}
