#pragma once

#include <string>

enum class ReligiousTradition {
    Catholic = 0, Orthodox, Protestant, Islamic, Jewish, Other, Count
};
const char* religiousTraditionName(ReligiousTradition t);
ReligiousTradition religiousTraditionFromName(const std::string& name);
