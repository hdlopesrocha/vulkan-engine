#pragma once

#include <string>
#include <vector>

// Query input for historical compatibility resolution. All fields are
// optional filters; empty/neutral values mean "unspecified".
struct HistoricalQueryContext {
    std::string regionId;
    std::string periodId;
    int year = -1000000; // sentinel: unspecified
    std::vector<std::string> cultureIds;
    std::string styleId;
    std::string typologyId;
    std::string category;
    int month = 0; // 1..12 optional season filter
};
