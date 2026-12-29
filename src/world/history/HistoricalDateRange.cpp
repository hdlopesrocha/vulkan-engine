#include "src/world/history/HistoricalDateRange.hpp"

#include <cmath>

#include "src/world/history/detail/HistoryJson.hpp"

bool HistoricalDateRange::valid() const {
    if (openEnded) return true;
    return toYear >= fromYear;
}

bool HistoricalDateRange::contains(int year) const {
    if (year < fromYear) return false;
    if (!openEnded && year > toYear) return false;
    return true;
}

bool HistoricalDateRange::overlaps(const HistoricalDateRange& other) const {
    const int aEnd = openEnded ? 1000000 : toYear;
    const int bEnd = other.openEnded ? 1000000 : other.toYear;
    return fromYear <= bEnd && other.fromYear <= aEnd;
}

geojson::Value HistoricalDateRange::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setNumber(obj, "fromYear", fromYear);
    if (!openEnded) {
        historyjson::setNumber(obj, "toYear", toYear);
    }
    if (openEnded) historyjson::setBool(obj, "openEnded", true);
    if (approximateStart) historyjson::setBool(obj, "approximateStart", true);
    if (approximateEnd) historyjson::setBool(obj, "approximateEnd", true);
    return obj;
}

bool HistoricalDateRange::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    if (!historyjson::readInt(value, "fromYear", fromYear)) return false;
    int end = fromYear;
    if (historyjson::readInt(value, "toYear", end)) {
        toYear = end;
        openEnded = false;
    } else {
        openEnded = true;
        toYear = fromYear;
    }
    historyjson::readBool(value, "openEnded", openEnded);
    historyjson::readBool(value, "approximateStart", approximateStart);
    historyjson::readBool(value, "approximateEnd", approximateEnd);
    return valid();
}
